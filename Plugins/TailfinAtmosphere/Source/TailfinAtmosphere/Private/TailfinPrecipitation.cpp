#include "TailfinPrecipitation.h"

namespace
{
	constexpr float RainBoxXZ = 48.0f;
	constexpr float RainBoxY = 24.0f;
	constexpr float VaporBoxX = 64.0f;
	constexpr float VaporBoxY = 38.0f;
	constexpr float VaporBoxZ = 72.0f;
	constexpr float RainScrollWrapMult = 8.0f;
	constexpr float WetRiseSeconds = 2.0f;
	constexpr float WetDrySeconds = 8.0f;

	FORCEINLINE float PosFmod(float A, float M)
	{
		const float R = FMath::Fmod(A, M);
		return R < 0.0f ? R + M : R;
	}
}

void FTailfinPrecipitationState::UpdateWingLights(
	const FTailfinWingLightsConfig& Config,
	float Elapsed,
	const FQuat& AircraftQuatUE,
	const FVector3f& AircraftPosTF)
{
	WingLightsEnabled = Config.bEnabled ? 1.0f : 0.0f;
	if (!Config.bEnabled)
	{
		StrobePulse = 0.0f;
		return;
	}

	// Config offsets are in Tailfin local meters (+Right, +Up, +Aft).
	// Convert local offset to UE local cm: Forward = -Aft, Right = +Right, Up = +Up.
	const FVector PortLocalUE(-Config.AftM * 100.0, -Config.RightM * 100.0, Config.UpM * 100.0);
	const FVector StbdLocalUE(-Config.AftM * 100.0, Config.RightM * 100.0, Config.UpM * 100.0);

	const FVector PortOffsetUE = AircraftQuatUE.RotateVector(PortLocalUE);
	const FVector StbdOffsetUE = AircraftQuatUE.RotateVector(StbdLocalUE);

	PortWingPosTF = AircraftPosTF + TailfinMath::UEtoTailfinMeters(PortOffsetUE);
	StbdWingPosTF = AircraftPosTF + TailfinMath::UEtoTailfinMeters(StbdOffsetUE);

	const float Phase = PosFmod(Elapsed, 1.35f);
	if (Phase < 0.045f)
	{
		StrobePulse = 1.0f;
	}
	else if (Phase < 0.09f)
	{
		StrobePulse = FMath::Exp(-(Phase - 0.045f) / 0.015f);
	}
	else
	{
		StrobePulse = 0.0f;
	}
}

