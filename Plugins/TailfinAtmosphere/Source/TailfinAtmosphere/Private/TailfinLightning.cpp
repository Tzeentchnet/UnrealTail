#include "TailfinLightning.h"
#include "TailfinCloudNoise.h"
#include "ProceduralMeshComponent.h"

namespace
{
	struct FXorShift32
	{
		uint32 Value;
		explicit FXorShift32(uint32 Seed) : Value(Seed == 0u ? 1u : Seed) {}

		float Next()
		{
			Value ^= (Value << 13);
			Value ^= (Value >> 17);
			Value ^= (Value << 5);
			return static_cast<float>(static_cast<double>(Value) / 4294967296.0);
		}
	};
}

FTailfinStormFlash FTailfinLightningState::SampleStormFlash(float Elapsed)
{
	const int32 Id = FMath::FloorToInt(Elapsed / 11.0f);
	const float Onset = 3.2f + 2.1f * FMath::Sin(static_cast<float>(Id) * 7.321f);
	const float Age = Elapsed - static_cast<float>(Id) * 11.0f - Onset;
	if (Age < -0.064f || Age > 1.6f)
	{
		return { Id, Age, 0.0f, 0.0f, 0.0f };
	}

	const float T = FMath::Max(0.0f, Age);
	const float Leader = FMath::Max(0.0f, 1.0f + Age / 0.064f);
	const float Rise = Age < 0.0f ? 0.0f : FMath::Min(1.0f, 0.59f + T * 43.0f);
	const float First = Rise * FMath::Exp(-FMath::Max(0.0f, T - 0.033f) * 7.9f);
	const float ReturnAge = FMath::Abs(T - 0.148f);
	const float Second = FMath::Exp(-ReturnAge * 19.0f) * 0.425f;
	const float Intensity = Age < 0.0f
		? 0.12f * FMath::Pow(Leader, 1.84f)
		: FMath::Min(1.0f, First + Second);
	const float Channel = Age < 0.0f
		? 0.102f * Leader
		: FMath::Min(1.0f, Rise * FMath::Exp(-FMath::Max(0.0f, T - 0.031f) * 16.0f) + FMath::Exp(-ReturnAge * 31.0f) * 0.79f);
	const float Soft = 0.067f * FMath::Min(1.0f, Leader * 0.28f) * FMath::Exp(-FMath::Max(0.0f, T - 0.21f) * 4.9f);

	return { Id, Age, Intensity, Channel, Soft };
}

