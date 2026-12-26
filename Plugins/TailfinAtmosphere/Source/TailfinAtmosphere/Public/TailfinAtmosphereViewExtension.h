#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"
#include "RenderGraphResources.h"
#include "TailfinCloudNoise.h"
#include "TailfinPrecipitation.h"

struct TAILFINATMOSPHERE_API FTailfinRenderSnapshot
{
	bool bEnabled = false;
	bool bEnableSkyDome = true;
	bool bEnableAerialPerspective = true;
	int32 ResetSequence = 0;

	// Shared simulation inputs. Camera-dependent shader values are evaluated per view.
	uint32 WeatherSequence = 0;
	float Elapsed = 0.0f;
	FTailfinCloudCpuParams Clouds;
	FTailfinWeatherStyle Style;
	float SunElevationDeg = 8.0f;
	FVector3f SunDirTF = FVector3f(0.0f, 0.7f, -0.7f);
	FVector3f LightDirTF = FVector3f(0.0f, 0.7f, -0.7f);
	float Moonlight = 0.0f;

	FVector3f LightningAxisTF = FVector3f(0.0f, 1.0f, 0.0f);
	FVector3f LightningPosTF = FVector3f(0.0f, 10800.0f, -6200.0f);
	float LightningIntensity = 0.0f;
	float LightningChannelEnergy = 0.0f;

	bool bCockpitMode = false;
	bool bWeatherFxVisible = true;
	FTailfinWingLightsConfig WingConfig;
	FVector3f AircraftVelocityTF = FVector3f::ZeroVector;
	FVector3f AircraftFwdTF = FVector3f(0.0f, 0.0f, -1.0f);

	float CloudBudgetScale = 0.74f;
	int32 CloudBudgetRawEdge = 1280;
	int32 CloudBudgetResolveEdge = 2304;
};

class FTailfinCloudHistoryCache;
class FTailfinViewWeatherCache;

class TAILFINATMOSPHERE_API FTailfinAtmosphereViewExtension : public FWorldSceneViewExtension
{
public:
	FTailfinAtmosphereViewExtension(const FAutoRegister& AutoRegister, UWorld* InWorld);
	virtual ~FTailfinAtmosphereViewExtension() override;

	void SetRenderSnapshot(const FTailfinRenderSnapshot& InSnapshot);
	void ClearRenderSnapshot();

	virtual void SetupViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void SetupView(FSceneViewFamily& InViewFamily, FSceneView& InView) override {}
	virtual void BeginRenderViewFamily(FSceneViewFamily& InViewFamily) override {}
	virtual void PreRenderViewFamily_RenderThread(FRDGBuilder& GraphBuilder, FSceneViewFamily& InViewFamily) override;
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

	TUniquePtr<FTailfinCloudHistoryCache> ViewHistories;
	TUniquePtr<FTailfinViewWeatherCache> ViewWeather;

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
};
