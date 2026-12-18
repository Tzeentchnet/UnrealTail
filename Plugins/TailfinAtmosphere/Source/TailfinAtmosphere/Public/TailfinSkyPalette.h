#pragma once

#include "CoreMinimal.h"

struct TAILFINATMOSPHERE_API FTailfinSkyPalette
{
	FLinearColor SunColor = FLinearColor::White;
	FLinearColor ZenithColor = FLinearColor::Blue;
	FLinearColor MidSkyColor = FLinearColor::Blue;
	FLinearColor HorizonColor = FLinearColor::Gray;
	FLinearColor HorizonWarmColor = FLinearColor::Yellow;
	FLinearColor CloudTopAmbient = FLinearColor::Gray;
	FLinearColor CloudBaseAmbient = FLinearColor::Gray;
	FLinearColor GroundBounceColor = FLinearColor::Gray;
	float SunLightIntensity = 3.5f;
	float HemiIntensity = 1.0f;
};

class TAILFINATMOSPHERE_API FTailfinSkyPaletteMath
{
public:
	static FVector3f ComputeSunDirection(float ElevationDeg, float AzimuthDeg);

	static void UpdateSkyPalette(
		FTailfinSkyPalette& OutPalette,
		float SunElevationDeg,
		float AltitudeMeters,
		float OvercastMix,
		float StormDarkening,
		float SunIntensityScale,
		float HemiIntensityScale);
};
