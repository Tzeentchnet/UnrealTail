#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TailfinWeatherTypes.h"
#include "TailfinSkyPalette.h"
#include "TailfinLightning.h"
#include "TailfinPrecipitation.h"
#include "TailfinCloudNoise.h"
#include "TailfinAtmosphereActor.generated.h"

class UDirectionalLightComponent;
class USkyLightComponent;
class UPointLightComponent;
class UProceduralMeshComponent;

UCLASS(Blueprintable, ClassGroup = (Rendering), meta = (DisplayName = "Tailfin Atmosphere & Clouds"))
class TAILFINATMOSPHERE_API ATailfinAtmosphereActor : public AActor
{
	GENERATED_BODY()

public:
	ATailfinAtmosphereActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Destroyed() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool ShouldTickIfViewportsOnly() const override { return true; }

	// ---- Weather & Sky Controls ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Weather")
	ETailfinWeatherPreset WeatherPreset = ETailfinWeatherPreset::GoldenCumulus;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|TimeOfDay")
	bool bUseTimeOfDayPreset = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|TimeOfDay", meta = (EditCondition = "bUseTimeOfDayPreset"))
	ETailfinTimeOfDayPreset TimeOfDayPreset = ETailfinTimeOfDayPreset::Sunset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|TimeOfDay", meta = (ClampMin = "-12.0", ClampMax = "75.0"))
	float SunElevationDeg = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|TimeOfDay", meta = (ClampMin = "0.0", ClampMax = "360.0"))
	float SunAzimuthDeg = 250.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Clouds", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CloudCoverage = 0.52f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Clouds")
	bool bCloudsVisible = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Weather")
	bool bWeatherFxVisible = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Weather")
	bool bReduceFlashes = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Rendering")
	bool bEnableTailfinSkyDome = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Rendering")
	bool bEnableAerialPerspective = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Rendering", meta = (ClampMin = "0.25", ClampMax = "1.0"))
	float CloudResolutionScale = 0.74f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Rendering", meta = (ClampMin = "256", ClampMax = "2560"))
	int32 MaxCloudRawLongEdge = 1280;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Rendering", meta = (ClampMin = "512", ClampMax = "4096"))
	int32 MaxCloudResolveEdge = 2304;

	// ---- Aircraft / Camera Context (Optional) ----
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Aircraft")
	bool bCockpitMode = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Aircraft")
	FVector AircraftVelocityUE = FVector(10800.0, 0.0, 0.0); // 108 m/s default

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Aircraft")
	bool bEnableWingtipLights = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Aircraft")
	float WingRightMeters = 6.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Aircraft")
	float WingUpMeters = 0.1f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Aircraft")
	float WingAftMeters = 0.4f;

	// ---- Components ----
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tailfin|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tailfin|Components")
	TObjectPtr<UDirectionalLightComponent> SunDirectionalLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tailfin|Components")
	TObjectPtr<USkyLightComponent> SkyLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tailfin|Components")
	TObjectPtr<UPointLightComponent> LightningPointLight;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tailfin|Components")
	TObjectPtr<UProceduralMeshComponent> LightningBoltMesh;

	// ---- Blueprint API ----
	UFUNCTION(BlueprintCallable, Category = "Tailfin|Weather")
	void SetWeatherPreset(ETailfinWeatherPreset NewPreset);

	UFUNCTION(BlueprintCallable, Category = "Tailfin|TimeOfDay")
	void SetTimeOfDayPreset(ETailfinTimeOfDayPreset NewTimeOfDay);

	UFUNCTION(BlueprintCallable, Category = "Tailfin|Origin")
	void ShiftOrigin(float ShiftEastMeters, float ShiftSouthMeters);

	UFUNCTION(BlueprintCallable, Category = "Tailfin|Origin")
	void ResetWeatherOrigin(FVector AircraftPosUE, double LatitudeDeg = 47.0, double LongitudeDeg = 8.0);

	UFUNCTION(BlueprintCallable, Category = "Tailfin|Weather")
	void ResetTemporalHistory();

	UFUNCTION(BlueprintCallable, Category = "Tailfin|Weather")
	void TriggerLightningStrike(int32 StrikeSeedId = 0);

	UFUNCTION(BlueprintPure, Category = "Tailfin|Weather")
	float SampleCloudDensityAtLocationUE(FVector WorldPosUE) const;

	UFUNCTION(BlueprintPure, Category = "Tailfin|Weather")
	float GetRainIntensity() const { return CurrentRainIntensity; }

	UFUNCTION(BlueprintPure, Category = "Tailfin|Weather")
	float GetRainWetness() const { return CurrentRainWetness; }

	UFUNCTION(BlueprintPure, Category = "Tailfin|Weather")
	int32 GetLightningStrikeCount() const { return LightningState.GetStrikeCount(); }

	UFUNCTION(BlueprintPure, Category = "Tailfin|Weather")
	float GetLightningFlashIntensity() const { return LightningState.GetLightningIntensity(); }

	UFUNCTION(BlueprintPure, Category = "Tailfin|Weather")
	FVector GetWindVelocityUE() const;

private:
	void StepAtmosphere(float DeltaSeconds);
	void ResolveActiveCamera(FVector& OutCamPosUE, FQuat& OutCamQuatUE) const;

	FTailfinWeatherStyle CurrentStyle;
	FTailfinSkyPalette SkyPalette;
	FTailfinLightningState LightningState;
	FTailfinPrecipitationState PrecipState;

	ETailfinWeatherPreset LastWeather = ETailfinWeatherPreset::GoldenCumulus;
	bool bLastCloudsActive = true;
	float LastSunEl = -999.0f;
	float LastSunAz = -999.0f;
	float ElapsedSeconds = 0.0f;
	int32 ResetSequence = 0;

	FVector2f WindOffset = FVector2f::ZeroVector;
	FVector2f HeroClearAnchorXZ = FVector2f::ZeroVector;
	float LocalInCloudSmooth = 0.0f;
	float CurrentRainIntensity = 0.0f;
	float CurrentRainWetness = 0.0f;

	// SkyLight recapture throttling (matches maybeRebuildSkyPMREM)
	ETailfinWeatherPreset LastSkyRecapWeather = ETailfinWeatherPreset::GoldenCumulus;
	float LastSkyRecapSunEl = -999.0f;
	float LastSkyRecapSunAz = -999.0f;
	float LastSkyRecapTime = -10.0f;
};
