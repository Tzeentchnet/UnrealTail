#include "TailfinAtmosphereActor.h"
#include "TailfinAtmosphereSubsystem.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/PointLightComponent.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

#if WITH_EDITOR
#include "Editor.h"
#include "LevelEditorViewport.h"
#endif

ATailfinAtmosphereActor::ATailfinAtmosphereActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	SunDirectionalLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("SunDirectionalLight"));
	SunDirectionalLight->SetupAttachment(SceneRoot);
	SunDirectionalLight->bAtmosphereSunLight = true;
	SunDirectionalLight->bCastVolumetricShadow = true;
	SunDirectionalLight->Intensity = 3.5f;

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(SceneRoot);
	SkyLight->SourceType = ESkyLightSourceType::SLS_CapturedScene;
	SkyLight->bRealTimeCapture = false;
	SkyLight->Intensity = 1.0f;

	LightningPointLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("LightningPointLight"));
	LightningPointLight->SetupAttachment(SceneRoot);
	LightningPointLight->CastShadows = false;
	LightningPointLight->LightColor = FColor::FromHex(TEXT("#b5d1ff"));
	LightningPointLight->AttenuationRadius = 2500000.0f;
	LightningPointLight->Intensity = 0.0f;

	LightningBoltMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("LightningBoltMesh"));
	LightningBoltMesh->SetupAttachment(SceneRoot);
	LightningBoltMesh->CastShadow = false;
	LightningBoltMesh->bUseAsyncCooking = false;
	LightningBoltMesh->SetVisibility(false);

	CurrentStyle = FTailfinWeatherPresets::ResolveWeatherStyle(WeatherPreset);
	LastWeather = WeatherPreset;
}

void ATailfinAtmosphereActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (LightningBoltMesh && LightningBoltMesh->GetMaterial(0) == nullptr)
	{
		if (UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial")))
		{
			LightningBoltMesh->SetMaterial(0, EmissiveMat);
		}
	}
	if (bUseTimeOfDayPreset)
	{
		FTailfinWeatherPresets::GetTimeOfDayAngles(TimeOfDayPreset, SunElevationDeg, SunAzimuthDeg);
	}
	StepAtmosphere(0.0f);
}

void ATailfinAtmosphereActor::BeginPlay()
{
	Super::BeginPlay();
	if (LightningBoltMesh && LightningBoltMesh->GetMaterial(0) == nullptr)
	{
		if (UMaterialInterface* EmissiveMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/EmissiveMeshMaterial.EmissiveMeshMaterial")))
		{
			LightningBoltMesh->SetMaterial(0, EmissiveMat);
		}
	}
	CurrentStyle = FTailfinWeatherPresets::ResolveWeatherStyle(WeatherPreset);
	LastWeather = WeatherPreset;
	if (bUseTimeOfDayPreset)
	{
		FTailfinWeatherPresets::GetTimeOfDayAngles(TimeOfDayPreset, SunElevationDeg, SunAzimuthDeg);
	}
	ResetTemporalHistory();
	StepAtmosphere(0.0f);
}

void ATailfinAtmosphereActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		if (UTailfinAtmosphereSubsystem* Sub = World->GetSubsystem<UTailfinAtmosphereSubsystem>())
		{
			Sub->ClearRenderSnapshot();
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ATailfinAtmosphereActor::Destroyed()
{
	if (UWorld* World = GetWorld())
	{
		if (UTailfinAtmosphereSubsystem* Sub = World->GetSubsystem<UTailfinAtmosphereSubsystem>())
		{
			Sub->ClearRenderSnapshot();
		}
	}
	Super::Destroyed();
}

void ATailfinAtmosphereActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bUseTimeOfDayPreset)
	{
		FTailfinWeatherPresets::GetTimeOfDayAngles(TimeOfDayPreset, SunElevationDeg, SunAzimuthDeg);
	}
	StepAtmosphere(DeltaSeconds);
}

void ATailfinAtmosphereActor::SetWeatherPreset(ETailfinWeatherPreset NewPreset)
{
	WeatherPreset = NewPreset;
	CurrentStyle = FTailfinWeatherPresets::ResolveWeatherStyle(NewPreset);
	LastWeather = NewPreset;
	ResetTemporalHistory();
}

