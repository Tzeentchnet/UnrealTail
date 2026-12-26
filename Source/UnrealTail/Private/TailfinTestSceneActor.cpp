#include "TailfinTestSceneActor.h"
#include "TailfinAtmosphereActor.h"
#include "TailfinSkyPalette.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "UnrealClient.h"

namespace
{
	float ComputeTerrainHeightMeters(float Xm, float Ym)
	{
		const float DistKm = FMath::Sqrt(Xm * Xm + Ym * Ym) * 0.001f;
		const float FoothillBlend = TailfinMath::SmoothStep(DistKm, 10.0f, 22.0f);
		const float RidgeA = FMath::Abs(FMath::Sin(Xm * 0.00011f + Ym * 0.00007f));
		const float RidgeB = FMath::Abs(FMath::Cos(Xm * 0.00019f - Ym * 0.00017f));
		const float RidgeC = 0.5f + 0.5f * FMath::Sin(Xm * 0.00043f + Ym * 0.00031f);
		const float Mountain = (FMath::Pow(1.0f - RidgeA, 1.8f) * 1450.0f
			+ FMath::Pow(1.0f - RidgeB, 2.2f) * 950.0f
			+ RidgeC * 320.0f);
		return FoothillBlend * Mountain;
	}

	void AppendBoxToMesh(
		TArray<FVector>& Vertices,
		TArray<int32>& Triangles,
		TArray<FVector>& Normals,
		TArray<FVector2D>& UVs,
		TArray<FColor>& Colors,
		const FVector& Center,
		const FVector& HalfExtents,
		const FRotator& Rotation,
		const FColor& Color)
	{
		const FQuat Quat = Rotation.Quaternion();
		auto AddFace = [&](const FVector& LocalNormal, const FVector& LocalU, const FVector& LocalV)
		{
			const FVector WorldN = Quat.RotateVector(LocalNormal);
			const FVector C = Center + Quat.RotateVector(LocalNormal * HalfExtents);
			const FVector U = Quat.RotateVector(LocalU * HalfExtents);
			const FVector V = Quat.RotateVector(LocalV * HalfExtents);

			const int32 Base = Vertices.Num();
			Vertices.Add(C - U - V);
			Vertices.Add(C + U - V);
			Vertices.Add(C + U + V);
			Vertices.Add(C - U + V);

			Triangles.Add(Base + 0);
			Triangles.Add(Base + 2);
			Triangles.Add(Base + 1);
			Triangles.Add(Base + 0);
			Triangles.Add(Base + 3);
			Triangles.Add(Base + 2);

			for (int32 i = 0; i < 4; ++i)
			{
				Normals.Add(WorldN);
				Colors.Add(Color);
			}
			UVs.Add(FVector2D(0.0, 0.0));
			UVs.Add(FVector2D(1.0, 0.0));
			UVs.Add(FVector2D(1.0, 1.0));
			UVs.Add(FVector2D(0.0, 1.0));
		};

		AddFace(FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, 0, 1));
		AddFace(FVector(-1, 0, 0), FVector(0, -1, 0), FVector(0, 0, 1));
		AddFace(FVector(0, 1, 0), FVector(-1, 0, 0), FVector(0, 0, 1));
		AddFace(FVector(0, -1, 0), FVector(1, 0, 0), FVector(0, 0, 1));
		AddFace(FVector(0, 0, 1), FVector(1, 0, 0), FVector(0, 1, 0));
		AddFace(FVector(0, 0, -1), FVector(1, 0, 0), FVector(0, -1, 0));
	}
}

ATailfinTestSceneActor::ATailfinTestSceneActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	TerrainMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("TerrainMesh"));
	TerrainMesh->SetupAttachment(SceneRoot);
	TerrainMesh->CastShadow = true;
	TerrainMesh->bUseAsyncCooking = false;

	CockpitFrameMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("CockpitFrameMesh"));
	CockpitFrameMesh->SetupAttachment(SceneRoot);
	CockpitFrameMesh->CastShadow = false;
	CockpitFrameMesh->bUseAsyncCooking = false;
	CockpitFrameMesh->SetVisibility(false);
}

void ATailfinTestSceneActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	if (!bGeometryBuilt)
	{
		RebuildTestGeometry();
	}
	SetCockpitFrameVisible(bEnableCockpitFrameInEditor);
}

void ATailfinTestSceneActor::BeginPlay()
{
	Super::BeginPlay();

	RebuildTestGeometry();
	EnsureSceneActors();
	SetCockpitFrameVisible(bEnableCockpitFrameInEditor);

	const bool bFrames = FParse::Param(FCommandLine::Get(), TEXT("CaptureTailfinFrames"));
	const bool bColumns = FParse::Param(FCommandLine::Get(), TEXT("CaptureTailfinColumns"));
	const bool bAudit = bFrames || bColumns || FParse::Param(FCommandLine::Get(), TEXT("CaptureTailfinAudit"));
	if (bAudit || FParse::Param(FCommandLine::Get(), TEXT("CaptureTailfinScreenshots")))
	{
		if (!FParse::Value(FCommandLine::Get(), TEXT("ScreenshotDir="), ScreenshotOutputDir))
		{
			ScreenshotOutputDir = bAudit
				? FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("AuditCaptures") / FDateTime::Now().ToString())
				: TEXT("E:/tests/UnrealTail_Atmosphere_20261218");
		}
		ScreenshotOutputDir = ScreenshotOutputDir.TrimQuotes();
		FPaths::NormalizeDirectoryName(ScreenshotOutputDir);
		IPlatformFile& PlatformFile = FPlatformFileManager::Get().GetPlatformFile();
		PlatformFile.CreateDirectoryTree(*ScreenshotOutputDir);

		if (bFrames || bColumns)
		{
			FTailfinTestShot Clear;
			Clear.WeatherPreset = ETailfinWeatherPreset::SkyClear;
			Shots.Add(Clear);
			ApplyShot(0);
			// UE draws loading frames before the first game tick. Publish the clear
			// snapshot now so those draws cannot prewarm the map's default clouds.
			if (AtmosphereActor)
			{
				AtmosphereActor->Tick(0.0f);
			}
			CapturePhase = bColumns ? ECapturePhase::ColumnAudit : ECapturePhase::FrameAudit;
			return;
		}

		BuildShotList(bAudit);
		if (Shots.Num() > 0)
		{
			CurrentShotIndex = 0;
			ApplyShot(0);
			CapturePhase = ECapturePhase::Warmup;
		}
	}
}

void ATailfinTestSceneActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (CapturePhase == ECapturePhase::ColumnAudit)
	{
		TickColumnAudit();
		return;
	}

	if (CapturePhase == ECapturePhase::FrameAudit)
	{
		TickFrameAudit();
		return;
	}

	if (CapturePhase == ECapturePhase::Idle || CapturePhase == ECapturePhase::Done)
	{
		return;
	}

	if (TestCamera && CockpitFrameMesh && CockpitFrameMesh->IsVisible())
	{
		CockpitFrameMesh->SetWorldLocationAndRotation(
			TestCamera->GetActorLocation(),
			TestCamera->GetActorRotation());
	}

	++FramesInPhase;
	SecondsInPhase += FMath::Clamp(DeltaSeconds, 0.0f, 0.1f);

	if (CapturePhase == ECapturePhase::Warmup)
	{
		const FTailfinTestShot& Shot = Shots[CurrentShotIndex];
		if (FramesInPhase >= Shot.MinWarmupFrames && SecondsInPhase >= Shot.MinWarmupSeconds)
		{
			if (Shot.bTriggerLightning && AtmosphereActor)
			{
				// ForceStrike submits its own snapshot. Hold that instant while the mesh reaches
				// the renderer, even if the first draw takes longer than the flash itself.
				bResumeAtmosphereTick = AtmosphereActor->IsActorTickEnabled();
				AtmosphereActor->SetActorTickEnabled(false);
				AtmosphereActor->TriggerLightningStrike(Shot.LightningSeedId);
				UE_LOG(LogTemp, Display, TEXT("Tailfin strike %d, light at %s, mesh visible %d"), Shot.LightningSeedId,
					*AtmosphereActor->LightningPointLight->GetComponentLocation().ToString(), AtmosphereActor->LightningBoltMesh->IsVisible());
				CapturePhase = ECapturePhase::LightningReady;
				FramesInPhase = 0;
				SecondsInPhase = 0.0f;
			}
			else
			{
				const FString FullPath = FPaths::Combine(ScreenshotOutputDir, Shot.FileName);
				FScreenshotRequest::RequestScreenshot(FullPath, false, false);
				CapturePhase = ECapturePhase::WaitScreenshotFlush;
				FramesInPhase = 0;
				SecondsInPhase = 0.0f;
			}
		}
	}
	else if (CapturePhase == ECapturePhase::LightningReady)
	{
		if (FramesInPhase >= 4)
		{
			const FTailfinTestShot& Shot = Shots[CurrentShotIndex];
			const FString FullPath = FPaths::Combine(ScreenshotOutputDir, Shot.FileName);
			FScreenshotRequest::RequestScreenshot(FullPath, false, false);
			CapturePhase = ECapturePhase::WaitScreenshotFlush;
			FramesInPhase = 0;
			SecondsInPhase = 0.0f;
		}
	}
	else if (CapturePhase == ECapturePhase::WaitScreenshotFlush)
	{
		if (!FScreenshotRequest::IsScreenshotRequested() && FramesInPhase >= 3)
		{
			if (bResumeAtmosphereTick && AtmosphereActor)
			{
				AtmosphereActor->SetActorTickEnabled(true);
				bResumeAtmosphereTick = false;
			}
			++CurrentShotIndex;
			if (CurrentShotIndex < Shots.Num())
			{
				ApplyShot(CurrentShotIndex);
				CapturePhase = ECapturePhase::Warmup;
			}
			else
			{
				CapturePhase = ECapturePhase::Done;
				UE_LOG(LogTemp, Display, TEXT("TailfinTestSceneActor: Finished capturing %d screenshots to %s"), Shots.Num(), *ScreenshotOutputDir);
				FPlatformMisc::RequestExit(false);
			}
		}
	}
}

void ATailfinTestSceneActor::SetCockpitFrameVisible(bool bVisible)
{
	if (CockpitFrameMesh)
	{
		CockpitFrameMesh->SetVisibility(bVisible);
	}
}

void ATailfinTestSceneActor::RebuildTestGeometry()
{
	BuildTerrainMesh();
	BuildCockpitFrameMesh();
	bGeometryBuilt = true;
}

