#include "TailfinCreateTestMapCommandlet.h"
#include "TailfinAtmosphereActor.h"
#include "TailfinTestGameMode.h"
#include "TailfinTestSceneActor.h"

#include "Components/SkyAtmosphereComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#if WITH_EDITOR
#include "FileHelpers.h"
#endif

UTailfinCreateTestMapCommandlet::UTailfinCreateTestMapCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
	ShowErrorCount = true;
}

int32 UTailfinCreateTestMapCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	const FString LongPackageName = TEXT("/Game/Maps/TailfinAtmosphereTest");
	const FString Filename = FPackageName::LongPackageNameToFilename(LongPackageName, FPackageName::GetMapPackageExtension());
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);

	UPackage* WorldPackage = CreatePackage(*LongPackageName);
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("TailfinAtmosphereTest"), WorldPackage);
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("TailfinCreateTestMapCommandlet: Failed to create UWorld."));
		return 1;
	}

	if (AWorldSettings* WorldSettings = World->GetWorldSettings())
	{
		WorldSettings->DefaultGameMode = ATailfinTestGameMode::StaticClass();
	}

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	ASkyAtmosphere* SkyAtmos = World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (SkyAtmos && SkyAtmos->GetComponent())
	{
		SkyAtmos->GetComponent()->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtAbsoluteWorldOrigin;
		SkyAtmos->GetComponent()->BottomRadius = 6371.0f;
	}

	APostProcessVolume* PPV = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (PPV)
	{
		PPV->bUnbound = true;
		PPV->Settings.bOverride_AutoExposureMethod = true;
		PPV->Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		PPV->Settings.bOverride_AutoExposureBias = true;
		PPV->Settings.AutoExposureBias = 0.0f;
		PPV->Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		PPV->Settings.AutoExposureApplyPhysicalCameraExposure = false;
	}

	ATailfinAtmosphereActor* AtmosActor = World->SpawnActor<ATailfinAtmosphereActor>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (AtmosActor)
	{
		AtmosActor->WeatherPreset = ETailfinWeatherPreset::GoldenCumulus;
		AtmosActor->SunElevationDeg = 10.0f;
		AtmosActor->SunAzimuthDeg = 245.0f;
		AtmosActor->CloudCoverage = 0.55f;
	}

	ATailfinTestSceneActor* TestScene = World->SpawnActor<ATailfinTestSceneActor>(FVector::ZeroVector, FRotator::ZeroRotator, SpawnParams);
	if (TestScene)
	{
		TestScene->RebuildTestGeometry();
	}

	WorldPackage->MarkPackageDirty();
	const bool bSaved = FEditorFileUtils::SaveLevel(World->PersistentLevel, Filename);
	UE_LOG(LogTemp, Display, TEXT("TailfinCreateTestMapCommandlet: SaveLevel(%s) -> %s"), *Filename, bSaved ? TEXT("SUCCESS") : TEXT("FAILED"));

	World->DestroyWorld(false);
	return bSaved ? 0 : 1;
#else
	return 1;
#endif
}
