#pragma once

#include "TailfinPrecipitation.h"
#include "TailfinSkyPalette.h"

struct FTailfinRenderSnapshot;

// One instance for the actor's lighting reference and one for each persistent render view.
struct TAILFINATMOSPHERE_API FTailfinCameraWeather
{
	FTailfinSkyPalette Sky;
	FTailfinPrecipitationState Precipitation;
	float LocalInCloud = 0.0f;
	float RainIntensity = 0.0f;
	float SkyCover = 0.0f;
	float SunVisibility = 1.0f;

	void Update(const FTailfinRenderSnapshot& Snapshot, const FVector3f& PositionTF, const FQuat& RotationUE, bool bCameraCut = false);

private:
	float LastElapsed = -1.0f;
	uint32 LastWeatherSequence = 0;
};
