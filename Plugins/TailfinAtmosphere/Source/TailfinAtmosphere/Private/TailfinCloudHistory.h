#pragma once

#include "CoreMinimal.h"
#include "RenderGraphBuilder.h"

struct FTailfinCloudFrame
{
	uint32 FrameNumber = 0;
	int32 ResetSequence = 0;
	FIntPoint RawSize = FIntPoint::ZeroValue;
	FIntPoint ResolveSize = FIntPoint::ZeroValue;
	FVector3f PositionTF = FVector3f::ZeroVector;
	FQuat Orientation = FQuat::Identity;
	FMatrix44f ViewProjTF = FMatrix44f::Identity;
	FVector2f WindOffset = FVector2f::ZeroVector;
	float Fov = 0.0f;
	bool bFlashOrFog = false;

	// Only called with validated history. A slow flight can reuse columns, but a
	// missed frame, turn, zoom or nearby lighting change needs the entire grid.
	bool CanInterleave(const FTailfinCloudFrame& Previous) const
	{
		return RawSize.X * RawSize.Y >= 1024 * 1024 &&
			FrameNumber - Previous.FrameNumber == 1 &&
			!bFlashOrFog && !Previous.bFlashOrFog && Fov == Previous.Fov &&
			Orientation.AngularDistance(Previous.Orientation) < 0.001 &&
			FVector3f::DistSquared(PositionTF, Previous.PositionTF) <= 100.0f;
	}
};

struct FTailfinCloudSampling
{
	FIntPoint TextureSize;
	FVector2f Resolution;
	FVector2f Subpixel;

	FTailfinCloudSampling(FIntPoint RawSize, FVector2f Jitter, bool bInterleave, int32 SampleIndex)
		: TextureSize(RawSize), Resolution(RawSize.X, RawSize.Y), Subpixel(Jitter)
	{
		if (bInterleave)
		{
			// Packed texel i samples logical column 2*i + parity. Both shaders
			// use the same fractional grid width, even when the last column is unpaired.
			const int32 Parity = SampleIndex & 1;
			TextureSize.X = (RawSize.X + 1 - Parity) / 2;
			Resolution.X *= 0.5f;
			Subpixel.X = (Jitter.X + Parity - 0.5f) * 0.5f;
		}
	}
};

// Render thread only. The graph owns the current resolve until it replaces the previous pair.
class FTailfinCloudHistoryCache
{
public:
	struct FHistory
	{
		FTailfinCloudFrame Frame;
		int32 NextSampleIndex = 0;
		TRefCountPtr<IPooledRenderTarget> Color;
		TRefCountPtr<IPooledRenderTarget> Distance;
	};

	const FHistory* FindPrevious(uint32 ViewKey, const FTailfinCloudFrame& Current, bool bCameraCut, float& OutMotionFactor) const
	{
		OutMotionFactor = 0.0f;
		const FHistory* History = Histories.Find(ViewKey);
		if (bCameraCut || !History)
		{
			return nullptr;
		}

		const FTailfinCloudFrame& Previous = History->Frame;
		const float TurnAngle = Previous.Orientation.AngularDistance(Current.Orientation);
		if (Previous.ResetSequence != Current.ResetSequence ||
			Previous.RawSize != Current.RawSize || Previous.ResolveSize != Current.ResolveSize ||
			FVector3f::DistSquared(Previous.PositionTF, Current.PositionTF) > 120.0f * 120.0f ||
			TurnAngle > 0.45f)
		{
			return nullptr;
		}
		OutMotionFactor = FMath::Clamp(TurnAngle / 0.09f, 0.0f, 1.0f);
		return History;
	}

	void Store(uint32 ViewKey, const FTailfinCloudFrame& Frame, int32 SampleIndex,
		FRDGBuilder& GraphBuilder, FRDGTextureRef Color, FRDGTextureRef Distance)
	{
		// FSceneView::GetViewKey returns zero when the view has no persistent state.
		if (ViewKey != 0)
		{
			FHistory& History = Histories.FindOrAdd(ViewKey);
			History.Frame = Frame;
			History.NextSampleIndex = (SampleIndex + 1) % 4096;
			History.Color = GraphBuilder.ConvertToExternalTexture(Color);
			History.Distance = GraphBuilder.ConvertToExternalTexture(Distance);
		}
	}

	void RetireUnused(uint32 FrameNumber)
	{
		constexpr uint32 MaxIdleFrames = 60;
		for (auto It = Histories.CreateIterator(); It; ++It)
		{
			if (FrameNumber - It.Value().Frame.FrameNumber > MaxIdleFrames)
			{
				It.RemoveCurrent();
			}
		}
	}

	void Remove(uint32 ViewKey) { Histories.Remove(ViewKey); }

#if !UE_BUILD_SHIPPING
	uint32 GetRetainedBytes(uint32 ViewKey) const
	{
		const FHistory* Entry = Histories.Find(ViewKey);
		return Entry ? Entry->Color->ComputeMemorySize() + Entry->Distance->ComputeMemorySize() : 0;
	}
#endif

private:
	TMap<uint32, FHistory> Histories;
};
