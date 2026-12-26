#include "TailfinAtmosphereViewExtension.h"
#include "TailfinAtmosphereShaders.h"
#include "TailfinCloudHistory.h"
#include "TailfinViewWeather.h"
#include "TailfinCloudNoise.h"
#include "TailfinWeatherTypes.h"

#include "PostProcess/PostProcessMaterialInputs.h"
#include "RenderGraphUtils.h"
#include "PixelShaderUtils.h"
#include "HAL/IConsoleManager.h"
#include "RHIStaticStates.h"
#include "SceneView.h"
#include "SystemTextures.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Tests/TailfinCompositeProbe.h"
#endif

namespace
{
	TAutoConsoleVariable<int32> CVarInterleave(
		TEXT("r.Tailfin.Interleave"), 0,
		TEXT("Alternate cloud columns on stable views with at least 1048576 raw pixels. Experimental."),
		ECVF_RenderThreadSafe);

	TAutoConsoleVariable<int32> CVarDenseImc(
		TEXT("r.Tailfin.DenseIMC"), 1,
		TEXT("Use the near march alone for dense IMC. Set to 0 to compare with the full cloud path."),
		ECVF_RenderThreadSafe);

	constexpr int32 NearSide = 256;
	constexpr int32 NearLayers = 56;
	constexpr float NearSpacing = 160.0f;
	constexpr float NearSpan = NearSide * NearSpacing;

	constexpr int32 FarSide = 208;
	constexpr int32 FarLayers = 32;
	constexpr float FarSpacing = 1200.0f;
	constexpr float FarSpan = FarSide * FarSpacing;

	void ComputeCappedCloudRTSize(int32 DrawW, int32 DrawH, float ScaleFactor, int32 MaxEdge, FIntPoint& OutSize)
	{
		const int32 SafeW = FMath::Max(64, DrawW);
		const int32 SafeH = FMath::Max(64, DrawH);
		int32 W = FMath::Max(64, FMath::RoundToInt(SafeW * ScaleFactor));
		int32 H = FMath::Max(64, FMath::RoundToInt(SafeH * ScaleFactor));
		const int32 LongEdge = FMath::Max(W, H);
		if (LongEdge > MaxEdge)
		{
			const float Scale = static_cast<float>(MaxEdge) / static_cast<float>(LongEdge);
			W = FMath::Max(64, FMath::RoundToInt(W * Scale));
			H = FMath::Max(64, FMath::RoundToInt(H * Scale));
		}
		OutSize = FIntPoint(W, H);
	}

	void ComputeCloudResolveSize(int32 DrawW, int32 DrawH, int32 MaxEdge, FIntPoint& OutSize)
	{
		const float Scale = FMath::Min(1.0f, static_cast<float>(MaxEdge) / static_cast<float>(FMath::Max3(1, DrawW, DrawH)));
		OutSize = FIntPoint(
			FMath::Max(1, FMath::RoundToInt(DrawW * Scale)),
			FMath::Max(1, FMath::RoundToInt(DrawH * Scale)));
	}

	FMatrix44f BuildTailfinToUEClipMatrix(const FSceneView& InView)
	{
		// Converts Tailfin (x, y, z, 1) meters -> UE (x*100, -z*100, y*100, 1) cm, then UE ViewProjection.
		FMatrix44f TFToUE(FMatrix44f::Identity);
		TFToUE.M[0][0] = 100.0f;  TFToUE.M[0][1] = 0.0f;    TFToUE.M[0][2] = 0.0f;   TFToUE.M[0][3] = 0.0f;
		TFToUE.M[1][0] = 0.0f;    TFToUE.M[1][1] = 0.0f;    TFToUE.M[1][2] = 100.0f; TFToUE.M[1][3] = 0.0f;
		TFToUE.M[2][0] = 0.0f;    TFToUE.M[2][1] = -100.0f; TFToUE.M[2][2] = 0.0f;   TFToUE.M[2][3] = 0.0f;
		TFToUE.M[3][0] = 0.0f;    TFToUE.M[3][1] = 0.0f;    TFToUE.M[3][2] = 0.0f;   TFToUE.M[3][3] = 1.0f;

		const FMatrix44f ViewProjUE(InView.ViewMatrices.GetWorldToClip());
		return TFToUE * ViewProjUE;
	}

	TRefCountPtr<IPooledRenderTarget> CreateAndUpload2DTexture(
		FRHICommandListImmediate& RHICmdList,
		const TCHAR* Name,
		int32 Size,
		const TArray<uint8>& Bytes)
	{
		const FRHITextureCreateDesc Desc = FRHITextureCreateDesc::Create2D(Name, Size, Size, PF_R8G8B8A8)
			.SetFlags(ETextureCreateFlags::ShaderResource);
		FTextureRHIRef TexRHI = RHICmdList.CreateTexture(Desc);
		const FUpdateTextureRegion2D Region(0, 0, 0, 0, Size, Size);
		RHICmdList.UpdateTexture2D(TexRHI, 0, Region, Size * 4, Bytes.GetData());
		return CreateRenderTarget(TexRHI, Name);
	}