void FTailfinPrecipitationState::UpdatePrecipitationAndWindshield(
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
	bool bWeatherChangedJump)
{
	const float FlowX = -CurWindSpeedX * 0.45f;
	const float FlowZ = -CurWindSpeedZ * 0.45f;
	VaporScroll.X = FMath::Fmod(VaporScroll.X + FlowX * DeltaSeconds, VaporBoxX * RainScrollWrapMult);
	VaporScroll.Y = FMath::Fmod(VaporScroll.Y - 2.4f * DeltaSeconds, VaporBoxY * RainScrollWrapMult);
	VaporScroll.Z = FMath::Fmod(VaporScroll.Z + FlowZ * DeltaSeconds, VaporBoxZ * RainScrollWrapMult);

	constexpr float RainFallMps = 9.0f;
	constexpr float RainWrapXZ = RainBoxXZ * RainScrollWrapMult;
	constexpr float RainWrapY = RainBoxY * RainScrollWrapMult;
	const FVector3f RainWorldVel(-CurWindSpeedX, -RainFallMps, -CurWindSpeedZ);
	RainScroll += RainWorldVel * DeltaSeconds;
	RainScroll.X = PosFmod(RainScroll.X, RainWrapXZ);
	RainScroll.Y = PosFmod(RainScroll.Y, RainWrapY);
	RainScroll.Z = PosFmod(RainScroll.Z, RainWrapXZ);

	const float ExteriorPrecipMask = bIsImcStorm
		? 1.0f
		: FMath::Lerp(0.8f, 1.0f, FMath::Clamp(LocalInCloudSmooth * 1.85f, 0.0f, 1.0f));
	const float EffectiveExteriorRain = CurRainIntensity * ExteriorPrecipMask;
	const bool bShowRain = bWeatherFxVisible && EffectiveExteriorRain > 0.04f;
	if (bShowRain)
	{
		ApparentRainVelTF = RainWorldVel - AircraftVelTF;
		RainMinCamDist = bIsCockpit ? 1.8f : 2.6f;
		RainOpacity = EffectiveExteriorRain * (bIsCockpit ? 0.45f : 1.0f);
	}
	else
	{
		RainOpacity = 0.0f;
	}

	const bool bShowVapor = bCloudsActive && bWeatherFxVisible && LocalInCloudSmooth >= 0.12f;
	if (bShowVapor)
	{
		VaporOpacity = TailfinMath::SmoothStep(LocalInCloudSmooth, 0.12f, 0.65f);
		ApparentVaporVelTF = FVector3f(FlowX - AircraftVelTF.X, -2.4f - AircraftVelTF.Y, FlowZ - AircraftVelTF.Z);
		VaporMinCamDist = bIsCockpit ? 4.2f : 15.8f;
	}
	else
	{
		VaporOpacity = 0.0f;
	}

	AircraftSpeedNorm = FMath::Clamp(AircraftVelTF.Size() / 108.0f, 0.25f, 1.35f);

	// CockpitInvRotTF maps a Tailfin world direction to cockpit local frame (+X right, +Y up, -Z forward).
	CockpitInvRotTF = FMatrix44f::Identity;
	if (bHasCockpitQuat)
	{
		const FVector3f RightTF = TailfinMath::UEtoTailfinDir(CockpitQuatUE.GetRightVector());
		const FVector3f UpTF = TailfinMath::UEtoTailfinDir(CockpitQuatUE.GetUpVector());
		const FVector3f BackTF = -TailfinMath::UEtoTailfinDir(CockpitQuatUE.GetForwardVector());
		// Store rows in HLSL row-major / column-vector mul(M, v) convention: M.M[row][col]
		CockpitInvRotTF.M[0][0] = RightTF.X; CockpitInvRotTF.M[0][1] = RightTF.Y; CockpitInvRotTF.M[0][2] = RightTF.Z;
		CockpitInvRotTF.M[1][0] = UpTF.X;    CockpitInvRotTF.M[1][1] = UpTF.Y;    CockpitInvRotTF.M[1][2] = UpTF.Z;
		CockpitInvRotTF.M[2][0] = BackTF.X;  CockpitInvRotTF.M[2][1] = BackTF.Y;  CockpitInvRotTF.M[2][2] = BackTF.Z;
	}
	else
	{
		const FVector3f FwdHoriz = FVector3f(FallbackFwdTF.X, 0.0f, FallbackFwdTF.Z).GetSafeNormal();
		const FVector3f RightHoriz(-FwdHoriz.Z, 0.0f, FwdHoriz.X);
		CockpitInvRotTF.M[0][0] = RightHoriz.X; CockpitInvRotTF.M[0][1] = 0.0f; CockpitInvRotTF.M[0][2] = RightHoriz.Z;
		CockpitInvRotTF.M[1][0] = 0.0f;         CockpitInvRotTF.M[1][1] = 1.0f; CockpitInvRotTF.M[1][2] = 0.0f;
		CockpitInvRotTF.M[2][0] = -FwdHoriz.X;  CockpitInvRotTF.M[2][1] = 0.0f; CockpitInvRotTF.M[2][2] = -FwdHoriz.Z;
	}

	const float ActivePrecip = bWeatherFxVisible ? FMath::Max(CurRainIntensity, LocalInCloudSmooth * 0.85f) : 0.0f;
	const float TargetWetness = ActivePrecip > 0.02f ? FMath::Min(1.0f, ActivePrecip * 1.15f) : 0.0f;

	if (!bWeatherFxVisible)
	{
		Wetness = 0.0f;
	}
	else if (bWeatherChangedJump)
	{
		Wetness = TargetWetness > 0.02f ? FMath::Max(Wetness, TargetWetness * 0.82f) : 0.0f;
	}
	else if (TargetWetness > Wetness)
	{
		Wetness = FMath::Min(TargetWetness, Wetness + DeltaSeconds / WetRiseSeconds);
	}
	else
	{
		Wetness = FMath::Max(TargetWetness, Wetness - DeltaSeconds / WetDrySeconds);
	}

	RainImpactRate = ActivePrecip * AircraftSpeedNorm * 0.95f;
	FlowTime += DeltaSeconds * FMath::Max(0.16f, RainImpactRate) * 1.76f;

	if (!bIsCockpit || !bWeatherFxVisible || Wetness <= 0.008f)
	{
		CockpitRainStrength = 0.0f;
	}
	else
	{
		CockpitRainStrength = FMath::Max(ActivePrecip, Wetness);
	}
}

void FTailfinPrecipitationState::ShiftOrigin(float ShiftX, float ShiftZ)
{
	ParticleOrigin.X = FMath::Fmod(ParticleOrigin.X + ShiftX, RainBoxXZ * VaporBoxX);
	ParticleOrigin.Y = FMath::Fmod(ParticleOrigin.Y + ShiftZ, RainBoxXZ * VaporBoxZ);
}

void FTailfinPrecipitationState::Reset()
{
	VaporScroll = FVector3f::ZeroVector;
	ParticleOrigin = FVector2f::ZeroVector;
	RainScroll = FVector3f::ZeroVector;
}