FTailfinDischarge FTailfinLightningState::BuildDischarge(
	int32 Id,
	const FVector3f& AircraftPosTF,
	float FwdX,
	float FwdZ,
	bool bImc,
	float CloudBase,
	float CloudTop)
{
	FXorShift32 Rng(static_cast<uint32>(Id * 432139 + 61 + 127193));
	auto Noise = [&Rng]() { return Rng.Next() * 2.0f - 1.0f; };

	const float Range = bImc ? (385.0f + Rng.Next() * 414.0f) : (2360.0f + Rng.Next() * 1810.0f);
	static constexpr float LateralTable[6] = { -0.056f, 0.595f, 0.35f, -0.42f, 0.74f, 0.195f };
	const int32 LatIdx = ((Id % 6) + 6) % 6;
	const float Lateral = LateralTable[LatIdx];

	FVector3f Center = AircraftPosTF;
	Center.X += Range * (FwdX - FwdZ * Lateral);
	Center.Z += Range * (FwdZ + FwdX * Lateral);
	Center.Y = FMath::Min(
		CloudTop - 160.0f,
		FMath::Max(CloudBase + 200.0f, AircraftPosTF.Y + Range * (0.066f + 0.08f * Noise())));

	const FVector3f Right(-FwdZ, 0.0f, FwdX);
	const FVector3f Forward(FwdX, 0.0f, FwdZ);
	auto Locate = [&](float x, float y, float z) -> FVector3f
	{
		return FVector3f(0.0f, y * Range, 0.0f) + Right * (x * Range) + Forward * (z * Range);
	};

	const float Side = (Id % 2 == 0) ? 1.0f : -1.0f;
	const bool bAcross = ((Id % 3 + 3) % 3) == 2;
	const bool bGround = !bImc && AircraftPosTF.Y < 6600.0f && !bAcross;

	FVector3f Start = Locate(
		Side * (bAcross ? 0.83f : 0.12f + 0.29f * Rng.Next()),
		bAcross ? 0.22f : 0.72f + 0.34f * Rng.Next(),
		0.23f * Noise());
	FVector3f Tip = Locate(
		-Side * (bAcross ? 0.84f : 0.12f + 0.46f * Rng.Next()),
		bAcross ? -0.16f : -0.76f - 0.36f * Rng.Next(),
		0.36f * Noise());

	Start.Y = FMath::Min(Start.Y, CloudTop + 240.0f - Center.Y);
	if (bGround) Tip.Y = -Center.Y;
	else Tip.Y = FMath::Max(Tip.Y, CloudBase - 290.0f - Center.Y);

	FTailfinDischarge Out;
	Out.Center = Center;
	Out.Range = Range;

	TFunction<void(const TArray<FVector3f>&, float, int32, float, float)> Branch;
	Branch = [&](const TArray<FVector3f>& Anchors, float Energy, int32 Depth, float Phase, float Span)
	{
		TArray<FVector3f> Points;
		Points.Add(Anchors[0]);

		TFunction<void(const FVector3f&, const FVector3f&, int32)> Divide;
		Divide = [&](const FVector3f& A, const FVector3f& B, int32 N)
		{
			if (N == 0)
			{
				Points.Add(B);
				return;
			}
			const float T = 0.5f + 0.124f * Noise();
			FVector3f Mid = FMath::Lerp(A, B, T);
			const float Amplitude = FVector3f::Dist(A, B) * (0.139f + 0.118f * Rng.Next());
			Mid.X += Noise() * Amplitude;
			Mid.Y += Noise() * Amplitude * 0.82f;
			Mid.Z += Noise() * Amplitude;
			Divide(A, Mid, N - 1);
			Divide(Mid, B, N - 1);
		};

		static constexpr int32 SubDiv[3] = { 8, 6, 4 };
		for (int32 i = 1; i < Anchors.Num(); ++i)
		{
			Divide(Anchors[i - 1], Anchors[i], SubDiv[FMath::Clamp(Depth, 0, 2)]);
		}

		TArray<FTailfinChannelPoint> Path;
		Path.Reserve(Points.Num());
		const int32 Denom = FMath::Max(1, Points.Num() - 1);
		for (int32 i = 0; i < Points.Num(); ++i)
		{
			const float T = static_cast<float>(i) / static_cast<float>(Denom);
			const float Envelope = (Depth == 0)
				? FMath::Min3(1.0f, 0.16f + T * 9.0f, bGround ? 1.0f : (0.08f + (1.0f - T) * 7.0f))
				: FMath::Pow(1.0f - T, 0.84f);
			FTailfinChannelPoint Pt;
			Pt.Position = Points[i];
			Pt.Energy = Energy * Envelope * (0.87f + 0.21f * Rng.Next());
			Pt.Progress = Phase + T * Span;
			Pt.Depth = Depth;
			Path.Add(Pt);
		}
		Out.Paths.Add(Path);

		if (Depth >= 2) return;

		const int32 Count = (Depth > 0) ? (2 + FMath::FloorToInt(Rng.Next() * 3.0f)) : (17 + FMath::FloorToInt(Rng.Next() * 7.0f));
		for (int32 i = 0; i < Count; ++i)
		{
			const float U = 0.08f + (0.81f * (static_cast<float>(i) + Rng.Next())) / static_cast<float>(Count);
			const int32 Ix = FMath::Clamp(FMath::FloorToInt(U * static_cast<float>(Path.Num() - 1)), 0, Path.Num() - 2);
			const FTailfinChannelPoint& Node = Path[Ix];
			const FVector3f V = Node.Position;
			const FVector3f Direction = (Path[Ix + 1].Position - V).GetSafeNormal();
			const float RandSq = Rng.Next();
			const float Len = (Depth == 0) ? (0.049f + 0.49f * RandSq * RandSq) : (0.016f + 0.058f * Rng.Next());
			const FVector3f Variation = Locate(
				(Rng.Next() > 0.5f ? 1.0f : -1.0f) * (0.63f + 0.29f * Rng.Next()),
				Noise() * 0.55f - 0.27f,
				Noise() * 0.45f);
			const FVector3f End = V + Variation * Len + Direction * (Range * Len * 0.51f);
			const float Power = (Depth == 0) ? (0.243f + 0.54f * Rng.Next()) : (0.34f + 0.42f * Rng.Next());
			Branch({ V, End }, Node.Energy * Power, Depth + 1, Node.Progress, Len * 0.72f);
		}
	};

	const FVector3f A = Locate(Side * (bAcross ? 0.37f : 0.1f), bAcross ? 0.069f : 0.215f, Noise() * 0.079f);
	const FVector3f B = Locate(-Side * (bAcross ? 0.22f : 0.048f), -0.096f + Noise() * 0.085f, Noise() * 0.072f);
	Branch({ Start, A, B, Tip }, 1.0f, 0, 0.0f, 1.0f);

	return Out;
}

