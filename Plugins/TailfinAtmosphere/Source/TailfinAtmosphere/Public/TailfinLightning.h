#pragma once

#include "CoreMinimal.h"
#include "TailfinWeatherTypes.h"

class UProceduralMeshComponent;
class FTailfinCloudNoiseResources;
struct FTailfinCloudCpuParams;

struct TAILFINATMOSPHERE_API FTailfinStormFlash
{
	int32 Id = 0;
	float Age = 0.0f;
	float Intensity = 0.0f;
	float Channel = 0.0f;
	float Soft = 0.0f;
};

struct TAILFINATMOSPHERE_API FTailfinChannelPoint
{
	FVector3f Position = FVector3f::ZeroVector;
	float Energy = 0.0f;
	float Progress = 0.0f;
	int32 Depth = 0;
};

struct TAILFINATMOSPHERE_API FTailfinDischarge
{
	FVector3f Center = FVector3f::ZeroVector;
	TArray<TArray<FTailfinChannelPoint>> Paths;
	float Range = 2500.0f;
};

class TAILFINATMOSPHERE_API FTailfinLightningState
{
public:
	static FTailfinStormFlash SampleStormFlash(float Elapsed);

	static FTailfinDischarge BuildDischarge(
		int32 Id,
		const FVector3f& AircraftPosTF,
		float FwdX,
		float FwdZ,
		bool bImc,
		float CloudBase,
		float CloudTop);

	void Update(
		float Elapsed,
		const FVector3f& AircraftPosTF,
		const FVector3f& AircraftVelTF,
		const FVector3f& AircraftFwdTF,
		float CloudBase,
		float CloudTop,
		bool bActive,
		bool bInsideImc,
		bool bReduceFlashes);

	void UpdateProceduralMesh(
		UProceduralMeshComponent* MeshComp,
		const FVector3f& CameraPosTF,
		const FTailfinCloudCpuParams& CloudParams,
		const FTailfinCloudNoiseResources& NoiseRes) const;

	void ShiftOrigin(float ShiftX, float ShiftZ);
	void Reset();

	void ForceStrike(
		int32 StrikeId,
		float Elapsed,
		const FVector3f& AircraftPosTF,
		const FVector3f& AircraftFwdTF,
		float CloudBase,
		float CloudTop,
		bool bInsideImc,
		bool bReduceFlashes);

	const FVector3f& GetLightningPosTF() const { return LightningPosTF; }
	const FVector3f& GetLightningAxisTF() const { return LightningAxisTF; }
	float GetLightningIntensity() const { return LightningIntensity; }
	float GetChannelEnergy() const { return ChannelEnergy; }
	int32 GetStrikeCount() const { return StrikeCount; }
	bool HasActiveDischarge() const { return bHasCell; }

private:
	bool bEnabled = false;
	bool bImc = false;
	bool bHasCell = false;
	int32 PreviousId = -1;
	int32 PlayedId = -1;
	float StormStart = 0.0f;
	int32 StrikeCount = 0;

	FTailfinStormFlash CurrentFlash;
	FTailfinDischarge ActiveCell;

	FVector3f LightningPosTF = FVector3f(0.0f, 10800.0f, -6200.0f);
	FVector3f LightningAxisTF = FVector3f(0.0f, 1.0f, 0.0f);
	float LightningIntensity = 0.0f;
	float ChannelEnergy = 0.0f;
	float LastElapsed = 0.0f;
};
