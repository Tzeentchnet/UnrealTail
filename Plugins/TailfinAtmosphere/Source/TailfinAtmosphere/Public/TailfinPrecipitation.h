#pragma once

#include "CoreMinimal.h"
#include "TailfinWeatherTypes.h"

struct TAILFINATMOSPHERE_API FTailfinWingLightsConfig
{
	bool bEnabled = false;
	float RightM = 6.2f;
	float UpM = 0.1f;
	float AftM = 0.4f;
};

struct TAILFINATMOSPHERE_API FTailfinPrecipitationState
{
	// Wing lights
	float WingLightsEnabled = 0.0f;
	float StrobePulse = 0.0f;
	FVector3f PortWingPosTF = FVector3f::ZeroVector;
	FVector3f StbdWingPosTF = FVector3f::ZeroVector;

	// Rain & Vapor particle state
	FVector2f ParticleOrigin = FVector2f::ZeroVector;
	FVector3f RainScroll = FVector3f::ZeroVector;
	FVector3f VaporScroll = FVector3f::ZeroVector;
	FVector3f ApparentRainVelTF = FVector3f(0.0f, -9.0f, 108.0f);
	FVector3f ApparentVaporVelTF = FVector3f(0.0f, 0.0f, 108.0f);
	float RainOpacity = 0.0f;
	float VaporOpacity = 0.0f;
	float RainMinCamDist = 2.6f;
	float VaporMinCamDist = 3.6f;

	// Windshield rain state
	FMatrix44f CockpitInvRotTF = FMatrix44f::Identity;
	float FlowTime = 0.0f;
	float RainImpactRate = 0.0f;
	float Wetness = 0.0f;
	float CockpitRainStrength = 0.0f;
	float AircraftSpeedNorm = 0.85f;

	void UpdateWingLights(
		const FTailfinWingLightsConfig& Config,
		float Elapsed,
		const FQuat& AircraftQuatUE,
		const FVector3f& AircraftPosTF);

	void UpdatePrecipitationAndWindshield(
		float DeltaSeconds,
		bool bIsCockpit,
		bool bWeatherFxVisible,
		bool bCloudsActive,
		bool bIsImcStorm,
		float CurRainIntensity,
		float LocalInCloudSmooth,
		float CurWindSpeedX,
		float CurWindSpeedZ,
		const FVector3f& AircraftVelTF,
		const FQuat& CockpitQuatUE,
		bool bHasCockpitQuat,
		const FVector3f& FallbackFwdTF,
		bool bWeatherChangedJump);

	void ShiftOrigin(float ShiftX, float ShiftZ);
	void Reset();
};
