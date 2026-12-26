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