	TRefCountPtr<IPooledRenderTarget> CreateAndUpload3DTexture(
		FRHICommandListImmediate& RHICmdList,
		const TCHAR* Name,
		int32 Size,
		const TArray<uint8>& Bytes)
	{
		const FRHITextureCreateDesc Desc = FRHITextureCreateDesc::Create3D(Name, Size, Size, Size, PF_R8G8B8A8)
			.SetFlags(ETextureCreateFlags::ShaderResource);
		FTextureRHIRef TexRHI = RHICmdList.CreateTexture(Desc);
		const FUpdateTextureRegion3D Region(0, 0, 0, 0, 0, 0, Size, Size, Size);
		RHICmdList.UpdateTexture3D(TexRHI, 0, Region, Size * 4, Size * Size * 4, Bytes.GetData());
		return CreateRenderTarget(TexRHI, Name);
	}
}

FTailfinAtmosphereViewExtension::FTailfinAtmosphereViewExtension(const FAutoRegister& AutoRegister, UWorld* InWorld)
	: FWorldSceneViewExtension(AutoRegister, InWorld)
	, ViewHistories(MakeUnique<FTailfinCloudHistoryCache>())
	, ViewWeather(MakeUnique<FTailfinViewWeatherCache>())
{
}

FTailfinAtmosphereViewExtension::~FTailfinAtmosphereViewExtension() = default;

void FTailfinAtmosphereViewExtension::SetRenderSnapshot(const FTailfinRenderSnapshot& InSnapshot)
{
	FScopeLock Lock(&SnapshotMutex);
	GameSnapshot = InSnapshot;
}

void FTailfinAtmosphereViewExtension::ClearRenderSnapshot()
{
	FScopeLock Lock(&SnapshotMutex);
	GameSnapshot.bEnabled = false;
}

void FTailfinAtmosphereViewExtension::SubscribeToPostProcessingPass(
	EPostProcessingPass Pass,
	const FSceneView& InView,
	FPostProcessingPassDelegateArray& InOutPassCallbacks,
	bool bIsPassEnabled)
{
	if (Pass != EPostProcessingPass::BeforeDOF)
	{
		return;
	}

	if (!InView.IsPerspectiveProjection() || InView.bIsPlanarReflection || InView.bIsReflectionCapture || InView.bIsSceneCapture)
	{
		return;
	}

	bool bActive = false;
	{
		FScopeLock Lock(&SnapshotMutex);
		bActive = GameSnapshot.bEnabled;
	}
	if (!bActive)
	{
		return;
	}

	InOutPassCallbacks.Add(FPostProcessingPassDelegate::CreateRaw(
		this, &FTailfinAtmosphereViewExtension::PostProcessPass_RenderThread));
}

void FTailfinAtmosphereViewExtension::EnsureStaticTextures_RenderThread(FRHICommandListImmediate& RHICmdList)
{
	if (bStaticTexturesCreated)
	{
		return;
	}

	const FTailfinCloudNoiseResources& NoiseRes = FTailfinCloudNoiseResources::Get();
	Noise3DRT = CreateAndUpload3DTexture(RHICmdList, TEXT("Tailfin.Noise3D"), TailfinConstants::Noise3DSize, NoiseRes.GetNoise3DBytes());
	Detail3DRT = CreateAndUpload3DTexture(RHICmdList, TEXT("Tailfin.Detail3D"), TailfinConstants::Detail3DSize, NoiseRes.GetDetail3DBytes());
	WeatherMapRT = CreateAndUpload2DTexture(RHICmdList, TEXT("Tailfin.WeatherMap"), TailfinConstants::WeatherTexSize, NoiseRes.GetWeatherMapBytes());
	BlueNoiseRT = CreateAndUpload2DTexture(RHICmdList, TEXT("Tailfin.BlueNoise"), 64, NoiseRes.GetBlueNoiseBytes());
	bStaticTexturesCreated = true;
}