void FTailfinLightningState::Update(
	float Elapsed,
	const FVector3f& AircraftPosTF,
	const FVector3f& AircraftVelTF,
	const FVector3f& AircraftFwdTF,
	float CloudBase,
	float CloudTop,
	bool bActive,
	bool bInsideImc,
	bool bReduceFlashes)
{
	LastElapsed = Elapsed;
	if (bEnabled != bActive || bInsideImc != bImc || Elapsed < StormStart)
	{
		bEnabled = bActive;
		bImc = bInsideImc;
		PreviousId = -1;
		PlayedId = -1;
		bHasCell = false;
		StormStart = Elapsed;
	}

	CurrentFlash = SampleStormFlash(Elapsed - StormStart);
	ChannelEnergy = (bActive && !bReduceFlashes) ? CurrentFlash.Channel : 0.0f;
	LightningIntensity = bActive ? (bReduceFlashes ? CurrentFlash.Soft : CurrentFlash.Intensity) : 0.0f;
	if (!bEnabled) return;

	if (CurrentFlash.Age >= -0.42f && CurrentFlash.Id != PreviousId)
	{
		ActiveCell = BuildDischarge(
			CurrentFlash.Id,
			AircraftPosTF,
			AircraftFwdTF.X,
			AircraftFwdTF.Z,
			bImc,
			CloudBase,
			CloudTop);
		ActiveCell.Center += AircraftVelTF * FMath::Max(0.0f, -CurrentFlash.Age);
		LightningPosTF = ActiveCell.Center;

		if (ActiveCell.Paths.Num() > 0 && ActiveCell.Paths[0].Num() >= 4)
		{
			const TArray<FTailfinChannelPoint>& Spine = ActiveCell.Paths[0];
			const int32 Span = (Spine.Num() - 1) / 3;
			LightningAxisTF = (Spine[2 * Span].Position - Spine[Span].Position).GetSafeNormal();
		}
		bHasCell = true;
		PreviousId = CurrentFlash.Id;
	}

	if (CurrentFlash.Age >= 0.0f && CurrentFlash.Id != PlayedId)
	{
		PlayedId = CurrentFlash.Id;
		++StrikeCount;
	}
}

void FTailfinLightningState::UpdateProceduralMesh(
	UProceduralMeshComponent* MeshComp,
	const FVector3f& CameraPosTF,
	const FTailfinCloudCpuParams& CloudParams,
	const FTailfinCloudNoiseResources& NoiseRes) const
{
	if (!MeshComp) return;

	if (!bEnabled || !bHasCell || ChannelEnergy < 0.002f)
	{
		MeshComp->SetVisibility(false);
		return;
	}

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FColor> Colors;

	const FVector3f Offset = ActiveCell.Center - CameraPosTF;
	const FTransform& MeshToWorld = MeshComp->GetComponentTransform();
	const FVector CamUE = TailfinMath::TailfinMetersToUE(CameraPosTF);
	constexpr int32 MaxSegments = 2400;
	int32 SegmentCount = 0;

	for (const TArray<FTailfinChannelPoint>& Path : ActiveCell.Paths)
	{
		float Attenuation = 1.0f;
		for (int32 i = 1; i < Path.Num(); ++i)
		{
			if (SegmentCount >= MaxSegments) break;
			const FTailfinChannelPoint& P0 = Path[i - 1];
			const FTailfinChannelPoint& P1 = Path[i];
			if (CurrentFlash.Age < 0.0f && P1.Progress > 1.0f + CurrentFlash.Age / 0.064f) break;

			const FVector3f W0 = ActiveCell.Center + P0.Position;
			const FVector3f W1 = ActiveCell.Center + P1.Position;
			const float Dist = (Offset + P1.Position).Size();
			if (Dist < 65.0f) continue;

			if (bImc)
			{
				Attenuation = 0.89f * FMath::Exp(-FMath::Max(0.0f, Dist - 140.0f) / 320.0f);
			}
			else if (i % 9 == 1)
			{
				float Optical = 0.0f;
				const FVector3f Delta = W1 - CameraPosTF;
				for (int32 k = 0; k < 5; ++k)
				{
					const float T = (static_cast<float>(k) + 0.5f) / 5.0f;
					const FVector3f SamplePos = CameraPosTF + Delta * T;
					Optical += NoiseRes.SampleCloudDensityOnCpu(CloudParams, SamplePos.X, SamplePos.Y, SamplePos.Z);
				}
				Attenuation = FMath::Exp(-Optical * Dist * 0.00069f - Dist * 0.000094f);
			}

			const float DepthScale = (P1.Depth == 0) ? 1.0f : (P1.Depth == 1 ? 0.405f : 0.22f);
			const float Power = FMath::Clamp(P1.Energy * Attenuation * DepthScale * ChannelEnergy, 0.0f, 1.0f);
			if (Power < 0.01f) continue;

			const float HalfWidthM = FMath::Max(0.65f, (0.44f + 0.88f * P1.Energy) * FMath::Pow(ActiveCell.Range / Dist, 0.48f)) * 2.2f;
			const FVector U0 = TailfinMath::TailfinMetersToUE(W0);
			const FVector U1 = TailfinMath::TailfinMetersToUE(W1);
			const FVector SegDir = (U1 - U0).GetSafeNormal();
			const FVector ToCam = (CamUE - U0).GetSafeNormal();
			const FVector Side = FVector::CrossProduct(SegDir, ToCam).GetSafeNormal() * (HalfWidthM * 100.0f);

			const int32 BaseIdx = Vertices.Num();
			Vertices.Add(MeshToWorld.InverseTransformPosition(U0 - Side));
			Vertices.Add(MeshToWorld.InverseTransformPosition(U0 + Side));
			Vertices.Add(MeshToWorld.InverseTransformPosition(U1 - Side));
			Vertices.Add(MeshToWorld.InverseTransformPosition(U1 + Side));

			Triangles.Add(BaseIdx + 0);
			Triangles.Add(BaseIdx + 1);
			Triangles.Add(BaseIdx + 2);
			Triangles.Add(BaseIdx + 2);
			Triangles.Add(BaseIdx + 1);
			Triangles.Add(BaseIdx + 3);

			// World to local normals use the transpose of the local-to-world linear transform.
			const FVector LocalNormal = (MeshToWorld.InverseTransformVectorNoScale(ToCam) * MeshToWorld.GetScale3D()).GetSafeNormal();
			Normals.Add(LocalNormal);
			Normals.Add(LocalNormal);
			Normals.Add(LocalNormal);
			Normals.Add(LocalNormal);

			UVs.Add(FVector2D(0.0, 0.0));
			UVs.Add(FVector2D(1.0, 0.0));
			UVs.Add(FVector2D(0.0, 1.0));
			UVs.Add(FVector2D(1.0, 1.0));

			const FColor VertColor = FLinearColor(0.79f * Power, 0.88f * Power, 1.0f * Power, Power).ToFColor(true);
			Colors.Add(VertColor);
			Colors.Add(VertColor);
			Colors.Add(VertColor);
			Colors.Add(VertColor);

			++SegmentCount;
		}
	}

	if (SegmentCount == 0)
	{
		MeshComp->SetVisibility(false);
		return;
	}

	MeshComp->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	MeshComp->SetVisibility(true);
}