void ATailfinTestSceneActor::BuildTerrainMesh()
{
	if (!TerrainMesh)
	{
		return;
	}

	constexpr int32 GridN = 96;
	constexpr float HalfSpanM = 80000.0f;
	const float StepM = (HalfSpanM * 2.0f) / static_cast<float>(GridN);

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FColor> Colors;

	const int32 VertSide = GridN + 1;
	Vertices.Reserve(VertSide * VertSide);
	Normals.Reserve(VertSide * VertSide);
	UVs.Reserve(VertSide * VertSide);
	Colors.Reserve(VertSide * VertSide);
	Triangles.Reserve(GridN * GridN * 6);

	for (int32 iy = 0; iy < VertSide; ++iy)
	{
		const float Ym = -HalfSpanM + static_cast<float>(iy) * StepM;
		for (int32 ix = 0; ix < VertSide; ++ix)
		{
			const float Xm = -HalfSpanM + static_cast<float>(ix) * StepM;
			const float Hm = ComputeTerrainHeightMeters(Xm, Ym);
			Vertices.Add(FVector(Xm * 100.0, Ym * 100.0, Hm * 100.0));

			const float EpsM = 120.0f;
			const float Hx = ComputeTerrainHeightMeters(Xm + EpsM, Ym) - ComputeTerrainHeightMeters(Xm - EpsM, Ym);
			const float Hy = ComputeTerrainHeightMeters(Xm, Ym + EpsM) - ComputeTerrainHeightMeters(Xm, Ym - EpsM);
			FVector N(-Hx, -Hy, 2.0f * EpsM);
			N.Normalize();
			Normals.Add(N);

			UVs.Add(FVector2D(static_cast<float>(ix) / GridN, static_cast<float>(iy) / GridN));

			FLinearColor Col;
			if (Hm < 2.0f)
			{
				Col = FLinearColor(0.04f, 0.08f, 0.14f);
			}
			else if (Hm < 450.0f)
			{
				Col = FLinearColor(0.08f, 0.12f, 0.07f);
			}
			else if (Hm < 1350.0f)
			{
				Col = FLinearColor(0.16f, 0.16f, 0.15f);
			}
			else
			{
				Col = FLinearColor(0.55f, 0.58f, 0.62f);
			}
			Colors.Add(Col.ToFColor(true));
		}
	}

	for (int32 iy = 0; iy < GridN; ++iy)
	{
		for (int32 ix = 0; ix < GridN; ++ix)
		{
			const int32 I00 = iy * VertSide + ix;
			const int32 I10 = I00 + 1;
			const int32 I01 = I00 + VertSide;
			const int32 I11 = I01 + 1;

			Triangles.Add(I00);
			Triangles.Add(I01);
			Triangles.Add(I10);

			Triangles.Add(I10);
			Triangles.Add(I01);
			Triangles.Add(I11);
		}
	}

	TerrainMesh->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		TerrainMesh->SetMaterial(0, Mat);
	}
	else if (UMaterialInterface* FallbackMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/EngineMaterials/WorldGridMaterial.WorldGridMaterial")))
	{
		TerrainMesh->SetMaterial(0, FallbackMat);
	}
}

void ATailfinTestSceneActor::BuildCockpitFrameMesh()
{
	if (!CockpitFrameMesh)
	{
		return;
	}

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FColor> Colors;

	const FColor FrameDark(28, 32, 38, 255);
	const FColor CoamingColor(18, 20, 24, 255);

	// Cockpit frame sits at ~0.90-1.05 m (< 1.6 m GlassDistMask threshold), leaving center open for windscreen rain.
	// Lower glareshield / instrument coaming
	AppendBoxToMesh(Vertices, Triangles, Normals, UVs, Colors,
		FVector(92.0, 0.0, -44.0), FVector(28.0, 120.0, 20.0), FRotator(-6.0f, 0.0f, 0.0f), CoamingColor);

	// Left A-pillar bow
	AppendBoxToMesh(Vertices, Triangles, Normals, UVs, Colors,
		FVector(96.0, -86.0, 16.0), FVector(4.5, 4.5, 46.0), FRotator(0.0f, 0.0f, -15.0f), FrameDark);

	// Right A-pillar bow
	AppendBoxToMesh(Vertices, Triangles, Normals, UVs, Colors,
		FVector(96.0, 86.0, 16.0), FVector(4.5, 4.5, 46.0), FRotator(0.0f, 0.0f, 15.0f), FrameDark);

	// Upper canopy arch
	AppendBoxToMesh(Vertices, Triangles, Normals, UVs, Colors,
		FVector(96.0, 0.0, 62.0), FVector(5.0, 84.0, 5.0), FRotator::ZeroRotator, FrameDark);

	CockpitFrameMesh->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	if (UMaterialInterface* Mat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")))
	{
		CockpitFrameMesh->SetMaterial(0, Mat);
	}
}

void ATailfinTestSceneActor::EnsureSceneActors()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	for (TActorIterator<ATailfinAtmosphereActor> It(World); It; ++It)
	{
		AtmosphereActor = *It;
		break;
	}
	if (!AtmosphereActor)
	{
		AtmosphereActor = World->SpawnActor<ATailfinAtmosphereActor>();
	}

	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
	{
		SkyAtmosphereActor = *It;
		break;
	}
	if (!SkyAtmosphereActor)
	{
		SkyAtmosphereActor = World->SpawnActor<ASkyAtmosphere>();
	}
	if (SkyAtmosphereActor && SkyAtmosphereActor->GetComponent())
	{
		USkyAtmosphereComponent* SkyComp = SkyAtmosphereActor->GetComponent();
		SkyComp->TransformMode = ESkyAtmosphereTransformMode::PlanetTopAtAbsoluteWorldOrigin;
		SkyComp->BottomRadius = 6371.0f;
		SkyComp->MarkRenderStateDirty();
	}

	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		PostProcessVolume = *It;
		break;
	}
	if (!PostProcessVolume)
	{
		PostProcessVolume = World->SpawnActor<APostProcessVolume>();
	}
	if (PostProcessVolume)
	{
		PostProcessVolume->bUnbound = true;
		PostProcessVolume->Settings.bOverride_AutoExposureMethod = true;
		PostProcessVolume->Settings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		PostProcessVolume->Settings.bOverride_AutoExposureBias = true;
		PostProcessVolume->Settings.AutoExposureBias = 0.0f;
		PostProcessVolume->Settings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		PostProcessVolume->Settings.AutoExposureApplyPhysicalCameraExposure = false;
	}

	if (!TestCamera)
	{
		TestCamera = World->SpawnActor<ACameraActor>();
	}
	if (TestCamera && TestCamera->GetCameraComponent())
	{
		TestCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		TestCamera->GetCameraComponent()->SetFieldOfView(90.0f);
	}

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (TestCamera)
		{
			PC->SetViewTarget(TestCamera);
		}
	}

	if (AtmosphereActor)
	{
		AtmosphereActor->AddTickPrerequisiteActor(this);
	}
}