void FTailfinAtmosphereViewExtension::EnsureCascades_RenderThread(FRDGBuilder& GraphBuilder)
{
	if (NearFieldRT.IsValid() && NearLightRT.IsValid() && FarFieldRT.IsValid() && FarLightRT.IsValid())
	{
		return;
	}

	auto AllocCascade = [&GraphBuilder](const TCHAR* Name, int32 Side, int32 Layers, TRefCountPtr<IPooledRenderTarget>& OutTarget)
	{
		const FRDGTextureDesc Desc = FRDGTextureDesc::Create3D(
			FIntVector(Side, Side, Layers),
			PF_FloatRGBA,
			FClearValueBinding::Transparent,
			ETextureCreateFlags::ShaderResource | ETextureCreateFlags::UAV);
		FRDGTextureRef Tex = GraphBuilder.CreateTexture(Desc, Name);
		OutTarget = GraphBuilder.ConvertToExternalTexture(Tex);
	};

	AllocCascade(TEXT("Tailfin.NearField"), NearSide, NearLayers, NearFieldRT);
	AllocCascade(TEXT("Tailfin.NearLight"), NearSide, NearLayers, NearLightRT);
	AllocCascade(TEXT("Tailfin.FarField"), FarSide, FarLayers, FarFieldRT);
	AllocCascade(TEXT("Tailfin.FarLight"), FarSide, FarLayers, FarLightRT);
}

void FTailfinAtmosphereViewExtension::PreRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& InViewFamily)
{
	ViewHistories->RetireUnused(InViewFamily.FrameNumber);
	ViewWeather->RetireUnused(InViewFamily.FrameNumber);
}