void ATailfinAtmosphereActor::SetTimeOfDayPreset(ETailfinTimeOfDayPreset NewTimeOfDay)
{
	bUseTimeOfDayPreset = true;
	TimeOfDayPreset = NewTimeOfDay;
	FTailfinWeatherPresets::GetTimeOfDayAngles(NewTimeOfDay, SunElevationDeg, SunAzimuthDeg);
	ResetTemporalHistory();
}

void ATailfinAtmosphereActor::ShiftOrigin(float ShiftEastMeters, float ShiftSouthMeters)
{
	WindOffset.X += ShiftEastMeters * TailfinConstants::InvWeatherWorldSpan;
	WindOffset.Y += ShiftSouthMeters * TailfinConstants::InvWeatherWorldSpan;
	PrecipState.ShiftOrigin(ShiftEastMeters, ShiftSouthMeters);
	LightningState.ShiftOrigin(ShiftEastMeters, ShiftSouthMeters);
	ResetTemporalHistory();
}

void ATailfinAtmosphereActor::ResetWeatherOrigin(FVector AircraftPosUE, double LatitudeDeg, double LongitudeDeg)
{
	const double Span = static_cast<double>(TailfinConstants::WeatherWorldSpan) * 4.0;
	const double LatRad = FMath::DegreesToRadians(LatitudeDeg);
	const double X = FMath::Fmod((LongitudeDeg - TailfinConstants::DefaultOriginLon) * TailfinConstants::MetersPerLatDeg * FMath::Cos(LatRad), Span);
	const double Z = FMath::Fmod((TailfinConstants::DefaultOriginLat - LatitudeDeg) * TailfinConstants::MetersPerLatDeg, Span);

	WindOffset = FVector2f(
		static_cast<float>(X) * TailfinConstants::InvWeatherWorldSpan,
		static_cast<float>(Z) * TailfinConstants::InvWeatherWorldSpan);

	const FVector3f AircraftTF = TailfinMath::UEtoTailfinMeters(AircraftPosUE);
	HeroClearAnchorXZ = FVector2f(static_cast<float>(X) + AircraftTF.X, static_cast<float>(Z) + AircraftTF.Z);

	PrecipState.Reset();
	LightningState.Reset();
	LocalInCloudSmooth = 0.0f;
	ResetTemporalHistory();
}

void ATailfinAtmosphereActor::ResetTemporalHistory()
{
	++ResetSequence;
}

void ATailfinAtmosphereActor::TriggerLightningStrike(int32 StrikeSeedId)
{
	FVector CamPosUE;
	FQuat CamQuatUE;
	ResolveActiveCamera(CamPosUE, CamQuatUE);
	const FVector3f CamPosTF = TailfinMath::UEtoTailfinMeters(CamPosUE);
	const FVector3f AircraftVelTF = TailfinMath::UEtoTailfinMeters(AircraftVelocityUE);

	const float HorizSpeed = FMath::Sqrt(AircraftVelTF.X * AircraftVelTF.X + AircraftVelTF.Z * AircraftVelTF.Z);
	const FVector3f FwdTF = (HorizSpeed > 1.0f)
		? FVector3f(AircraftVelTF.X / HorizSpeed, 0.0f, AircraftVelTF.Z / HorizSpeed)
		: FVector3f(-0.25f, 0.0f, -0.968f);

	const bool bCloudsActive = bCloudsVisible && (WeatherPreset != ETailfinWeatherPreset::SkyClear) && CloudCoverage > 0.005f;
	const bool bIsImcStorm = bCloudsActive && (WeatherPreset == ETailfinWeatherPreset::ImcStorm);

	LightningState.ForceStrike(
		StrikeSeedId,
		ElapsedSeconds,
		CamPosTF,
		FwdTF,
		CurrentStyle.CloudBase,
		CurrentStyle.CloudTop,
		bIsImcStorm,
		bReduceFlashes);

	StepAtmosphere(0.0f);
}

