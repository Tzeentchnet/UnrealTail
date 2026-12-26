#include "TailfinTestSceneActor.h"
#include "TailfinAtmosphereActor.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "UnrealClient.h"

// Repeat the same flight with r.Tailfin.Interleave set to 0 and 1 in separate
// processes so both runs have identical wind, camera motion and jitter indices.
void ATailfinTestSceneActor::TickColumnAudit()
{
	const int32 Frame = ++FrameAuditIndex;
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!AtmosphereActor || !TestCamera || !Player || !Player->PlayerCameraManager)
	{
		UE_LOG(LogTemp, Error, TEXT("Tailfin column audit requires a camera, controller and atmosphere."));
		FPlatformMisc::RequestExitWithStatus(false, 1);
		return;
	}

	if (Frame == 8)
	{
		AtmosphereActor->MaxCloudRawLongEdge = 1920;
		AtmosphereActor->CloudResolutionScale = 0.74f;
		AtmosphereActor->SetWeatherPreset(ETailfinWeatherPreset::GoldenCumulus);
	}
	else if (Frame >= 33 && Frame <= 40)
	{
		TestCamera->AddActorWorldOffset(FVector(180, 0, 0));
	}
	else if (Frame >= 41 && Frame <= 46)
	{
		TestCamera->AddActorLocalRotation(FRotator(0, 1, 0));
	}
	else if (Frame == 50)
	{
		TestCamera->GetCameraComponent()->SetFieldOfView(65);
		Player->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	else if (Frame == 60)
	{
		AtmosphereActor->SetWeatherPreset(ETailfinWeatherPreset::Thunderstorm);
	}
	else if (Frame == 70)
	{
		AtmosphereActor->TriggerLightningStrike(0);
	}
	else if (Frame == 80)
	{
		AtmosphereActor->CloudCoverage = 0.98f;
		AtmosphereActor->SetWeatherPreset(ETailfinWeatherPreset::OvercastRain);
		TestCamera->SetActorLocation(FVector(0, 0, 440000));
		Player->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
	else if (Frame == 100)
	{
		UE_LOG(LogTemp, Display, TEXT("Tailfin column audit complete in %s"), *ScreenshotOutputDir);
		CapturePhase = ECapturePhase::Done;
		FPlatformMisc::RequestExit(false);
		return;
	}

	if (Frame == 19 || Frame == 23 || Frame == 27)
	{
		Player->ConsoleCommand(TEXT("ProfileGPU"));
	}
	if ((Frame >= 31 && Frame <= 51) || Frame == 70 || Frame == 95)
	{
		const FString Name = FString::Printf(TEXT("column_%03d.png"), Frame);
		FScreenshotRequest::RequestScreenshot(ScreenshotOutputDir / Name, false, false);
	}
}

// -CaptureTailfinFrames runs in a fresh game process. Keep camera changes separate
// from ApplyShot's explicit history reset so the render pass must detect them.
void ATailfinTestSceneActor::TickFrameAudit()
{
	const int32 Frame = ++FrameAuditIndex;
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (!AtmosphereActor || !TestCamera || !Player || !Player->PlayerCameraManager || (Frame > 96 && !SecondCamera))
	{
		UE_LOG(LogTemp, Error, TEXT("Tailfin frame audit is missing a camera, controller or atmosphere."));
		FPlatformMisc::RequestExitWithStatus(false, 1);
		return;
	}

	switch (Frame)
	{
	case 18:
	{
		// Exercise the near march before any cascade has been allocated.
		FTailfinTestShot Cockpit;
		Cockpit.WeatherPreset = ETailfinWeatherPreset::ImcStorm;
		Cockpit.bCockpitMode = true;
		Cockpit.bShowCockpitFrame = true;
		Shots.Add(Cockpit);
		ApplyShot(Shots.Num() - 1);
		break;
	}
	case 32:
		SetCockpitFrameVisible(false);
		AtmosphereActor->bCockpitMode = false;
		AtmosphereActor->SetWeatherPreset(ETailfinWeatherPreset::GoldenCumulus);
		break;
	case 56:
		TestCamera->AddActorLocalRotation(FRotator(0, 0, 90));
		break;
	case 64:
		TestCamera->GetCameraComponent()->SetFieldOfView(65);
		Player->PlayerCameraManager->SetGameCameraCutThisFrame();
		break;
	case 72:
		AtmosphereActor->CloudResolutionScale = 0.5f;
		break;
	case 80:
		AtmosphereActor->SetWeatherPreset(ETailfinWeatherPreset::SkyClear);
		break;
	case 96:
	{
		FTailfinTestShot Split;
		Split.WeatherPreset = ETailfinWeatherPreset::OvercastRain;
		Split.CameraAltMeters = 9000;
		Split.CameraPitchDeg = -8;
		Split.SecondCameraAltMeters = 1200;
		AtmosphereActor->CloudResolutionScale = 0.74f;
		TestCamera->GetCameraComponent()->SetFieldOfView(90);
		Shots.Add(Split);
		ApplyShot(Shots.Num() - 1);
		break;
	}
	case 120:
		// Pillarbox just the second view within its half of the backbuffer.
		SecondCamera->GetCameraComponent()->SetAspectRatio(16.0f / 9.0f);
		SecondCamera->GetCameraComponent()->bConstrainAspectRatio = true;
		break;
	case 128:
		SecondCamera->SetActorLocation(FVector(0, 0, 900000));
		break;
	case 144:
		TestCamera->SetActorLocation(FVector(0, 0, 120000));
		break;
	case 160:
		// Put both lights ahead of the camera inside the near march for inspection.
		SecondCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		AtmosphereActor->bWeatherFxVisible = false;
		AtmosphereActor->SetWeatherPreset(ETailfinWeatherPreset::ImcStorm);
		AtmosphereActor->WingAftMeters = -32;
		AtmosphereActor->WingRightMeters = 14;
		AtmosphereActor->WingUpMeters = 2;
		break;
	case 164:
		// At a fixed 60 Hz the second strobe pulse starts at 2.70 s. Hold wind
		// and pulse phase fixed for 20 frames per comparison.
		AtmosphereActor->SetActorTickEnabled(false);
		AtmosphereActor->Tick(0.0f);
		break;
	case 184:
		AtmosphereActor->bEnableWingtipLights = true;
		AtmosphereActor->Tick(0.0f);
		break;
	case 204:
		// Keep the same snapshot to test history recovery without a preset reset.
		Player->ConsoleCommand(TEXT("r.Tailfin.DenseIMC 0"));
		break;
	case 224:
		Player->ConsoleCommand(TEXT("r.Tailfin.DenseIMC 1"));
		break;
	case 228:
		AtmosphereActor->SetWeatherPreset(ETailfinWeatherPreset::OvercastRain);
		AtmosphereActor->Tick(0.0f);
		break;
	case 236:
		UE_LOG(LogTemp, Display, TEXT("Tailfin frame audit complete in %s"), *ScreenshotOutputDir);
		CapturePhase = ECapturePhase::Done;
		FPlatformMisc::RequestExit(false);
		return;
	}

	if (Frame == 127 || Frame == 143 || Frame == 159)
	{
		UE_LOG(LogTemp, Display, TEXT("TailfinLight primary=%.0f secondary=%.0f sun=%.6f sky=%.6f"),
			TestCamera->GetActorLocation().Z * 0.01, SecondCamera->GetActorLocation().Z * 0.01,
			AtmosphereActor->SunDirectionalLight->Intensity, AtmosphereActor->SkyLight->Intensity);
	}

	if (Frame == 15 || Frame == 24 || Frame == 31 || Frame == 47 || Frame == 79 || Frame == 199 || Frame == 219)
	{
		Player->ConsoleCommand(TEXT("ProfileGPU"));
	}
	if (Frame == 30 || (Frame >= 118 && Frame <= 123) || Frame == 142 || Frame == 158 ||
		Frame == 183 || Frame == 203 || Frame == 223)
	{
		const FString Name = FString::Printf(TEXT("frame_%03d.png"), Frame);
		FScreenshotRequest::RequestScreenshot(ScreenshotOutputDir / Name, false, false);
	}
}