FScreenPassTexture FTailfinAtmosphereViewExtension::PostProcessPass_RenderThread(
	FRDGBuilder& GraphBuilder,
	const FSceneView& InView,
	const FPostProcessMaterialInputs& Inputs)
{
	FTailfinRenderSnapshot Snap;
	{
		FScopeLock Lock(&SnapshotMutex);
		Snap = GameSnapshot;
	}

	const FScreenPassTexture SceneColor = FScreenPassTexture::CopyFromSlice(
		GraphBuilder, Inputs.GetInput(EPostProcessMaterialInput::SceneColor));

	if (!Snap.bEnabled || !SceneColor.IsValid())
	{
		return SceneColor;
	}

	EnsureStaticTextures_RenderThread(GraphBuilder.RHICmdList);

	const FIntPoint ViewSize = SceneColor.ViewRect.Size();
	FIntPoint CloudRawSize;
	FIntPoint ResolveSize;
	ComputeCappedCloudRTSize(ViewSize.X, ViewSize.Y, Snap.CloudBudgetScale, Snap.CloudBudgetRawEdge, CloudRawSize);
	ComputeCloudResolveSize(ViewSize.X, ViewSize.Y, Snap.CloudBudgetResolveEdge, ResolveSize);

	// Register external textures with RDG
	FRDGTextureRef Noise3DRDG = GraphBuilder.RegisterExternalTexture(Noise3DRT);
	FRDGTextureRef Detail3DRDG = GraphBuilder.RegisterExternalTexture(Detail3DRT);
	FRDGTextureRef WeatherMapRDG = GraphBuilder.RegisterExternalTexture(WeatherMapRT);
	FRDGTextureRef BlueNoiseRDG = GraphBuilder.RegisterExternalTexture(BlueNoiseRT);

	// Per-view camera and temporal history
	const uint32 ViewKey = InView.GetViewKey();
	const FVector3f CamPosTF = TailfinMath::UEtoTailfinMeters(InView.ViewMatrices.GetViewOrigin());
	const float CamAltMeters = FMath::Max(0.0f, CamPosTF.Y);
	const float EarthHorizonDip = FMath::Sqrt((2.0f * CamAltMeters) / TailfinConstants::EarthRadiusM);

	const FTailfinCloudCpuParams& Clouds = Snap.Clouds;
	const bool bDenseImc = Clouds.IsDenseImc() && CVarDenseImc.GetValueOnRenderThread() != 0;
	const bool bFullMarch = Clouds.bCloudsEnabled && !bDenseImc;
	const FQuat CameraRotation = FRotationMatrix::MakeFromXZ(InView.GetViewDirection(), InView.GetViewUp()).ToQuat();
	const FTailfinCameraWeather Local = ViewWeather->Update(ViewKey, InView.Family->FrameNumber, Snap,
		CamPosTF, CameraRotation, InView.bCameraCut);
	const FTailfinPrecipitationState& Precip = Local.Precipitation;

	FTailfinCloudFrame Current;
	Current.FrameNumber = InView.Family->FrameNumber;
	Current.ResetSequence = Snap.ResetSequence;
	Current.RawSize = CloudRawSize;
	Current.ResolveSize = ResolveSize;
	Current.PositionTF = CamPosTF;
	Current.Orientation = InView.ViewMatrices.GetWorldToView().ToQuat();
	Current.ViewProjTF = BuildTailfinToUEClipMatrix(InView);
	Current.WindOffset = Clouds.WindOffset;
	Current.Fov = InView.FOV;
	Current.bFlashOrFog = Snap.LightningIntensity > 0.001f || Snap.LightningChannelEnergy > 0.001f ||
		Precip.StrobePulse > 0.0f || Local.LocalInCloud > 0.05f || Clouds.ImcCoreStrength > 0.05f;

	float MotionFactor = 0.0f;
	const FTailfinCloudHistoryCache::FHistory* History = nullptr;
	if (bFullMarch)
	{
		History = ViewHistories->FindPrevious(ViewKey, Current, InView.bCameraCut, MotionFactor);
	}
	else
	{
		ViewHistories->Remove(ViewKey);
	}
	const int32 SampleIdx = History ? History->NextSampleIndex : 0;
	const bool bInterleave = History && CVarInterleave.GetValueOnRenderThread() != 0 &&
		Current.CanInterleave(History->Frame);
	const FVector2f Jitter = bFullMarch && ViewKey ? FTailfinCloudNoiseResources::GetSubpixelOffset(SampleIdx) : FVector2f::ZeroVector;
	const FTailfinCloudSampling Sampling(CloudRawSize, Jitter, bInterleave, SampleIdx);

	// Cascade bounds
	const float CascadeBase = Clouds.CloudBase - 400.0f;
	const float CascadeHeight = (Clouds.CloudTop - CascadeBase) + 280.0f;

	const float WeatherCenterX = CamPosTF.X + Clouds.WindOffset.X * TailfinConstants::WeatherWorldSpan;
	const float WeatherCenterZ = CamPosTF.Z + Clouds.WindOffset.Y * TailfinConstants::WeatherWorldSpan;
	const float NearSnap = NearSpacing * 16.0f;
	const float FarSnap = FarSpacing * 16.0f;
	const FVector2f TargetNearCenter(
		FMath::RoundToFloat(WeatherCenterX / NearSnap) * NearSnap,
		FMath::RoundToFloat(WeatherCenterZ / NearSnap) * NearSnap);
	const FVector2f TargetFarCenter(
		FMath::RoundToFloat(WeatherCenterX / FarSnap) * FarSnap,
		FMath::RoundToFloat(WeatherCenterZ / FarSnap) * FarSnap);

	const float SigmaProd = Clouds.CloudDensityMult * Clouds.CloudSigma;
	const bool bShapeChanged =
		FMath::Abs(LastCoverage - Clouds.CloudCoverage) > 0.0001f ||
		FMath::Abs(LastLayerTop - Clouds.CloudTop) > 105.0f ||
		LastBase != Clouds.CloudBase ||
		LastSheet != Clouds.OvercastMix ||
		LastStorm != Clouds.StormDarkening ||
		LastClearance != Clouds.HeroClearance ||
		!LastHeroPos.Equals(Clouds.HeroClearPos, 0.01f);
	const bool bLightChanged =
		FVector3f::DistSquared(LastSunDir, Snap.LightDirTF) > 1e-6f ||
		SigmaProd != LastSigma;

	const bool bRebuildNear = bFullMarch && (bShapeChanged || !bCascadesInitialized || !TargetNearCenter.Equals(NearCenter, 0.01f));
	const bool bRebuildFar = bFullMarch && (bShapeChanged || !bCascadesInitialized || !TargetFarCenter.Equals(FarCenter, 0.01f));
	const bool bRelightNear = bFullMarch && (bRebuildNear || bLightChanged);
	const bool bRelightFar = bFullMarch && (bRebuildFar || bLightChanged);

	if (bFullMarch)
	{
		NearCenter = TargetNearCenter;
		FarCenter = TargetFarCenter;
		if (bShapeChanged || !bCascadesInitialized)
		{
			LastCoverage = Clouds.CloudCoverage;
			LastLayerTop = Clouds.CloudTop;
			LastBase = Clouds.CloudBase;
			LastSheet = Clouds.OvercastMix;
			LastStorm = Clouds.StormDarkening;
			LastClearance = Clouds.HeroClearance;
			LastHeroPos = Clouds.HeroClearPos;
		}
		if (bLightChanged || !bCascadesInitialized)
		{
			LastSigma = SigmaProd;
			LastSunDir = Snap.LightDirTF;
		}
		bCascadesInitialized = true;
	}

	// Build shared shader parameter block
	FTailfinAtmosphereShaderParams CommonParams;
	CommonParams.uElapsed = Snap.Elapsed;
	CommonParams.uSunDir = Snap.SunDirTF;
	CommonParams.uSunColor = FVector3f(Local.Sky.SunColor);
	CommonParams.uLightDir = Snap.LightDirTF;
	CommonParams.uLightColor = Snap.Moonlight > 0.0f
		? FVector3f(0.006f, 0.0115f, 0.021f) * Snap.Moonlight : CommonParams.uSunColor;
	CommonParams.uZenithColor = FVector3f(Local.Sky.ZenithColor);
	CommonParams.uMidSkyColor = FVector3f(Local.Sky.MidSkyColor);
	CommonParams.uHorizonColor = FVector3f(Local.Sky.HorizonColor);
	CommonParams.uHorizonWarmColor = FVector3f(Local.Sky.HorizonWarmColor);
	CommonParams.uCloudTopAmbient = FVector3f(Local.Sky.CloudTopAmbient);
	CommonParams.uCloudBaseAmbient = FVector3f(Local.Sky.CloudBaseAmbient);
	CommonParams.uGroundBounceColor = FVector3f(Local.Sky.GroundBounceColor);
	CommonParams.uEarthHorizonDip = EarthHorizonDip;
	CommonParams.uCameraPos = CamPosTF;

	CommonParams.uPrevViewProj = History ? History->Frame.ViewProjTF : Current.ViewProjTF;

	CommonParams.uCloudBase = Clouds.CloudBase;
	CommonParams.uCloudTop = Clouds.CloudTop;
	CommonParams.uCloudCoverage = Clouds.CloudCoverage;
	CommonParams.uCloudDensityMult = Clouds.CloudDensityMult;
	CommonParams.uCloudSigma = Clouds.CloudSigma;
	CommonParams.uWindOffset = Clouds.WindOffset;
	CommonParams.uWindAdvectStep = History
		? (Clouds.WindOffset - History->Frame.WindOffset) * TailfinConstants::WeatherWorldSpan
		: FVector2f::ZeroVector;
	CommonParams.uHeroClearPos = Clouds.HeroClearPos;
	CommonParams.uImcCoreStrength = Clouds.ImcCoreStrength;
	CommonParams.uImcNearStart = Snap.bCockpitMode ? 3.4f : 14.8f;
	CommonParams.uLocalInCloud = Local.LocalInCloud;
	CommonParams.uSkyCover = Local.SkyCover;
	CommonParams.uOvercastMix = Clouds.OvercastMix;
	CommonParams.uStormDarkening = Clouds.StormDarkening;
	CommonParams.uSunVisibility = Local.SunVisibility;
	CommonParams.uCirrusStrength = Clouds.bCloudsEnabled ? Snap.Style.CirrusStrength : 0.0f;
	CommonParams.uRainColumn = Clouds.bCloudsEnabled && Snap.bWeatherFxVisible ? Snap.Style.RainIntensity : 0.0f;
	CommonParams.uAerialExtinction = Snap.Style.AerialExtinction;
	CommonParams.uHeroClearance = Clouds.HeroClearance;
	CommonParams.uCloudsEnabled = Clouds.bCloudsEnabled ? 1.0f : 0.0f;

	CommonParams.uLightningAxis = Snap.LightningAxisTF;
	CommonParams.uLightningPos = Snap.LightningPosTF;
	CommonParams.uLightningIntensity = Snap.LightningIntensity;
	CommonParams.uLightningChannelEnergy = Snap.LightningChannelEnergy;

	CommonParams.uWingLights = Precip.WingLightsEnabled;
	CommonParams.uStrobePulse = Precip.StrobePulse;
	CommonParams.uPortWingPos = Precip.PortWingPosTF;
	CommonParams.uStbdWingPos = Precip.StbdWingPosTF;

	CommonParams.uAircraftFwd = Snap.AircraftFwdTF;
	CommonParams.uCockpitRainStrength = Precip.CockpitRainStrength;
	CommonParams.uAircraftSpeedNorm = Precip.AircraftSpeedNorm;

	CommonParams.uTemporalJitter = static_cast<float>(SampleIdx);
	CommonParams.uHistoryValid = History ? 1.0f : 0.0f;
	CommonParams.uMotionFactor = MotionFactor;
	CommonParams.uCloudSubpixel = Sampling.Subpixel;
	CommonParams.uResolveResolution = FVector2f(static_cast<float>(ResolveSize.X), static_cast<float>(ResolveSize.Y));
	CommonParams.uCloudResolution = Sampling.Resolution;
	CommonParams.uCloudInvResolution = FVector2f(1.0f / Sampling.Resolution.X, 1.0f / Sampling.Resolution.Y);

	CommonParams.uCockpitRightTF = Precip.CockpitInvRotTF.GetScaledAxis(EAxis::X);
	CommonParams.uCockpitUpTF = Precip.CockpitInvRotTF.GetScaledAxis(EAxis::Y);
	CommonParams.uCockpitBackTF = Precip.CockpitInvRotTF.GetScaledAxis(EAxis::Z);
	CommonParams.uFlowTime = Precip.FlowTime;
	CommonParams.uRainImpactRate = Precip.RainImpactRate;
	CommonParams.uWetness = Precip.Wetness;

	CommonParams.uNearCascadeCenter = NearCenter;
	CommonParams.uNearCascadeSpan = NearSpan;
	CommonParams.uFarCascadeCenter = FarCenter;
	CommonParams.uFarCascadeSpan = FarSpan;
	CommonParams.uCascadeBase = CascadeBase;
	CommonParams.uCascadeHeight = CascadeHeight;

	CommonParams.uEnableAerialPerspective = Snap.bEnableAerialPerspective ? 1.0f : 0.0f;
	CommonParams.uEnableSkyDome = Snap.bEnableSkyDome ? 1.0f : 0.0f;

	CommonParams.WeatherTexture = WeatherMapRDG;
	CommonParams.Noise3DTexture = Noise3DRDG;
	CommonParams.Detail3DTexture = Detail3DRDG;
	CommonParams.SamplingTexture = BlueNoiseRDG;

	CommonParams.TailfinLinearRepeatSampler = TStaticSamplerState<SF_Trilinear, AM_Wrap, AM_Wrap, AM_Wrap>::GetRHI();
	CommonParams.TailfinLinearClampSampler = TStaticSamplerState<SF_Bilinear, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();
	CommonParams.TailfinPointRepeatSampler = TStaticSamplerState<SF_Point, AM_Wrap, AM_Wrap, AM_Wrap>::GetRHI();
	CommonParams.TailfinPointClampSampler = TStaticSamplerState<SF_Point, AM_Clamp, AM_Clamp, AM_Clamp>::GetRHI();

	CommonParams.View = InView.ViewUniformBuffer;
	CommonParams.SceneTextures = Inputs.SceneTextures;

	const FGlobalShaderMap* ShaderMap = GetGlobalShaderMap(InView.GetFeatureLevel());

	// 1. Cascade compute bakes
	auto DispatchFieldCS = [&](const TCHAR* PassName, FRDGTextureRef FieldTex, int32 Side, int32 Layers, const FVector2f& Center, float Span)
	{
		TShaderMapRef<FTailfinBakeCloudFieldCS> ComputeShader(ShaderMap);
		FTailfinBakeCloudFieldCS::FParameters* Params = GraphBuilder.AllocParameters<FTailfinBakeCloudFieldCS::FParameters>();
		Params->Common = CommonParams;
		Params->CascadeDims = FIntVector(Side, Side, Layers);
		Params->CascadeCenter = Center;
		Params->CascadeSpan = Span;
		Params->OutFieldTexture = GraphBuilder.CreateUAV(FieldTex);

		const FIntVector GroupCount(
			FMath::DivideAndRoundUp(Side, 8),
			FMath::DivideAndRoundUp(Side, 8),
			FMath::DivideAndRoundUp(Layers, 4));
		FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("Tailfin.%s", PassName), ComputeShader, Params, GroupCount);
	};

	auto DispatchLightCS = [&](const TCHAR* PassName, FRDGTextureRef FieldTex, FRDGTextureRef LightTex, int32 Side, int32 Layers, const FVector2f& Center, float Span)
	{
		TShaderMapRef<FTailfinBakeCloudLightCS> ComputeShader(ShaderMap);
		FTailfinBakeCloudLightCS::FParameters* Params = GraphBuilder.AllocParameters<FTailfinBakeCloudLightCS::FParameters>();
		Params->Common = CommonParams;
		Params->CascadeDims = FIntVector(Side, Side, Layers);
		Params->CascadeCenter = Center;
		Params->CascadeSpan = Span;
		Params->InFieldTexture = FieldTex;
		Params->OutLightTexture = GraphBuilder.CreateUAV(LightTex);

		const FIntVector GroupCount(
			FMath::DivideAndRoundUp(Side, 8),
			FMath::DivideAndRoundUp(Side, 8),
			FMath::DivideAndRoundUp(Layers, 4));
		FComputeShaderUtils::AddPass(GraphBuilder, RDG_EVENT_NAME("Tailfin.%s", PassName), ComputeShader, Params, GroupCount);
	};

	const FScreenPassTextureViewport SceneColorViewport(SceneColor);
	const FScreenPassTextureViewportParameters SceneColorViewportParams = GetScreenPassTextureViewportParameters(SceneColorViewport);
	const FScreenTransform ViewportUVToSceneBufferUV(
		FVector2f(SceneColorViewportParams.UVViewportSize.X, SceneColorViewportParams.UVViewportSize.Y),
		FVector2f(SceneColorViewportParams.UVViewportMin.X, SceneColorViewportParams.UVViewportMin.Y));

	const FRDGSystemTextures& SystemTextures = FRDGSystemTextures::Get(GraphBuilder);
	FRDGTextureRef ResolvedCloudRDG = SystemTextures.BlackAlphaOne;
	FRDGTextureRef RawCloudRDG = nullptr;
	FRDGTextureRef RawMetaRDG = nullptr;
	if (Clouds.bCloudsEnabled)
	{
		// 2. Volumetric Cloud Raymarch Pass
		RawCloudRDG = GraphBuilder.CreateTexture(
			FRDGTextureDesc::Create2D(Sampling.TextureSize, PF_FloatRGBA, FClearValueBinding(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)),
				ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource),
			TEXT("Tailfin.RawCloud"));

		const FIntRect CloudRect(FIntPoint::ZeroValue, Sampling.TextureSize);

		FTailfinCloudRaymarchPS::FPermutationDomain Permutation;
		Permutation.Set<FTailfinCloudRaymarchPS::FDenseImc>(bDenseImc);
		TShaderMapRef<FTailfinCloudRaymarchPS> RaymarchPS(ShaderMap, Permutation);
		FTailfinCloudRaymarchPS::FParameters* RaymarchParams = GraphBuilder.AllocParameters<FTailfinCloudRaymarchPS::FParameters>();
		RaymarchParams->Common = CommonParams;
		RaymarchParams->ViewportUVToSceneBufferUV = ViewportUVToSceneBufferUV;
		RaymarchParams->RenderTargets[0] = FRenderTargetBinding(RawCloudRDG, ERenderTargetLoadAction::ENoAction);

		if (bFullMarch)
		{
			EnsureCascades_RenderThread(GraphBuilder);
			FRDGTextureRef NearFieldRDG = GraphBuilder.RegisterExternalTexture(NearFieldRT);
			FRDGTextureRef NearLightRDG = GraphBuilder.RegisterExternalTexture(NearLightRT);
			FRDGTextureRef FarFieldRDG = GraphBuilder.RegisterExternalTexture(FarFieldRT);
			FRDGTextureRef FarLightRDG = GraphBuilder.RegisterExternalTexture(FarLightRT);

			if (bRebuildNear) DispatchFieldCS(TEXT("BakeNearField"), NearFieldRDG, NearSide, NearLayers, NearCenter, NearSpan);
			if (bRebuildFar)  DispatchFieldCS(TEXT("BakeFarField"), FarFieldRDG, FarSide, FarLayers, FarCenter, FarSpan);
			if (bRelightNear) DispatchLightCS(TEXT("BakeNearLight"), NearFieldRDG, NearLightRDG, NearSide, NearLayers, NearCenter, NearSpan);
			if (bRelightFar)  DispatchLightCS(TEXT("BakeFarLight"), FarFieldRDG, FarLightRDG, FarSide, FarLayers, FarCenter, FarSpan);

			RaymarchParams->NearFieldTexture = NearFieldRDG;
			RaymarchParams->NearLightTexture = NearLightRDG;
			RaymarchParams->FarFieldTexture = FarFieldRDG;
			RaymarchParams->FarLightTexture = FarLightRDG;
			RawMetaRDG = GraphBuilder.CreateTexture(
				FRDGTextureDesc::Create2D(Sampling.TextureSize, PF_FloatRGBA, FClearValueBinding::Black,
					ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource),
				TEXT("Tailfin.RawMeta"));
			RaymarchParams->RenderTargets[1] = FRenderTargetBinding(RawMetaRDG, ERenderTargetLoadAction::ENoAction);
		}

		FPixelShaderUtils::AddFullscreenPass(
			GraphBuilder, ShaderMap, RDG_EVENT_NAME("Tailfin.CloudRaymarch"),
			RaymarchPS, RaymarchParams, CloudRect);

		ResolvedCloudRDG = RawCloudRDG;
	}

	if (bFullMarch)
	{
		// 3. Temporal Resolve Pass (MRT)
		const FRDGTextureDesc AccumDesc = FRDGTextureDesc::Create2D(
			ResolveSize, PF_FloatRGBA, FClearValueBinding(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)),
			ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource);
		const FRDGTextureDesc DistDesc = FRDGTextureDesc::Create2D(
			ResolveSize, PF_G8, FClearValueBinding::Black,
			ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource);

		FRDGTextureRef OutAccumRDG = GraphBuilder.CreateTexture(AccumDesc, TEXT("Tailfin.ResolvedCloud"));
		FRDGTextureRef OutDistRDG = GraphBuilder.CreateTexture(DistDesc, TEXT("Tailfin.ResolvedDistance"));

		const FIntRect ResolveRect(0, 0, ResolveSize.X, ResolveSize.Y);
		const FScreenPassTextureViewport ResolveViewport(ResolveSize, ResolveRect);

		TShaderMapRef<FTailfinCloudResolvePS> ResolvePS(ShaderMap);
		FTailfinCloudResolvePS::FParameters* ResolveParams = GraphBuilder.AllocParameters<FTailfinCloudResolvePS::FParameters>();
		ResolveParams->Common = CommonParams;
		ResolveParams->ResolveViewport = GetScreenPassTextureViewportParameters(ResolveViewport);
		ResolveParams->ViewportUVToSceneBufferUV = ViewportUVToSceneBufferUV;
		ResolveParams->RawCloudTexture = RawCloudRDG;
		ResolveParams->RawMetaTexture = RawMetaRDG;
		ResolveParams->PrevAccumTexture = History ? GraphBuilder.RegisterExternalTexture(History->Color) : SystemTextures.BlackAlphaOne;
		ResolveParams->PrevDistanceTexture = History ? GraphBuilder.RegisterExternalTexture(History->Distance) : SystemTextures.Black;
		ResolveParams->RenderTargets[0] = FRenderTargetBinding(OutAccumRDG, ERenderTargetLoadAction::ENoAction);
		ResolveParams->RenderTargets[1] = FRenderTargetBinding(OutDistRDG, ERenderTargetLoadAction::ENoAction);

		FPixelShaderUtils::AddFullscreenPass(
			GraphBuilder, ShaderMap, RDG_EVENT_NAME("Tailfin.CloudResolve"),
			ResolvePS, ResolveParams, ResolveRect);

		ResolvedCloudRDG = OutAccumRDG;

		ViewHistories->Store(ViewKey, Current, SampleIdx, GraphBuilder, OutAccumRDG, OutDistRDG);
	}

	// 4. Composite Pass (Sky + Aerial Perspective + Clouds + Vapor + Lightning Corona + Windshield Rain)
	FScreenPassRenderTarget Output = Inputs.OverrideOutput;
	if (!Output.IsValid())
	{
		Output = FScreenPassRenderTarget::CreateFromInput(
			GraphBuilder, SceneColor, InView.GetOverwriteLoadAction(), TEXT("Tailfin.CompositeOut"));
	}

	TShaderMapRef<FTailfinCloudCompositePS> CompositePS(ShaderMap);
	FTailfinCloudCompositePS::FParameters* CompositeParams = GraphBuilder.AllocParameters<FTailfinCloudCompositePS::FParameters>();
	CompositeParams->Common = CommonParams;
	CompositeParams->SceneColorViewport = SceneColorViewportParams;
	CompositeParams->ViewportUVToSceneBufferUV = ViewportUVToSceneBufferUV;
	CompositeParams->SceneColorTexture = SceneColor.Texture;
	CompositeParams->ResolvedCloudTexture = ResolvedCloudRDG;
	CompositeParams->RenderTargets[0] = Output.GetRenderTargetBinding();

	AddDrawScreenPass(
		GraphBuilder,
		RDG_EVENT_NAME("Tailfin.CloudComposite"),
		FScreenPassViewInfo(InView),
		FScreenPassTextureViewport(Output),
		SceneColorViewport,
		CompositePS,
		CompositeParams);

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
	if (TailfinTests::OnComposite)
	{
		TailfinTests::OnComposite(InView.Family->Scene, Clouds.bCloudsEnabled);
	}