void ATailfinTestSceneActor::BuildShotList(bool bAudit)
{
	Shots.Empty();

	auto AddShot = [&](
		const TCHAR* Name,
		ETailfinWeatherPreset Preset,
		bool bUseTod,
		ETailfinTimeOfDayPreset Tod,
		float SunEl,
		float SunAz,
		float Coverage,
		bool bTailfinSky,
		bool bAerial,
		bool bCockpit,
		bool bWingLights,
		bool bFrame,
		bool bLightning,
		int32 SeedId,
		float AltM,
		float PitchDeg,
		float CamAzDeg,
		float HeadingOffsetDeg,
		bool bAimMoon,
		int32 MinFrames,
		float MinSecs)
	{
		FTailfinTestShot S;
		S.FileName = Name;
		S.WeatherPreset = Preset;
		S.bUseTimeOfDayPreset = bUseTod;
		S.TimeOfDayPreset = Tod;
		S.SunElevationDeg = SunEl;
		S.SunAzimuthDeg = SunAz;
		S.CloudCoverage = Coverage;
		S.bCloudsVisible = true;
		S.bEnableTailfinSkyDome = bTailfinSky;
		S.bEnableAerialPerspective = bAerial;
		S.bCockpitMode = bCockpit;
		S.bEnableWingtipLights = bWingLights;
		S.bShowCockpitFrame = bFrame;
		S.bTriggerLightning = bLightning;
		S.LightningSeedId = SeedId;
		S.CameraAltMeters = AltM;
		S.CameraPitchDeg = PitchDeg;
		S.CameraAzimuthDeg = CamAzDeg;
		S.AircraftHeadingOffsetDeg = HeadingOffsetDeg;
		S.bAimAtMoon = bAimMoon;
		S.MinWarmupFrames = MinFrames;
		S.MinWarmupSeconds = MinSecs;
		Shots.Add(S);
	};

	if (bAudit)
	{
		// Seed zero is almost directly ahead. Keep the camera fixed for both strikes.
		FTailfinTestShot Strike;
		Strike.FileName = TEXT("01_strike_reference.png");
		Strike.WeatherPreset = ETailfinWeatherPreset::Thunderstorm;
		Strike.SunElevationDeg = -4.5f;
		Strike.CameraAltMeters = 1400.0f;
		Strike.CameraAzimuthDeg = 225.0f;
		Strike.bTriggerLightning = true;
		Shots.Add(Strike);
		Strike.FileName = TEXT("02_strike_transformed.png");
		Strike.bTransformAtmosphere = true;
		Shots.Add(Strike);

		FTailfinTestShot Split;
		Split.FileName = TEXT("03_split_inside_below.png");
		Split.WeatherPreset = ETailfinWeatherPreset::OvercastRain;
		Split.CloudCoverage = 0.85f;
		Split.bCockpitMode = true;
		Split.CameraAltMeters = 4400.0f;
		Split.SecondCameraAltMeters = 1200.0f;
		Shots.Add(Split);
		Split.FileName = TEXT("04_split_inside_above.png");
		Split.SecondCameraAltMeters = 9000.0f;
		Shots.Add(Split);
		return;
	}

	// 1-6: Weather Presets
	AddShot(TEXT("01_weather_sky_clear.png"),      ETailfinWeatherPreset::SkyClear,      false, ETailfinTimeOfDayPreset::Midday, 14.0f, 245.0f, 0.50f, true, true, false, false, false, false, 0, 1800.0f, 2.0f, 235.0f, 0.0f, false, 20, 0.4f);
	AddShot(TEXT("02_weather_golden_cumulus.png"), ETailfinWeatherPreset::GoldenCumulus, false, ETailfinTimeOfDayPreset::Sunset, 10.0f, 245.0f, 0.55f, true, true, false, false, false, false, 0, 1800.0f, 3.0f, 235.0f, 0.0f, false, 28, 0.6f);
	AddShot(TEXT("03_weather_clear_alpine.png"),   ETailfinWeatherPreset::ClearAlpine,   false, ETailfinTimeOfDayPreset::Midday, 22.0f, 230.0f, 0.45f, true, true, false, false, false, false, 0, 1800.0f, 2.0f, 220.0f, 0.0f, false, 28, 0.6f);
	AddShot(TEXT("04_weather_overcast_rain.png"),  ETailfinWeatherPreset::OvercastRain,  false, ETailfinTimeOfDayPreset::Midday, 18.0f, 230.0f, 0.72f, true, true, false, false, false, false, 0, 1800.0f, 2.0f, 220.0f, 0.0f, false, 28, 0.6f);
	AddShot(TEXT("05_weather_thunderstorm.png"),   ETailfinWeatherPreset::Thunderstorm,  false, ETailfinTimeOfDayPreset::Sunset,  6.0f, 250.0f, 0.68f, true, true, false, false, false, false, 0, 2000.0f, 3.0f, 240.0f, 0.0f, false, 28, 0.6f);
	AddShot(TEXT("06_weather_imc_storm.png"),      ETailfinWeatherPreset::ImcStorm,      false, ETailfinTimeOfDayPreset::Midday, 10.0f, 245.0f, 0.85f, true, true, false, true,  false, false, 0, 3600.0f, 0.0f, 235.0f, 0.0f, false, 28, 0.6f);

	// 7-11: Time of Day Presets
	AddShot(TEXT("07_tod_dawn.png"),   ETailfinWeatherPreset::GoldenCumulus, true, ETailfinTimeOfDayPreset::Dawn,    6.0f,  95.0f, 0.50f, true, true, false, false, false, false, 0, 1800.0f, 4.0f,  95.0f, 0.0f, false, 28, 0.6f);
	AddShot(TEXT("08_tod_midday.png"), ETailfinWeatherPreset::GoldenCumulus, true, ETailfinTimeOfDayPreset::Midday, 52.0f, 180.0f, 0.50f, true, true, false, false, false, false, 0, 1800.0f, 4.0f, 165.0f, 0.0f, false, 28, 0.6f);
	AddShot(TEXT("09_tod_sunset.png"), ETailfinWeatherPreset::GoldenCumulus, true, ETailfinTimeOfDayPreset::Sunset,  3.0f, 263.0f, 0.50f, true, true, false, false, false, false, 0, 1800.0f, 4.0f, 263.0f, 0.0f, false, 28, 0.6f);
	AddShot(TEXT("10_tod_dusk.png"),   ETailfinWeatherPreset::GoldenCumulus, true, ETailfinTimeOfDayPreset::Dusk,   -3.0f, 268.0f, 0.50f, true, true, false, false, false, false, 0, 1800.0f, 4.0f, 268.0f, 0.0f, false, 28, 0.6f);
	AddShot(TEXT("11_tod_night.png"),  ETailfinWeatherPreset::GoldenCumulus, true, ETailfinTimeOfDayPreset::Night, -12.0f, 278.0f, 0.22f, true, true, false, false, false, false, 0, 1800.0f, 8.0f, 278.0f, 0.0f, true,  28, 0.6f);

	// 12-14: Cloud Altitudes & Hybrid UE SkyAtmosphere
	AddShot(TEXT("12_clouds_below_deck.png"),     ETailfinWeatherPreset::GoldenCumulus, false, ETailfinTimeOfDayPreset::Sunset, 14.0f, 245.0f, 0.72f, true,  true,  false, false, false, false, 0, 1500.0f, 14.0f, 240.0f, 0.0f, false, 30, 0.6f);
	AddShot(TEXT("13_clouds_above_deck.png"),     ETailfinWeatherPreset::GoldenCumulus, false, ETailfinTimeOfDayPreset::Sunset,  8.0f, 245.0f, 0.75f, true,  true,  false, false, false, false, 0, 9400.0f, -8.0f, 240.0f, 0.0f, false, 30, 0.6f);
	AddShot(TEXT("14_clouds_hybrid_ue_sky.png"),  ETailfinWeatherPreset::GoldenCumulus, false, ETailfinTimeOfDayPreset::Sunset, 14.0f, 245.0f, 0.50f, false, false, false, false, false, false, 0, 1800.0f,  5.0f, 235.0f, 0.0f, false, 30, 0.6f);

	// 15: Lightning Strike
	AddShot(TEXT("15_lightning_strike.png"),      ETailfinWeatherPreset::Thunderstorm,  false, ETailfinTimeOfDayPreset::Dusk,  -4.5f, 255.0f, 0.52f, true,  true,  false, false, false, true,  1, 1400.0f,  2.0f, 225.0f, 26.0f, false, 28, 0.6f);

	// 16-17: Cockpit Rain
	AddShot(TEXT("16_cockpit_rain_overcast.png"),     ETailfinWeatherPreset::OvercastRain, false, ETailfinTimeOfDayPreset::Midday, 14.0f, 230.0f, 0.76f, true, true, true, false, true, false, 0, 1800.0f, 1.0f, 220.0f, 0.0f, false, 45, 2.5f);
	AddShot(TEXT("17_cockpit_rain_thunderstorm.png"), ETailfinWeatherPreset::Thunderstorm, false, ETailfinTimeOfDayPreset::Sunset,  2.0f, 250.0f, 0.74f, true, true, true, false, true, true,  1, 2000.0f, 1.5f, 235.0f, 0.0f, false, 45, 2.5f);
}

