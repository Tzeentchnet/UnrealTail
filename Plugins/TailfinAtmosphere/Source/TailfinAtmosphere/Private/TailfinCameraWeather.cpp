#include "TailfinCameraWeather.h"
#include "TailfinAtmosphereViewExtension.h"

void FTailfinCameraWeather::Update(const FTailfinRenderSnapshot& Snapshot, const FVector3f& PositionTF,
	const FQuat& RotationUE, bool bCameraCut)
{
	const FTailfinCloudCpuParams& Clouds = Snapshot.Clouds;
	const FTailfinWeatherStyle& Style = Snapshot.Style;
	const bool bImcStorm = Clouds.IsDenseImc();
	const bool bNewCamera = bCameraCut || LastElapsed < 0.0f || Snapshot.Elapsed < LastElapsed;
	const bool bWeatherChanged = LastWeatherSequence != Snapshot.WeatherSequence;
	// Repeated draws of one simulation step must not advance the film or cloud smoothing twice.
	const float Dt = bNewCamera ? 0.0f : FMath::Min(0.1f, Snapshot.Elapsed - LastElapsed);
	LastElapsed = Snapshot.Elapsed;
	LastWeatherSequence = Snapshot.WeatherSequence;

	const float Density = FTailfinCloudNoiseResources::Get().SampleCloudDensityOnCpu(Clouds, PositionTF.X, PositionTF.Y, PositionTF.Z);
	if (bNewCamera)
	{
		Precipitation = FTailfinPrecipitationState();
		LocalInCloud = Density;
	}
	else if (bWeatherChanged || !Clouds.bCloudsEnabled)
	{
		LocalInCloud = bImcStorm ? Density : 0.0f;
	}
	LocalInCloud += (Density - LocalInCloud) * (1.0f - FMath::Exp(-Dt * 5.8f));

	const float Altitude = FMath::Max(0.0f, PositionTF.Y);
	const float RainLayer = 1.0f - TailfinMath::SmoothStep(Altitude, Clouds.CloudTop - 1400.0f, Clouds.CloudTop);
	const float LocalRain = bImcStorm ? 1.0f : FMath::Lerp(
		1.0f, TailfinMath::SmoothStep(LocalInCloud, 0.0f, 0.48f),
		TailfinMath::SmoothStep(Altitude, Clouds.CloudBase, Clouds.CloudTop));
	RainIntensity = Style.RainIntensity * RainLayer * LocalRain;

	const float ExposureAbove = TailfinMath::SmoothStep(Altitude, Clouds.CloudTop - 1800.0f, Clouds.CloudTop + 300.0f);
	const float SkyOcclusion = 1.0f - 0.95f * ExposureAbove;
	SkyCover = Clouds.OvercastMix * SkyOcclusion;
	SunVisibility = FMath::Lerp(Style.SunVisibility, 1.0f, ExposureAbove);
	FTailfinSkyPaletteMath::UpdateSkyPalette(Sky, Snapshot.SunElevationDeg, Altitude,
		SkyCover, Clouds.StormDarkening * SkyOcclusion,
		FMath::Lerp(Style.SunIntensityScale, 1.03f, ExposureAbove),
		FMath::Lerp(Style.HemiIntensityScale, 1.0f, ExposureAbove));

	Precipitation.UpdateWingLights(Snapshot.WingConfig, Snapshot.Elapsed, RotationUE, PositionTF);
	Precipitation.UpdatePrecipitationAndWindshield(Dt, Snapshot.bCockpitMode, Snapshot.bWeatherFxVisible,
		Clouds.bCloudsEnabled, bImcStorm, RainIntensity, LocalInCloud, Style.WindSpeedX, Style.WindSpeedZ,
		Snapshot.AircraftVelocityTF, RotationUE, true, Snapshot.AircraftFwdTF, bWeatherChanged || bNewCamera);
}
