#pragma once

#include "CoreMinimal.h"
#include "TailfinWeatherTypes.generated.h"

namespace TailfinConstants
{
	inline constexpr float DefaultCruiseAltM = 12000.0f;

	inline constexpr int32 Noise3DSize = 96;
	inline constexpr int32 Detail3DSize = 64;
	inline constexpr int32 WeatherTexSize = 256;
	inline constexpr float WeatherWorldSpan = 64000.0f;
	inline constexpr float InvWeatherWorldSpan = 1.0f / WeatherWorldSpan;

	inline constexpr float EarthRadiusM = 6371000.0f;
	inline constexpr float EarthCurvatureFactor = 0.5f / EarthRadiusM;
	inline constexpr float MaxCloudDist = 115000.0f;
	inline constexpr int32 MarchIters = 132;

	inline constexpr float CloudRot37Cos = 0.7986355f;
	inline constexpr float CloudRot37Sin = 0.601815f;
	inline constexpr float CloudGoldenInv = 0.6180339f;
	inline constexpr float CloudRot58Cos = 0.5299193f;
	inline constexpr float CloudRot58Sin = -0.8480481f;
	inline constexpr float CloudClusterScale = 2.15f;

	inline constexpr float CloudRtScale = 0.74f;
	inline constexpr int32 MaxCloudRtLongEdge = 1280;
	inline constexpr int32 MaxCloudResolveEdge = 2304;

	inline constexpr float SolarMinDeg = -12.0f;
	inline constexpr float SolarMaxDeg = 65.0f;

	inline constexpr double MetersPerLatDeg = 111320.0;
	inline constexpr double DefaultOriginLat = 47.0;
	inline constexpr double DefaultOriginLon = 8.0;

	/** Fixed moon direction from src/config/celestial.ts in Tailfin Y-up metres space. */
	inline FVector3f GetMoonDirectionTF()
	{
		return FVector3f(-0.53f, 0.29f, -0.795f).GetSafeNormal();
	}
}

namespace TailfinMath
{
	FORCEINLINE float SmoothStep(float X, float Edge0, float Edge1)
	{
		if (X <= Edge0) return 0.0f;
		if (X >= Edge1) return 1.0f;
		const float T = (X - Edge0) / (Edge1 - Edge0);
		return T * T * (3.0f - 2.0f * T);
	}

	FORCEINLINE float Clamp01(float X)
	{
		return FMath::Clamp(X, 0.0f, 1.0f);
	}

	FORCEINLINE float Fract(float X)
	{
		return X - FMath::FloorToFloat(X);
	}

	/** Convert UE world position (Z-up cm) to Tailfin local space (Y-up m: +X East, +Y Up, -Z North). */
	FORCEINLINE FVector3f UEtoTailfinMeters(const FVector& UEPos)
	{
		return FVector3f(
			static_cast<float>(UEPos.X * 0.01),
			static_cast<float>(UEPos.Z * 0.01),
			static_cast<float>(-UEPos.Y * 0.01));
	}

	/** Convert Tailfin position (Y-up m) back to UE world space (Z-up cm). */
	FORCEINLINE FVector TailfinMetersToUE(const FVector3f& TFPos)
	{
		return FVector(
			static_cast<double>(TFPos.X) * 100.0,
			static_cast<double>(-TFPos.Z) * 100.0,
			static_cast<double>(TFPos.Y) * 100.0);
	}

	/** Convert UE direction vector (Z-up) to Tailfin direction vector (Y-up). */
	FORCEINLINE FVector3f UEtoTailfinDir(const FVector& UEDir)
	{
		return FVector3f(
			static_cast<float>(UEDir.X),
			static_cast<float>(UEDir.Z),
			static_cast<float>(-UEDir.Y)).GetSafeNormal();
	}

	/** Convert Tailfin direction vector (Y-up) to UE direction vector (Z-up). */
	FORCEINLINE FVector TailfinDirToUE(const FVector3f& TFDir)
	{
		return FVector(
			static_cast<double>(TFDir.X),
			static_cast<double>(-TFDir.Z),
			static_cast<double>(TFDir.Y)).GetSafeNormal();
	}
}

UENUM(BlueprintType)
enum class ETailfinWeatherPreset : uint8
{
	SkyClear       UMETA(DisplayName = "SKC - Sky Clear"),
	GoldenCumulus  UMETA(DisplayName = "Golden Cumulus (VFR)"),
	ClearAlpine    UMETA(DisplayName = "Clear Alpine (CAVOK)"),
	OvercastRain   UMETA(DisplayName = "Overcast Rain (MVFR)"),
	Thunderstorm   UMETA(DisplayName = "Thunderstorm (CB)"),
	ImcStorm       UMETA(DisplayName = "IMC Blind (IFR)")
};

UENUM(BlueprintType)
enum class ETailfinTimeOfDayPreset : uint8
{
	Dawn   UMETA(DisplayName = "Dawn"),
	Midday UMETA(DisplayName = "Midday"),
	Sunset UMETA(DisplayName = "Sunset"),
	Dusk   UMETA(DisplayName = "Dusk"),
	Night  UMETA(DisplayName = "Night")
};

USTRUCT(BlueprintType)
struct TAILFINATMOSPHERE_API FTailfinWeatherStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Cloud")
	float CloudBase = 2800.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Cloud")
	float CloudTop = 8400.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Cloud")
	float CoverageBias = 0.24f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Cloud")
	float CoverageScale = 0.92f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Cloud")
	float DensityMultiplier = 0.0235f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Cloud")
	float ExtinctionSigma = 1.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Atmosphere")
	float OvercastMix = 0.02f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Atmosphere")
	float StormDarkening = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Atmosphere")
	float SunVisibility = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Atmosphere")
	float CirrusStrength = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Atmosphere")
	float AerialExtinction = 0.0000105f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Precipitation")
	float RainIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Precipitation")
	float RainWetness = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Wind")
	float WindSpeedX = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Wind")
	float WindSpeedZ = -14.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Cloud")
	float HeroClearance = 0.62f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Lighting")
	float SunIntensityScale = 1.08f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Lighting")
	float HemiIntensityScale = 0.96f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tailfin|Cloud")
	float ImcCoreStrength = 0.0f;
};

class TAILFINATMOSPHERE_API FTailfinWeatherPresets
{
public:
	static const FTailfinWeatherStyle& ResolveWeatherStyle(ETailfinWeatherPreset Preset);
	static void GetTimeOfDayAngles(ETailfinTimeOfDayPreset Preset, float& OutSunElevationDeg, float& OutSunAzimuthDeg);
	static void BlendWeatherStyleInPlace(
		FTailfinWeatherStyle& CurrentStyle,
		const FTailfinWeatherStyle& TargetStyle,
		float EffectiveTargetTop,
		float DeltaSeconds);
};