void FTailfinLightningState::ShiftOrigin(float ShiftX, float ShiftZ)
{
	if (bHasCell)
	{
		ActiveCell.Center.X -= ShiftX;
		ActiveCell.Center.Z -= ShiftZ;
	}
	LightningPosTF.X -= ShiftX;
	LightningPosTF.Z -= ShiftZ;
}

void FTailfinLightningState::Reset()
{
	bEnabled = false;
	bHasCell = false;
	ChannelEnergy = 0.0f;
	LightningIntensity = 0.0f;
}

void FTailfinLightningState::ForceStrike(
	int32 StrikeId,
	float Elapsed,
	const FVector3f& AircraftPosTF,
	const FVector3f& AircraftFwdTF,
	float CloudBase,
	float CloudTop,
	bool bInsideImc,
	bool bReduceFlashes)
{
	const int32 SafeId = FMath::Max(0, StrikeId);
	const float Onset = 3.2f + 2.1f * FMath::Sin(static_cast<float>(SafeId) * 7.321f);
	const float TargetLocalTime = static_cast<float>(SafeId) * 11.0f + Onset + 0.025f;

	bEnabled = true;
	bImc = bInsideImc;
	StormStart = Elapsed - TargetLocalTime;
	LastElapsed = Elapsed;

	CurrentFlash = SampleStormFlash(Elapsed - StormStart);
	ChannelEnergy = !bReduceFlashes ? CurrentFlash.Channel : 0.0f;
	LightningIntensity = bReduceFlashes ? CurrentFlash.Soft : CurrentFlash.Intensity;

	ActiveCell = BuildDischarge(
		SafeId,
		AircraftPosTF,
		AircraftFwdTF.X,
		AircraftFwdTF.Z,
		bImc,
		CloudBase,
		CloudTop);
	LightningPosTF = ActiveCell.Center;

	if (ActiveCell.Paths.Num() > 0 && ActiveCell.Paths[0].Num() >= 4)
	{
		const TArray<FTailfinChannelPoint>& Spine = ActiveCell.Paths[0];
		const int32 Span = (Spine.Num() - 1) / 3;
		LightningAxisTF = (Spine[2 * Span].Position - Spine[Span].Position).GetSafeNormal();
	}

	bHasCell = true;
	PreviousId = SafeId;
	PlayedId = SafeId;
	++StrikeCount;
}