void ATailfinTestSceneActor::ApplyShot(int32 Index)
{
	if (!Shots.IsValidIndex(Index))
	{
		return;
	}

	const FTailfinTestShot& Shot = Shots[Index];
	FramesInPhase = 0;
	SecondsInPhase = 0.0f;

	if (Shot.SecondCameraAltMeters > 0.0f)
	{
		const bool bCutOnly = SecondCamera != nullptr;
		APlayerController* Player = bCutOnly ? UGameplayStatics::GetPlayerController(this, 1) : UGameplayStatics::CreatePlayer(this);
		if (!SecondCamera)
		{
			SecondCamera = GetWorld()->SpawnActor<ACameraActor>();
		}
		if (!Player || !SecondCamera)
		{
			UE_LOG(LogTemp, Error, TEXT("Tailfin audit requires a second local player and camera."));
			FPlatformMisc::RequestExitWithStatus(false, 1);
			return;
		}
		const FVector Direction = TailfinMath::TailfinDirToUE(FTailfinSkyPaletteMath::ComputeSunDirection(0, Shot.CameraAzimuthDeg));
		const FRotator Rotation(-Shot.CameraPitchDeg, Direction.Rotation().Yaw + 180.0, 0);
		SecondCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		SecondCamera->GetCameraComponent()->SetFieldOfView(90);
		SecondCamera->SetActorLocationAndRotation(FVector(0, 0, Shot.SecondCameraAltMeters * 100.0), Rotation);
		Player->SetViewTarget(SecondCamera);
		Player->SetControlRotation(Rotation);
		if (Player->PlayerCameraManager)
		{
			Player->PlayerCameraManager->SetGameCameraCutThisFrame();
		}
		// The second capture changes only player two. Preserve player one's history and glass.
		if (bCutOnly)
		{
			return;
		}
	}

	FRotator CamRot;
	if (Shot.bAimAtMoon)
	{
		const FVector MoonDirUE = TailfinMath::TailfinDirToUE(TailfinConstants::GetMoonDirectionTF());
		CamRot = MoonDirUE.Rotation();
		CamRot.Pitch = Shot.CameraPitchDeg;
	}
	else
	{
		const FVector AzDirUE = TailfinMath::TailfinDirToUE(
			FTailfinSkyPaletteMath::ComputeSunDirection(0.0f, Shot.CameraAzimuthDeg));
		CamRot = AzDirUE.Rotation();
		CamRot.Pitch = Shot.CameraPitchDeg;
	}
	CamRot.Roll = 0.0f;

	const FVector CamPos(0.0, 0.0, static_cast<double>(Shot.CameraAltMeters) * 100.0);
	if (TestCamera)
	{
		TestCamera->SetActorLocationAndRotation(CamPos, CamRot);
	}

	if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
	{
		if (TestCamera)
		{
			PC->SetViewTarget(TestCamera);
		}
		PC->SetControlRotation(CamRot);
		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->UpdateCamera(0.0f);
		}
	}

	SetCockpitFrameVisible(Shot.bShowCockpitFrame);
	if (CockpitFrameMesh && TestCamera && Shot.bShowCockpitFrame)
	{
		CockpitFrameMesh->SetWorldLocationAndRotation(CamPos, CamRot);
	}

	if (SkyAtmosphereActor && SkyAtmosphereActor->GetComponent())
	{
		const FLinearColor LumFactor = !Shot.bEnableTailfinSkyDome
			? FLinearColor(4.5f, 4.5f, 4.8f)
			: FLinearColor(1.0f, 1.0f, 1.0f);
		SkyAtmosphereActor->GetComponent()->SetSkyLuminanceFactor(LumFactor);
	}

	if (AtmosphereActor)
	{
		if (Shot.bTransformAtmosphere)
		{
			AtmosphereActor->SetActorLocationAndRotation(FVector(100000, 0, 0), FRotator(15, 70, 20));
		}
		else if (Shot.SecondCameraAltMeters > 0.0f)
		{
			AtmosphereActor->SetActorTransform(FTransform::Identity);
		}
		const FVector HorizFwdUE = FRotator(0.0f, CamRot.Yaw + Shot.AircraftHeadingOffsetDeg, 0.0f).Vector();
		AtmosphereActor->bCloudsVisible = Shot.bCloudsVisible;
		AtmosphereActor->CloudCoverage = Shot.CloudCoverage;
		AtmosphereActor->bEnableTailfinSkyDome = Shot.bEnableTailfinSkyDome;
		AtmosphereActor->bEnableAerialPerspective = Shot.bEnableAerialPerspective;
		AtmosphereActor->bCockpitMode = Shot.bCockpitMode;
		AtmosphereActor->bEnableWingtipLights = Shot.bEnableWingtipLights;
		AtmosphereActor->AircraftVelocityUE = HorizFwdUE * 10800.0;

		AtmosphereActor->SetWeatherPreset(Shot.WeatherPreset);
		if (Shot.bUseTimeOfDayPreset)
		{
			AtmosphereActor->SetTimeOfDayPreset(Shot.TimeOfDayPreset);
		}
		else
		{
			AtmosphereActor->bUseTimeOfDayPreset = false;
			AtmosphereActor->SunElevationDeg = Shot.SunElevationDeg;
			AtmosphereActor->SunAzimuthDeg = Shot.SunAzimuthDeg;
		}
		AtmosphereActor->ResetTemporalHistory();
	}
}