float ATailfinAtmosphereActor::SampleCloudDensityAtLocationUE(FVector WorldPosUE) const
{
	const FVector3f PosTF = TailfinMath::UEtoTailfinMeters(WorldPosUE);
	const bool bIsSkyClear = (WeatherPreset == ETailfinWeatherPreset::SkyClear);
	const bool bCloudsActive = bCloudsVisible && !bIsSkyClear && CloudCoverage > 0.005f;

	FTailfinCloudCpuParams CpuParams;
	CpuParams.bCloudsEnabled = bCloudsActive;
	CpuParams.CloudBase = CurrentStyle.CloudBase;
	CpuParams.CloudTop = CurrentStyle.CloudTop;
	CpuParams.CloudCoverage = bCloudsActive
		? FMath::Clamp(CloudCoverage * CurrentStyle.CoverageScale + CurrentStyle.CoverageBias, 0.06f, 0.98f)
		: 0.0f;
	CpuParams.CloudDensityMult = bCloudsActive ? CurrentStyle.DensityMultiplier : 0.0f;
	CpuParams.CloudSigma = CurrentStyle.ExtinctionSigma;
	CpuParams.OvercastMix = CurrentStyle.OvercastMix;
	CpuParams.StormDarkening = CurrentStyle.StormDarkening;
	CpuParams.HeroClearance = CurrentStyle.HeroClearance * (1.0f - TailfinMath::SmoothStep(CloudCoverage, 0.62f, 0.89f));
	CpuParams.ImcCoreStrength = bCloudsActive ? CurrentStyle.ImcCoreStrength : 0.0f;
	CpuParams.WindOffset = WindOffset;
	CpuParams.HeroClearPos = HeroClearAnchorXZ;

	return FTailfinCloudNoiseResources::Get().SampleCloudDensityOnCpu(CpuParams, PosTF.X, PosTF.Y, PosTF.Z);
}

FVector ATailfinAtmosphereActor::GetWindVelocityUE() const
{
	return FVector(CurrentStyle.WindSpeedX * 100.0, -CurrentStyle.WindSpeedZ * 100.0, 0.0);
}

void ATailfinAtmosphereActor::ResolveActiveCamera(FVector& OutCamPosUE, FQuat& OutCamQuatUE) const
{
	OutCamPosUE = GetActorLocation();
	OutCamQuatUE = GetActorQuat();

	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (PC->PlayerCameraManager)
			{
				OutCamPosUE = PC->PlayerCameraManager->GetCameraLocation();
				OutCamQuatUE = PC->PlayerCameraManager->GetCameraRotation().Quaternion();
				return;
			}
		}
	}

#if WITH_EDITOR
	if (GEditor && GCurrentLevelEditingViewportClient)
	{
		OutCamPosUE = GCurrentLevelEditingViewportClient->GetViewLocation();
		OutCamQuatUE = GCurrentLevelEditingViewportClient->GetViewRotation().Quaternion();
	}
#endif
}

