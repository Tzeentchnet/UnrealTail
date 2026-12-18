#include "TailfinAtmosphereViewExtension.h"
#include "TailfinAtmosphereShaders.h"
#include "TailfinCloudNoise.h"
#include "TailfinWeatherTypes.h"

#include "PostProcess/PostProcessMaterialInputs.h"
#include "RenderGraphUtils.h"
#include "PixelShaderUtils.h"
#include "RHIStaticStates.h"
#include "SceneView.h"

namespace
{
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

FTailfinAtmosphereViewExtension::FTailfinAtmosphereViewExtension(const FAutoRegister& AutoRegister)
	: FSceneViewExtensionBase(AutoRegister)
{
}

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

void FTailfinAtmosphereViewExtension::EnsureHistoryTargets_RenderThread(const FIntPoint& ResolveSize)
{
	if (CurrentResolveSize == ResolveSize && AccumReadRT.IsValid() && AccumWriteRT.IsValid() && DistReadRT.IsValid() && DistWriteRT.IsValid())
	{
		return;
	}

	CurrentResolveSize = ResolveSize;
	AccumReadRT.SafeRelease();
	AccumWriteRT.SafeRelease();
	DistReadRT.SafeRelease();
	DistWriteRT.SafeRelease();
	ViewHistories.Empty();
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

	EnsureHistoryTargets_RenderThread(ResolveSize);
	EnsureCascades_RenderThread(GraphBuilder);

	// Register external textures with RDG
	FRDGTextureRef Noise3DRDG = GraphBuilder.RegisterExternalTexture(Noise3DRT);
	FRDGTextureRef Detail3DRDG = GraphBuilder.RegisterExternalTexture(Detail3DRT);
	FRDGTextureRef WeatherMapRDG = GraphBuilder.RegisterExternalTexture(WeatherMapRT);
	FRDGTextureRef BlueNoiseRDG = GraphBuilder.RegisterExternalTexture(BlueNoiseRT);

	FRDGTextureRef NearFieldRDG = GraphBuilder.RegisterExternalTexture(NearFieldRT);
	FRDGTextureRef NearLightRDG = GraphBuilder.RegisterExternalTexture(NearLightRT);
	FRDGTextureRef FarFieldRDG = GraphBuilder.RegisterExternalTexture(FarFieldRT);
	FRDGTextureRef FarLightRDG = GraphBuilder.RegisterExternalTexture(FarLightRT);

	// Per-view camera and temporal history
	const uint32 ViewKey = InView.State ? InView.State->GetViewKey() : 0u;
	FViewHistoryState& History = ViewHistories.FindOrAdd(ViewKey);

	const FVector3f CamPosTF = TailfinMath::UEtoTailfinMeters(InView.ViewMatrices.GetViewOrigin());
	const FVector3f CamFwdTF = TailfinMath::UEtoTailfinDir(InView.GetViewDirection());
	const FMatrix44f CurrViewProjTF = BuildTailfinToUEClipMatrix(InView);
	const float CamAltMeters = FMath::Max(0.0f, CamPosTF.Y);
	const float EarthHorizonDip = FMath::Sqrt((2.0f * CamAltMeters) / TailfinConstants::EarthRadiusM);

	const float CosTurn = FMath::Clamp(FVector3f::DotProduct(History.LastForwardTF, CamFwdTF), -1.0f, 1.0f);
	const float TurnAngle = FMath::Acos(CosTurn);
	const bool bHistoryValid =
		History.bReady &&
		History.LastResetSequence == Snap.ResetSequence &&
		FVector3f::DistSquared(CamPosTF, History.LastPosTF) <= 120.0f * 120.0f &&
		TurnAngle <= 0.45f;

	const float MotionFactor = bHistoryValid ? FMath::Clamp(TurnAngle / 0.09f, 0.0f, 1.0f) : 0.0f;
	const FMatrix44f PrevViewProjTF = bHistoryValid ? History.LastTailfinViewProj : CurrViewProjTF;

	FVector2f WindAdvectStep = FVector2f::ZeroVector;
	if (bHistoryValid)
	{
		WindAdvectStep = (Snap.WindOffset - History.LastWindOffset) * TailfinConstants::WeatherWorldSpan;
	}

	const int32 SampleIdx = History.FrameSampleIndex;
	const FVector2f Subpixel = FTailfinCloudNoiseResources::GetSubpixelOffset(SampleIdx);

	History.LastPosTF = CamPosTF;
	History.LastForwardTF = CamFwdTF;
	History.LastTailfinViewProj = CurrViewProjTF;
	History.LastWindOffset = Snap.WindOffset;
	History.LastResetSequence = Snap.ResetSequence;
	History.bReady = true;
	History.FrameSampleIndex = (History.FrameSampleIndex + 1) % 4096;

	// Cascade bounds
	const float CascadeBase = Snap.CloudBase - 400.0f;
	const float CascadeHeight = (Snap.CloudTop - CascadeBase) + 280.0f;

	const float WeatherCenterX = CamPosTF.X + Snap.WindOffset.X * TailfinConstants::WeatherWorldSpan;
	const float WeatherCenterZ = CamPosTF.Z + Snap.WindOffset.Y * TailfinConstants::WeatherWorldSpan;
	const float NearSnap = NearSpacing * 16.0f;
	const float FarSnap = FarSpacing * 16.0f;
	const FVector2f TargetNearCenter(
		FMath::RoundToFloat(WeatherCenterX / NearSnap) * NearSnap,
		FMath::RoundToFloat(WeatherCenterZ / NearSnap) * NearSnap);
	const FVector2f TargetFarCenter(
		FMath::RoundToFloat(WeatherCenterX / FarSnap) * FarSnap,
		FMath::RoundToFloat(WeatherCenterZ / FarSnap) * FarSnap);

	const float SigmaProd = Snap.CloudDensityMult * Snap.CloudSigma;
	const bool bShapeChanged =
		FMath::Abs(LastCoverage - Snap.CloudCoverage) > 0.0001f ||
		FMath::Abs(LastLayerTop - Snap.CloudTop) > 105.0f ||
		LastBase != Snap.CloudBase ||
		LastSheet != Snap.OvercastMix ||
		LastStorm != Snap.StormDarkening ||
		LastClearance != Snap.HeroClearance ||
		!LastHeroPos.Equals(Snap.HeroClearPos, 0.01f);
	const bool bLightChanged =
		FVector3f::DistSquared(LastSunDir, Snap.LightDirTF) > 1e-6f ||
		SigmaProd != LastSigma;

	const bool bRebuildNear = Snap.bCloudsEnabled && (bShapeChanged || !bCascadesInitialized || !TargetNearCenter.Equals(NearCenter, 0.01f));
	const bool bRebuildFar = Snap.bCloudsEnabled && (bShapeChanged || !bCascadesInitialized || !TargetFarCenter.Equals(FarCenter, 0.01f));
	const bool bRelightNear = Snap.bCloudsEnabled && (bRebuildNear || bLightChanged);
	const bool bRelightFar = Snap.bCloudsEnabled && (bRebuildFar || bLightChanged);

	if (Snap.bCloudsEnabled)
	{
		NearCenter = TargetNearCenter;
		FarCenter = TargetFarCenter;
		if (bShapeChanged || !bCascadesInitialized)
		{
			LastCoverage = Snap.CloudCoverage;
			LastLayerTop = Snap.CloudTop;
			LastBase = Snap.CloudBase;
			LastSheet = Snap.OvercastMix;
			LastStorm = Snap.StormDarkening;
			LastClearance = Snap.HeroClearance;
			LastHeroPos = Snap.HeroClearPos;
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
	CommonParams.uSunColor = Snap.SunColor;
	CommonParams.uLightDir = Snap.LightDirTF;
	CommonParams.uLightColor = Snap.LightColor;
	CommonParams.uZenithColor = Snap.ZenithColor;
	CommonParams.uMidSkyColor = Snap.MidSkyColor;
	CommonParams.uHorizonColor = Snap.HorizonColor;
	CommonParams.uHorizonWarmColor = Snap.HorizonWarmColor;
	CommonParams.uCloudTopAmbient = Snap.CloudTopAmbient;
	CommonParams.uCloudBaseAmbient = Snap.CloudBaseAmbient;
	CommonParams.uGroundBounceColor = Snap.GroundBounceColor;
	CommonParams.uEarthHorizonDip = EarthHorizonDip;
	CommonParams.uCameraPos = CamPosTF;

	CommonParams.uPrevViewProj = PrevViewProjTF;

	CommonParams.uCloudBase = Snap.CloudBase;
	CommonParams.uCloudTop = Snap.CloudTop;
	CommonParams.uCloudCoverage = Snap.CloudCoverage;
	CommonParams.uCloudDensityMult = Snap.CloudDensityMult;
	CommonParams.uCloudSigma = Snap.CloudSigma;
	CommonParams.uWindOffset = Snap.WindOffset;
	CommonParams.uWindAdvectStep = WindAdvectStep;
	CommonParams.uHeroClearPos = Snap.HeroClearPos;
	CommonParams.uImcCoreStrength = Snap.ImcCoreStrength;
	CommonParams.uImcNearStart = Snap.ImcNearStart;
	CommonParams.uLocalInCloud = Snap.LocalInCloud;
	CommonParams.uSkyCover = Snap.SkyCover;
	CommonParams.uOvercastMix = Snap.OvercastMix;
	CommonParams.uStormDarkening = Snap.StormDarkening;
	CommonParams.uSunVisibility = Snap.SunVisibility;
	CommonParams.uCirrusStrength = Snap.CirrusStrength;
	CommonParams.uRainColumn = Snap.RainColumn;
	CommonParams.uAerialExtinction = Snap.AerialExtinction;
	CommonParams.uHeroClearance = Snap.HeroClearance;
	CommonParams.uCloudsEnabled = Snap.bCloudsEnabled ? 1.0f : 0.0f;

	CommonParams.uLightningAxis = Snap.LightningAxisTF;
	CommonParams.uLightningPos = Snap.LightningPosTF;
	CommonParams.uLightningIntensity = Snap.LightningIntensity;
	CommonParams.uLightningChannelEnergy = Snap.LightningChannelEnergy;

	CommonParams.uWingLights = Snap.WingLights;
	CommonParams.uStrobePulse = Snap.StrobePulse;
	CommonParams.uPortWingPos = Snap.PortWingPosTF;
	CommonParams.uStbdWingPos = Snap.StbdWingPosTF;

	CommonParams.uAircraftFwd = Snap.AircraftFwdTF;
	CommonParams.uCockpitRainStrength = Snap.CockpitRainStrength;
	CommonParams.uAircraftSpeedNorm = Snap.AircraftSpeedNorm;

	CommonParams.uTemporalJitter = static_cast<float>(SampleIdx);
	CommonParams.uHistoryValid = bHistoryValid ? 1.0f : 0.0f;
	CommonParams.uMotionFactor = MotionFactor;
	CommonParams.uCloudSubpixel = Subpixel;
	CommonParams.uResolveResolution = FVector2f(static_cast<float>(ResolveSize.X), static_cast<float>(ResolveSize.Y));
	CommonParams.uCloudResolution = FVector2f(static_cast<float>(CloudRawSize.X), static_cast<float>(CloudRawSize.Y));
	CommonParams.uCloudInvResolution = FVector2f(1.0f / static_cast<float>(CloudRawSize.X), 1.0f / static_cast<float>(CloudRawSize.Y));

	CommonParams.uCockpitRightTF = Snap.CockpitRightTF;
	CommonParams.uCockpitUpTF = Snap.CockpitUpTF;
	CommonParams.uCockpitBackTF = Snap.CockpitBackTF;
	CommonParams.uFlowTime = Snap.FlowTime;
	CommonParams.uRainImpactRate = Snap.RainImpactRate;
	CommonParams.uWetness = Snap.Wetness;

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

	if (bRebuildNear) DispatchFieldCS(TEXT("BakeNearField"), NearFieldRDG, NearSide, NearLayers, NearCenter, NearSpan);
	if (bRebuildFar)  DispatchFieldCS(TEXT("BakeFarField"), FarFieldRDG, FarSide, FarLayers, FarCenter, FarSpan);
	if (bRelightNear) DispatchLightCS(TEXT("BakeNearLight"), NearFieldRDG, NearLightRDG, NearSide, NearLayers, NearCenter, NearSpan);
	if (bRelightFar)  DispatchLightCS(TEXT("BakeFarLight"), FarFieldRDG, FarLightRDG, FarSide, FarLayers, FarCenter, FarSpan);

	const FScreenPassTextureViewport SceneColorViewport(SceneColor);
	const FScreenPassTextureViewportParameters SceneColorViewportParams = GetScreenPassTextureViewportParameters(SceneColorViewport);
	const FScreenTransform ViewportUVToSceneBufferUV(
		FVector2f(SceneColorViewportParams.UVViewportSize.X, SceneColorViewportParams.UVViewportSize.Y),
		FVector2f(SceneColorViewportParams.UVViewportMin.X, SceneColorViewportParams.UVViewportMin.Y));

	// Prepare or allocate history RDG textures
	FRDGTextureRef ResolvedCloudRDG = nullptr;
	if (!AccumReadRT.IsValid())
	{
		const FRDGTextureDesc AccumDesc = FRDGTextureDesc::Create2D(
			ResolveSize, PF_FloatRGBA, FClearValueBinding(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)),
			ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource);
		const FRDGTextureDesc DistDesc = FRDGTextureDesc::Create2D(
			ResolveSize, PF_G8, FClearValueBinding::Black,
			ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource);

		FRDGTextureRef TexA = GraphBuilder.CreateTexture(AccumDesc, TEXT("Tailfin.AccumA"));
		FRDGTextureRef TexB = GraphBuilder.CreateTexture(AccumDesc, TEXT("Tailfin.AccumB"));
		FRDGTextureRef DistA = GraphBuilder.CreateTexture(DistDesc, TEXT("Tailfin.DistA"));
		FRDGTextureRef DistB = GraphBuilder.CreateTexture(DistDesc, TEXT("Tailfin.DistB"));
		AddClearRenderTargetPass(GraphBuilder, TexA, FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
		AddClearRenderTargetPass(GraphBuilder, TexB, FLinearColor(0.0f, 0.0f, 0.0f, 1.0f));
		AddClearRenderTargetPass(GraphBuilder, DistA, FLinearColor::Black);
		AddClearRenderTargetPass(GraphBuilder, DistB, FLinearColor::Black);

		AccumReadRT = GraphBuilder.ConvertToExternalTexture(TexA);
		AccumWriteRT = GraphBuilder.ConvertToExternalTexture(TexB);
		DistReadRT = GraphBuilder.ConvertToExternalTexture(DistA);
		DistWriteRT = GraphBuilder.ConvertToExternalTexture(DistB);
	}

	if (Snap.bCloudsEnabled)
	{
		// 2. Volumetric Cloud Raymarch Pass (MRT)
		FRDGTextureRef RawCloudRDG = GraphBuilder.CreateTexture(
			FRDGTextureDesc::Create2D(CloudRawSize, PF_FloatRGBA, FClearValueBinding(FLinearColor(0.0f, 0.0f, 0.0f, 1.0f)),
				ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource),
			TEXT("Tailfin.RawCloud"));
		FRDGTextureRef RawMetaRDG = GraphBuilder.CreateTexture(
			FRDGTextureDesc::Create2D(CloudRawSize, PF_FloatRGBA, FClearValueBinding::Black,
				ETextureCreateFlags::RenderTargetable | ETextureCreateFlags::ShaderResource),
			TEXT("Tailfin.RawMeta"));

		const FIntRect CloudRect(0, 0, CloudRawSize.X, CloudRawSize.Y);
		const FScreenPassTextureViewport CloudViewport(CloudRawSize, CloudRect);

		TShaderMapRef<FTailfinCloudRaymarchPS> RaymarchPS(ShaderMap);
		FTailfinCloudRaymarchPS::FParameters* RaymarchParams = GraphBuilder.AllocParameters<FTailfinCloudRaymarchPS::FParameters>();
		RaymarchParams->Common = CommonParams;
		RaymarchParams->CloudViewport = GetScreenPassTextureViewportParameters(CloudViewport);
		RaymarchParams->ViewportUVToSceneBufferUV = ViewportUVToSceneBufferUV;
		RaymarchParams->NearFieldTexture = NearFieldRDG;
		RaymarchParams->NearLightTexture = NearLightRDG;
		RaymarchParams->FarFieldTexture = FarFieldRDG;
		RaymarchParams->FarLightTexture = FarLightRDG;
		RaymarchParams->RenderTargets[0] = FRenderTargetBinding(RawCloudRDG, ERenderTargetLoadAction::ENoAction);
		RaymarchParams->RenderTargets[1] = FRenderTargetBinding(RawMetaRDG, ERenderTargetLoadAction::ENoAction);

		FPixelShaderUtils::AddFullscreenPass(
			GraphBuilder, ShaderMap, RDG_EVENT_NAME("Tailfin.CloudRaymarch"),
			RaymarchPS, RaymarchParams, CloudRect);

		// 3. Temporal Resolve Pass (MRT)
		FRDGTextureRef PrevAccumRDG = GraphBuilder.RegisterExternalTexture(AccumReadRT);
		FRDGTextureRef PrevDistRDG = GraphBuilder.RegisterExternalTexture(DistReadRT);
		FRDGTextureRef OutAccumRDG = GraphBuilder.RegisterExternalTexture(AccumWriteRT);
		FRDGTextureRef OutDistRDG = GraphBuilder.RegisterExternalTexture(DistWriteRT);

		const FIntRect ResolveRect(0, 0, ResolveSize.X, ResolveSize.Y);
		const FScreenPassTextureViewport ResolveViewport(ResolveSize, ResolveRect);

		TShaderMapRef<FTailfinCloudResolvePS> ResolvePS(ShaderMap);
		FTailfinCloudResolvePS::FParameters* ResolveParams = GraphBuilder.AllocParameters<FTailfinCloudResolvePS::FParameters>();
		ResolveParams->Common = CommonParams;
		ResolveParams->ResolveViewport = GetScreenPassTextureViewportParameters(ResolveViewport);
		ResolveParams->ViewportUVToSceneBufferUV = ViewportUVToSceneBufferUV;
		ResolveParams->RawCloudTexture = RawCloudRDG;
		ResolveParams->RawMetaTexture = RawMetaRDG;
		ResolveParams->PrevAccumTexture = PrevAccumRDG;
		ResolveParams->PrevDistanceTexture = PrevDistRDG;
		ResolveParams->RenderTargets[0] = FRenderTargetBinding(OutAccumRDG, ERenderTargetLoadAction::ENoAction);
		ResolveParams->RenderTargets[1] = FRenderTargetBinding(OutDistRDG, ERenderTargetLoadAction::ENoAction);

		FPixelShaderUtils::AddFullscreenPass(
			GraphBuilder, ShaderMap, RDG_EVENT_NAME("Tailfin.CloudResolve"),
			ResolvePS, ResolveParams, ResolveRect);

		ResolvedCloudRDG = OutAccumRDG;

		// Ping-pong history buffers
		Swap(AccumReadRT, AccumWriteRT);
		Swap(DistReadRT, DistWriteRT);
	}
	else
	{
		ResolvedCloudRDG = GraphBuilder.RegisterExternalTexture(AccumReadRT);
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

	return FScreenPassTexture(Output);
}