#endif

#if !UE_BUILD_SHIPPING
	static const bool bTraceViews = FParse::Param(FCommandLine::Get(), TEXT("TailfinTraceViews"));
	if (bTraceViews)
	{
		const uint32 CascadeBytes = NearFieldRT ? NearFieldRT->ComputeMemorySize() + NearLightRT->ComputeMemorySize()
			+ FarFieldRT->ComputeMemorySize() + FarLightRT->ComputeMemorySize() : 0;
		UE_LOG(LogTemp, Display, TEXT("TailfinView frame=%u scene=%p extension=%p key=%u alt=%.0f yaw=%.0f roll=%.0f fov=%.0f cut=%d ")
			TEXT("clouds=%d dense=%d raw=%dx%d resolve=%dx%d valid=%.0f sample=%d subpixel=%d cascades=%u retained=%u strobe=%.3f ")
			TEXT("marchWidth=%d flash=%.3f contact=%.3f"),
			Current.FrameNumber, InView.Family->Scene, this, ViewKey, CamAltMeters, InView.ViewRotation.Yaw,
			InView.ViewRotation.Roll, InView.FOV, InView.bCameraCut, Clouds.bCloudsEnabled, bDenseImc,
			CloudRawSize.X, CloudRawSize.Y, ResolveSize.X, ResolveSize.Y, CommonParams.uHistoryValid, SampleIdx,
			!CommonParams.uCloudSubpixel.IsZero(), CascadeBytes, ViewHistories->GetRetainedBytes(ViewKey), CommonParams.uStrobePulse,
			Sampling.TextureSize.X, Snap.LightningIntensity, Local.LocalInCloud);
	}
#endif

	return FScreenPassTexture(Output);
}
