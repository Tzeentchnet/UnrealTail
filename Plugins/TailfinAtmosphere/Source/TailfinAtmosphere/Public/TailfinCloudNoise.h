#pragma once

#include "CoreMinimal.h"
#include "TailfinWeatherTypes.h"

struct TAILFINATMOSPHERE_API FTailfinCloudCpuParams
{
	bool bCloudsEnabled = true;
	float CloudBase = 2800.0f;
	float CloudTop = 8400.0f;
	float CloudCoverage = 0.5f;
	float CloudDensityMult = 0.0235f;
	float CloudSigma = 1.22f;
	float OvercastMix = 0.02f;
	float StormDarkening = 0.0f;
	float HeroClearance = 0.62f;
	float ImcCoreStrength = 0.0f;
	FVector2f WindOffset = FVector2f::ZeroVector;
	FVector2f HeroClearPos = FVector2f::ZeroVector;

	bool IsDenseImc() const { return bCloudsEnabled && ImcCoreStrength > 0.85f; }
};

class TAILFINATMOSPHERE_API FTailfinCloudNoiseResources
{
public:
	static FTailfinCloudNoiseResources& Get();

	const TArray<uint8>& GetNoise3DBytes() const { return Noise3DBytes; }
	const TArray<uint8>& GetDetail3DBytes() const { return Detail3DBytes; }
	const TArray<uint8>& GetWeatherMapBytes() const { return WeatherMapBytes; }
	const TArray<uint8>& GetBlueNoiseBytes() const { return BlueNoiseBytes; }

	static FVector2f GetSubpixelOffset(int32 FrameIndex);

	float SampleCloudDensityOnCpu(
		const FTailfinCloudCpuParams& Params,
		float WorldX,
		float Y,
		float WorldZ) const;

	float AircraftLightTransmission(
		const FTailfinCloudCpuParams& Params,
		const FVector3f& OriginTF,
		const FVector3f& DirectionTF) const;

private:
	FTailfinCloudNoiseResources();
	void BuildNoise3D();
	void BuildDetail3D();
	void BuildWeatherMap();
	void BuildBlueNoise();

	TArray<uint8> Noise3DBytes;    // 96 * 96 * 96 * 4
	TArray<uint8> Detail3DBytes;   // 64 * 64 * 64 * 4
	TArray<uint8> WeatherMapBytes; // 256 * 256 * 4
	TArray<uint8> BlueNoiseBytes;  // 64 * 64 * 4
};
