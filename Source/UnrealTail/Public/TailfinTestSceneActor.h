#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TailfinWeatherTypes.h"
#include "TailfinTestSceneActor.generated.h"

class UProceduralMeshComponent;
class ACameraActor;
class ASkyAtmosphere;
class APostProcessVolume;
class ATailfinAtmosphereActor;

USTRUCT()
struct FTailfinTestShot
{
	GENERATED_BODY()

	FString FileName;
	ETailfinWeatherPreset WeatherPreset = ETailfinWeatherPreset::GoldenCumulus;
	bool bUseTimeOfDayPreset = false;
	ETailfinTimeOfDayPreset TimeOfDayPreset = ETailfinTimeOfDayPreset::Sunset;
	float SunElevationDeg = 10.0f;
	float SunAzimuthDeg = 245.0f;
	float CloudCoverage = 0.55f;
	bool bCloudsVisible = true;
	bool bEnableTailfinSkyDome = true;
	bool bEnableAerialPerspective = true;
	bool bCockpitMode = false;
	bool bEnableWingtipLights = false;
	bool bShowCockpitFrame = false;
	bool bTriggerLightning = false;
	int32 LightningSeedId = 0;
	bool bTransformAtmosphere = false;
	float SecondCameraAltMeters = 0.0f;

	float CameraAltMeters = 1800.0f;
	float CameraPitchDeg = 2.0f;
	float CameraAzimuthDeg = 245.0f;
	float AircraftHeadingOffsetDeg = 0.0f;
	bool bAimAtMoon = false;

	int32 MinWarmupFrames = 24;
	float MinWarmupSeconds = 0.5f;
};

UCLASS(Blueprintable)
class UNREALTAIL_API ATailfinTestSceneActor : public AActor
{
	GENERATED_BODY()

public:
	ATailfinTestSceneActor();

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TailfinTest")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TailfinTest")
	TObjectPtr<UProceduralMeshComponent> TerrainMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "TailfinTest")
	TObjectPtr<UProceduralMeshComponent> CockpitFrameMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "TailfinTest")
	bool bEnableCockpitFrameInEditor = false;

	UFUNCTION(BlueprintCallable, Category = "TailfinTest")
	void SetCockpitFrameVisible(bool bVisible);

	UFUNCTION(BlueprintCallable, Category = "TailfinTest")
	void RebuildTestGeometry();

private:
	void BuildTerrainMesh();
	void BuildCockpitFrameMesh();
	void EnsureSceneActors();
	void BuildShotList(bool bAudit);
	void ApplyShot(int32 Index);
	void TickFrameAudit();
	void TickColumnAudit();

	enum class ECapturePhase : uint8
	{
		Idle,
		FrameAudit,
		ColumnAudit,
		Warmup,
		LightningReady,
		WaitScreenshotFlush,
		Done
	};

	UPROPERTY(Transient)
	TObjectPtr<ATailfinAtmosphereActor> AtmosphereActor;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> TestCamera;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> SecondCamera;

	UPROPERTY(Transient)
	TObjectPtr<ASkyAtmosphere> SkyAtmosphereActor;

	UPROPERTY(Transient)
	TObjectPtr<APostProcessVolume> PostProcessVolume;

	TArray<FTailfinTestShot> Shots;
	ECapturePhase CapturePhase = ECapturePhase::Idle;
	int32 CurrentShotIndex = 0;
	int32 FrameAuditIndex = 0;
	int32 FramesInPhase = 0;
	float SecondsInPhase = 0.0f;
	bool bResumeAtmosphereTick = false;
	FString ScreenshotOutputDir;
	bool bGeometryBuilt = false;
};
