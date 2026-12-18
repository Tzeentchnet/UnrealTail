#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"
#include "RenderGraphResources.h"

struct TAILFINATMOSPHERE_API FTailfinRenderSnapshot
{
	bool bEnabled = false;
	bool bCloudsEnabled = true;
	bool bEnableSkyDome = true;
	bool bEnableAerialPerspective = true;
	int32 ResetSequence = 0;

	float Elapsed = 0.0f;
	FVector3f SunDirTF = FVector3f(0.0f, 0.7f, -0.7f);
	FVector3f SunColor = FVector3f(1.0f, 0.95f, 0.9f);
	FVector3f LightDirTF = FVector3f(0.0f, 0.7f, -0.7f);
	FVector3f LightColor = FVector3f(1.0f, 0.95f, 0.9f);
	FVector3f ZenithColor = FVector3f(0.02f, 0.08f, 0.25f);
	FVector3f MidSkyColor = FVector3f(0.04f, 0.18f, 0.45f);
	FVector3f HorizonColor = FVector3f(0.32f, 0.52f, 0.78f);
	FVector3f HorizonWarmColor = FVector3f(0.95f, 0.75f, 0.45f);
	FVector3f CloudTopAmbient = FVector3f(0.25f, 0.40f, 0.62f);
	FVector3f CloudBaseAmbient = FVector3f(0.08f, 0.14f, 0.24f);
	FVector3f GroundBounceColor = FVector3f(0.10f, 0.10f, 0.08f);

	float CloudBase = 2800.0f;
	float CloudTop = 8400.0f;
	float CloudCoverage = 0.5f;
	float CloudDensityMult = 0.0235f;
	float CloudSigma = 1.22f;
	FVector2f WindOffset = FVector2f::ZeroVector;
	FVector2f PendingWindAdvectStep = FVector2f::ZeroVector;
	FVector2f HeroClearPos = FVector2f::ZeroVector;

	float ImcCoreStrength = 0.0f;
	float ImcNearStart = 14.8f;
	float LocalInCloud = 0.0f;
	float SkyCover = 0.02f;
	float OvercastMix = 0.02f;
	float StormDarkening = 0.0f;
	float SunVisibility = 1.0f;
	float CirrusStrength = 0.28f;
	float RainColumn = 0.0f;
	float AerialExtinction = 0.0000105f;
	float HeroClearance = 0.62f;

	FVector3f LightningAxisTF = FVector3f(0.0f, 1.0f, 0.0f);
	FVector3f LightningPosTF = FVector3f(0.0f, 10800.0f, -6200.0f);
	float LightningIntensity = 0.0f;
	float LightningChannelEnergy = 0.0f;

	float WingLights = 0.0f;
	float StrobePulse = 0.0f;
	FVector3f PortWingPosTF = FVector3f::ZeroVector;
	FVector3f StbdWingPosTF = FVector3f::ZeroVector;

	FVector3f AircraftFwdTF = FVector3f(0.0f, 0.0f, -1.0f);
	float CockpitRainStrength = 0.0f;
	float AircraftSpeedNorm = 0.85f;

	FVector3f CockpitRightTF = FVector3f(1.0f, 0.0f, 0.0f);
	FVector3f CockpitUpTF = FVector3f(0.0f, 1.0f, 0.0f);
	FVector3f CockpitBackTF = FVector3f(0.0f, 0.0f, 1.0f);
	float FlowTime = 0.0f;
	float RainImpactRate = 0.0f;
	float Wetness = 0.0f;

	float CloudBudgetScale = 0.74f;
	int32 CloudBudgetRawEdge = 1280;
	int32 CloudBudgetResolveEdge = 2304;
};

class TAILFINATMOSPHERE_API FTailfinAtmosphereViewExtension : public FSceneViewExtensionBase
{
public:
	explicit FTailfinAtmosphereViewExtension(const FAutoRegister& AutoRegister);
	virtual ~FTailfinAtmosphereViewExtension() override = default;

	void SetRenderSnapshot(const FTailfinRenderSnapshot& InSnapshot);
	void ClearRenderSnapshot();

	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SubscribeToPostProcessingPass(
		EPostProcessingPass Pass,
		const FSceneView& InView,
		FPostProcessingPassDelegateArray& InOutPassCallbacks,
		bool bIsPassEnabled) override;

private:
	FScreenPassTexture PostProcessPass_RenderThread(
		FRDGBuilder& GraphBuilder,
		const FSceneView& InView,
		const FPostProcessMaterialInputs& Inputs);

	void EnsureStaticTextures_RenderThread(FRHICommandListImmediate& RHICmdList);
	void EnsureCascades_RenderThread(FRDGBuilder& GraphBuilder);
	void EnsureHistoryTargets_RenderThread(const FIntPoint& ResolveSize);

	mutable FCriticalSection SnapshotMutex;
	FTailfinRenderSnapshot GameSnapshot;

	// Render-thread persistent GPU resources
	bool bStaticTexturesCreated = false;
	TRefCountPtr<IPooledRenderTarget> Noise3DRT;
	TRefCountPtr<IPooledRenderTarget> Detail3DRT;
	TRefCountPtr<IPooledRenderTarget> WeatherMapRT;
	TRefCountPtr<IPooledRenderTarget> BlueNoiseRT;

	TRefCountPtr<IPooledRenderTarget> NearFieldRT;
	TRefCountPtr<IPooledRenderTarget> NearLightRT;
	TRefCountPtr<IPooledRenderTarget> FarFieldRT;
	TRefCountPtr<IPooledRenderTarget> FarLightRT;

	TRefCountPtr<IPooledRenderTarget> AccumReadRT;
	TRefCountPtr<IPooledRenderTarget> AccumWriteRT;
	TRefCountPtr<IPooledRenderTarget> DistReadRT;
	TRefCountPtr<IPooledRenderTarget> DistWriteRT;
	FIntPoint CurrentResolveSize = FIntPoint::ZeroValue;

	// Cascade dirty tracking
	bool bCascadesInitialized = false;
	FVector2f NearCenter = FVector2f::ZeroVector;
	FVector2f FarCenter = FVector2f::ZeroVector;
	float LastCoverage = -1.0f;
	float LastLayerTop = -1.0f;
	float LastBase = -1.0f;
	float LastSheet = -1.0f;
	float LastStorm = -1.0f;
	float LastClearance = -1.0f;
	float LastSigma = -1.0f;
	FVector3f LastSunDir = FVector3f::ZeroVector;
	FVector2f LastHeroPos = FVector2f::ZeroVector;

	// Per-view temporal history state (render thread)
	struct FViewHistoryState
	{
		bool bReady = false;
		int32 LastResetSequence = -1;
		int32 FrameSampleIndex = 0;
		FVector3f LastPosTF = FVector3f::ZeroVector;
		FVector3f LastForwardTF = FVector3f(0.0f, 0.0f, -1.0f);
		FMatrix44f LastTailfinViewProj = FMatrix44f::Identity;
		FVector2f LastWindOffset = FVector2f::ZeroVector;
	};
	TMap<uint32, FViewHistoryState> ViewHistories;
};