void ATailfinAtmosphereActor::StepAtmosphere(float DeltaSeconds)
{
	const float Dt = FMath::Clamp(DeltaSeconds, 0.0f, 0.1f);
	ElapsedSeconds += Dt;

	FVector CamPosUE;
	FQuat CamQuatUE;
	ResolveActiveCamera(CamPosUE, CamQuatUE);
	const FVector3f CamPosTF = TailfinMath::UEtoTailfinMeters(CamPosUE);
	const FVector3f AircraftVelTF = TailfinMath::UEtoTailfinMeters(AircraftVelocityUE);

	const float HorizSpeed = FMath::Sqrt(AircraftVelTF.X * AircraftVelTF.X + AircraftVelTF.Z * AircraftVelTF.Z);
	const FVector3f FwdTF = (HorizSpeed > 1.0f)
		? FVector3f(AircraftVelTF.X / HorizSpeed, 0.0f, AircraftVelTF.Z / HorizSpeed)
		: FVector3f(-0.25f, 0.0f, -0.968f);

	const bool bIsSkyClear = (WeatherPreset == ETailfinWeatherPreset::SkyClear);
	const bool bCloudsActive = bCloudsVisible && !bIsSkyClear && CloudCoverage > 0.005f;
	const bool bIsImcStorm = bCloudsActive && (WeatherPreset == ETailfinWeatherPreset::ImcStorm);

	const bool bWeatherChangedJump = (WeatherPreset != LastWeather);
	if (FMath::Abs(LastSunEl - SunElevationDeg) >= 1.0f || FMath::Abs(LastSunAz - SunAzimuthDeg) > 2.0f)
	{
		ResetTemporalHistory();
	}
	LastSunEl = SunElevationDeg;
	LastSunAz = SunAzimuthDeg;

	if (bWeatherChangedJump || bCloudsActive != bLastCloudsActive)
	{
		LastWeather = WeatherPreset;
		bLastCloudsActive = bCloudsActive;
		if (bWeatherChangedJump)
		{
			CurrentStyle = FTailfinWeatherPresets::ResolveWeatherStyle(WeatherPreset);
			LocalInCloudSmooth = bIsImcStorm ? 0.96f : 0.0f;
		}
		ResetTemporalHistory();
	}

	const FTailfinWeatherStyle& TargetStyle = FTailfinWeatherPresets::ResolveWeatherStyle(WeatherPreset);
	const float HighCovTurretLift = (WeatherPreset == ETailfinWeatherPreset::GoldenCumulus)
		? TailfinMath::SmoothStep(CloudCoverage, 0.72f, 0.95f) * 3000.0f
		: 0.0f;
	FTailfinWeatherPresets::BlendWeatherStyleInPlace(CurrentStyle, TargetStyle, TargetStyle.CloudTop + HighCovTurretLift, Dt);

	const float StepWindX = CurrentStyle.WindSpeedX * Dt;
	const float StepWindZ = CurrentStyle.WindSpeedZ * Dt;
	WindOffset.X += StepWindX * TailfinConstants::InvWeatherWorldSpan;
	WindOffset.Y += StepWindZ * TailfinConstants::InvWeatherWorldSpan;

	FTailfinWingLightsConfig WingCfg;
	WingCfg.bEnabled = bEnableWingtipLights;
	WingCfg.RightM = WingRightMeters;
	WingCfg.UpM = WingUpMeters;
	WingCfg.AftM = WingAftMeters;
	PrecipState.UpdateWingLights(WingCfg, ElapsedSeconds, CamQuatUE, CamPosTF);

	const float AltMeters = FMath::Max(0.0f, CamPosTF.Y);
	const FVector3f SunDirTF = FTailfinSkyPaletteMath::ComputeSunDirection(SunElevationDeg, SunAzimuthDeg);

	const float EffectiveCoverage = bCloudsActive
		? FMath::Clamp(CloudCoverage * CurrentStyle.CoverageScale + CurrentStyle.CoverageBias, 0.06f, 0.98f)
		: 0.0f;
	const float EffectiveDensityMult = bCloudsActive ? CurrentStyle.DensityMultiplier : 0.0f;
	const float EffectiveHeroClearance = CurrentStyle.HeroClearance * (1.0f - TailfinMath::SmoothStep(CloudCoverage, 0.62f, 0.89f));
	const float EffectiveImcCore = bCloudsActive ? CurrentStyle.ImcCoreStrength : 0.0f;

	FTailfinCloudCpuParams CpuParams;
	CpuParams.bCloudsEnabled = bCloudsActive;
	CpuParams.CloudBase = CurrentStyle.CloudBase;
	CpuParams.CloudTop = CurrentStyle.CloudTop;
	CpuParams.CloudCoverage = EffectiveCoverage;
	CpuParams.CloudDensityMult = EffectiveDensityMult;
	CpuParams.CloudSigma = CurrentStyle.ExtinctionSigma;
	CpuParams.OvercastMix = CurrentStyle.OvercastMix;
	CpuParams.StormDarkening = CurrentStyle.StormDarkening;
	CpuParams.HeroClearance = EffectiveHeroClearance;
	CpuParams.ImcCoreStrength = EffectiveImcCore;
	CpuParams.WindOffset = WindOffset;
	CpuParams.HeroClearPos = HeroClearAnchorXZ;

	const FTailfinCloudNoiseResources& NoiseRes = FTailfinCloudNoiseResources::Get();
	if (bCloudsActive)
	{
		const float RawLocalInCloud = NoiseRes.SampleCloudDensityOnCpu(CpuParams, CamPosTF.X, CamPosTF.Y, CamPosTF.Z);
		const float ImcBlend = 1.0f - FMath::Exp(-Dt * 5.8f);
		LocalInCloudSmooth = LocalInCloudSmooth + (RawLocalInCloud - LocalInCloudSmooth) * ImcBlend;
	}
	else
	{
		LocalInCloudSmooth = 0.0f;
	}

	const float RainLayer = 1.0f - TailfinMath::SmoothStep(AltMeters, CurrentStyle.CloudTop - 1400.0f, CurrentStyle.CloudTop);
	const float LocalRain = bIsImcStorm
		? 1.0f
		: FMath::Lerp(
			1.0f,
			TailfinMath::SmoothStep(LocalInCloudSmooth, 0.0f, 0.48f),
			TailfinMath::SmoothStep(AltMeters, CurrentStyle.CloudBase, CurrentStyle.CloudTop));
	CurrentRainIntensity = CurrentStyle.RainIntensity * RainLayer * LocalRain;
	CurrentRainWetness = CurrentStyle.RainWetness;

	const float ExposureAbove = TailfinMath::SmoothStep(AltMeters, CurrentStyle.CloudTop - 1800.0f, CurrentStyle.CloudTop + 300.0f);
	const float SkyOcclusion = 1.0f - 0.95f * ExposureAbove;

	FTailfinSkyPaletteMath::UpdateSkyPalette(
		SkyPalette,
		SunElevationDeg,
		AltMeters,
		CurrentStyle.OvercastMix * SkyOcclusion,
		CurrentStyle.StormDarkening * SkyOcclusion,
		FMath::Lerp(CurrentStyle.SunIntensityScale, 1.03f, ExposureAbove),
		FMath::Lerp(CurrentStyle.HemiIntensityScale, 1.0f, ExposureAbove));

	const bool bElectric = bWeatherFxVisible && (WeatherPreset == ETailfinWeatherPreset::Thunderstorm || bIsImcStorm);
	LightningState.Update(
		ElapsedSeconds,
		CamPosTF,
		AircraftVelTF,
		FwdTF,
		CurrentStyle.CloudBase,
		CurrentStyle.CloudTop,
		bElectric,
		bIsImcStorm,
		bReduceFlashes);

	LightningState.UpdateProceduralMesh(LightningBoltMesh, CamPosTF, CpuParams, NoiseRes);

	// Update UE directional / sky / lightning lights
	const float Moonlight = 1.0f - TailfinMath::SmoothStep(SunElevationDeg, -11.0f, -4.0f);
	const FVector3f MoonDirTF = TailfinConstants::GetMoonDirectionTF();
	const FVector3f KeyDirTF = (Moonlight > 0.0f) ? MoonDirTF : SunDirTF;
	const FLinearColor KeyColor = (Moonlight > 0.0f)
		? FLinearColor(0.006f, 0.0115f, 0.021f) * Moonlight
		: SkyPalette.SunColor;

	const float Transmission = bCloudsActive
		? NoiseRes.AircraftLightTransmission(CpuParams, CamPosTF, KeyDirTF)
		: 1.0f;
	const float ImcSunAtten = FMath::Min(Transmission, 1.0f - LocalInCloudSmooth * 0.88f);

	if (SunDirectionalLight)
	{
		const FVector LightTravelDirUE = -TailfinMath::TailfinDirToUE(KeyDirTF);
		SunDirectionalLight->SetWorldRotation(LightTravelDirUE.Rotation());
		if (Moonlight > 0.0f)
		{
			SunDirectionalLight->SetLightColor(FLinearColor(0.52f, 0.68f, 1.0f));
			SunDirectionalLight->SetIntensity(0.41f * Moonlight * ImcSunAtten * CurrentStyle.SunVisibility);
		}
		else
		{
			SunDirectionalLight->SetLightColor(SkyPalette.SunColor);
			SunDirectionalLight->SetIntensity(SkyPalette.SunLightIntensity * ImcSunAtten);
		}
	}

	if (SkyLight)
	{
		const float HemiIntensity = FMath::Lerp(SkyPalette.HemiIntensity, 2.65f, LocalInCloudSmooth);
		const float EnvScale = 1.0f - 0.29f * (1.0f - Transmission) - 0.34f * LocalInCloudSmooth;
		FLinearColor SkyTint = FMath::Lerp(SkyPalette.MidSkyColor, SkyPalette.CloudTopAmbient, LocalInCloudSmooth);
		if (LightningState.GetLightningIntensity() > 0.0f)
		{
			SkyTint = FMath::Lerp(SkyTint, FLinearColor(0.71f, 0.82f, 1.0f), LightningState.GetLightningIntensity() * 0.23f);
		}
		SkyLight->SetLightColor(SkyTint);
		SkyLight->SetIntensity(HemiIntensity * EnvScale);

		const float ElDelta = FMath::Abs(SunElevationDeg - LastSkyRecapSunEl);
		const bool bSunMoved = ElDelta >= (SunElevationDeg < 8.0f ? 0.5f : 2.0f) || FMath::Abs(SunAzimuthDeg - LastSkyRecapSunAz) > 4.0f;
		if (WeatherPreset != LastSkyRecapWeather || ElDelta > 6.0f || ElapsedSeconds < LastSkyRecapTime ||
			(bSunMoved && (ElapsedSeconds - LastSkyRecapTime) >= 0.16f))
		{
			SkyLight->RecaptureSky();
			LastSkyRecapWeather = WeatherPreset;
			LastSkyRecapSunEl = SunElevationDeg;
			LastSkyRecapSunAz = SunAzimuthDeg;
			LastSkyRecapTime = ElapsedSeconds;
		}
	}

	if (LightningPointLight)
	{
		LightningPointLight->SetWorldLocation(TailfinMath::TailfinMetersToUE(LightningState.GetLightningPosTF()));
		const float DistSqM = FVector3f::DistSquared(LightningState.GetLightningPosTF(), CamPosTF);
		LightningPointLight->SetIntensity(FMath::Min(32000000.0f, DistSqM * 4.11f) * LightningState.GetLightningIntensity());
	}

	PrecipState.UpdatePrecipitationAndWindshield(
		Dt,
		bCockpitMode,
		bWeatherFxVisible,
		bCloudsActive,
		bIsImcStorm,
		CurrentRainIntensity,
		LocalInCloudSmooth,
		CurrentStyle.WindSpeedX,
		CurrentStyle.WindSpeedZ,
		AircraftVelTF,
		CamQuatUE,
		true,
		FwdTF,
		bWeatherChangedJump);

	// Push render snapshot to ViewExtension via WorldSubsystem
	if (UWorld* World = GetWorld())
	{
		if (UTailfinAtmosphereSubsystem* Sub = World->GetSubsystem<UTailfinAtmosphereSubsystem>())
		{
			FTailfinRenderSnapshot Snap;
			Snap.bEnabled = true;
			Snap.bCloudsEnabled = bCloudsActive;
			Snap.bEnableSkyDome = bEnableTailfinSkyDome;
			Snap.bEnableAerialPerspective = bEnableAerialPerspective;
			Snap.ResetSequence = ResetSequence;
			Snap.Elapsed = ElapsedSeconds;

			Snap.SunDirTF = SunDirTF;
			Snap.SunColor = FVector3f(SkyPalette.SunColor.R, SkyPalette.SunColor.G, SkyPalette.SunColor.B);
			Snap.LightDirTF = KeyDirTF;
			Snap.LightColor = FVector3f(KeyColor.R, KeyColor.G, KeyColor.B);
			Snap.ZenithColor = FVector3f(SkyPalette.ZenithColor.R, SkyPalette.ZenithColor.G, SkyPalette.ZenithColor.B);
			Snap.MidSkyColor = FVector3f(SkyPalette.MidSkyColor.R, SkyPalette.MidSkyColor.G, SkyPalette.MidSkyColor.B);
			Snap.HorizonColor = FVector3f(SkyPalette.HorizonColor.R, SkyPalette.HorizonColor.G, SkyPalette.HorizonColor.B);
			Snap.HorizonWarmColor = FVector3f(SkyPalette.HorizonWarmColor.R, SkyPalette.HorizonWarmColor.G, SkyPalette.HorizonWarmColor.B);
			Snap.CloudTopAmbient = FVector3f(SkyPalette.CloudTopAmbient.R, SkyPalette.CloudTopAmbient.G, SkyPalette.CloudTopAmbient.B);
			Snap.CloudBaseAmbient = FVector3f(SkyPalette.CloudBaseAmbient.R, SkyPalette.CloudBaseAmbient.G, SkyPalette.CloudBaseAmbient.B);
			Snap.GroundBounceColor = FVector3f(SkyPalette.GroundBounceColor.R, SkyPalette.GroundBounceColor.G, SkyPalette.GroundBounceColor.B);

			Snap.CloudBase = CurrentStyle.CloudBase;
			Snap.CloudTop = CurrentStyle.CloudTop;
			Snap.CloudCoverage = EffectiveCoverage;
			Snap.CloudDensityMult = EffectiveDensityMult;
			Snap.CloudSigma = CurrentStyle.ExtinctionSigma;
			Snap.WindOffset = WindOffset;
			Snap.HeroClearPos = HeroClearAnchorXZ;
			Snap.ImcCoreStrength = EffectiveImcCore;
			Snap.ImcNearStart = bCockpitMode ? 3.4f : 14.8f;
			Snap.LocalInCloud = LocalInCloudSmooth;
			Snap.SkyCover = CurrentStyle.OvercastMix * SkyOcclusion;
			Snap.OvercastMix = CurrentStyle.OvercastMix;
			Snap.StormDarkening = CurrentStyle.StormDarkening;
			Snap.SunVisibility = FMath::Lerp(CurrentStyle.SunVisibility, 1.0f, ExposureAbove);
			Snap.CirrusStrength = bCloudsActive ? CurrentStyle.CirrusStrength : 0.0f;
			Snap.RainColumn = (bCloudsActive && bWeatherFxVisible) ? CurrentStyle.RainIntensity : 0.0f;
			Snap.AerialExtinction = CurrentStyle.AerialExtinction;
			Snap.HeroClearance = EffectiveHeroClearance;

			Snap.LightningAxisTF = LightningState.GetLightningAxisTF();
			Snap.LightningPosTF = LightningState.GetLightningPosTF();
			Snap.LightningIntensity = LightningState.GetLightningIntensity();
			Snap.LightningChannelEnergy = LightningState.GetChannelEnergy();

			Snap.WingLights = PrecipState.WingLightsEnabled;
			Snap.StrobePulse = PrecipState.StrobePulse;
			Snap.PortWingPosTF = PrecipState.PortWingPosTF;
			Snap.StbdWingPosTF = PrecipState.StbdWingPosTF;

			Snap.AircraftFwdTF = FwdTF;
			Snap.CockpitRainStrength = PrecipState.CockpitRainStrength;
			Snap.AircraftSpeedNorm = PrecipState.AircraftSpeedNorm;
			Snap.CockpitRightTF = FVector3f(PrecipState.CockpitInvRotTF.M[0][0], PrecipState.CockpitInvRotTF.M[0][1], PrecipState.CockpitInvRotTF.M[0][2]);
			Snap.CockpitUpTF = FVector3f(PrecipState.CockpitInvRotTF.M[1][0], PrecipState.CockpitInvRotTF.M[1][1], PrecipState.CockpitInvRotTF.M[1][2]);
			Snap.CockpitBackTF = FVector3f(PrecipState.CockpitInvRotTF.M[2][0], PrecipState.CockpitInvRotTF.M[2][1], PrecipState.CockpitInvRotTF.M[2][2]);
			Snap.FlowTime = PrecipState.FlowTime;
			Snap.RainImpactRate = PrecipState.RainImpactRate;
			Snap.Wetness = PrecipState.Wetness;

			Snap.CloudBudgetScale = CloudResolutionScale;
			Snap.CloudBudgetRawEdge = MaxCloudRawLongEdge;
			Snap.CloudBudgetResolveEdge = MaxCloudResolveEdge;

			Sub->SetRenderSnapshot(Snap);
		}
	}
}
