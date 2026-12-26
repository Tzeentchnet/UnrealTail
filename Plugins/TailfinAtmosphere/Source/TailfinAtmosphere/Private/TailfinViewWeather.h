#pragma once

#include "TailfinCameraWeather.h"

// Render thread only. Glass can keep drying even when the cloud pass is disabled.
class FTailfinViewWeatherCache
{
public:
	FTailfinCameraWeather Update(uint32 ViewKey, uint32 FrameNumber, const FTailfinRenderSnapshot& Snapshot,
		const FVector3f& PositionTF, const FQuat& RotationUE, bool bCameraCut)
	{
		FEntry Temporary;
		FEntry& Entry = ViewKey ? Entries.FindOrAdd(ViewKey) : Temporary;
		Entry.LastFrame = FrameNumber;
		Entry.Weather.Update(Snapshot, PositionTF, RotationUE, bCameraCut);
		return Entry.Weather;
	}

	void RetireUnused(uint32 FrameNumber)
	{
		for (auto It = Entries.CreateIterator(); It; ++It)
		{
			if (FrameNumber - It.Value().LastFrame > 60)
			{
				It.RemoveCurrent();
			}
		}
	}

private:
	struct FEntry
	{
		uint32 LastFrame = 0;
		FTailfinCameraWeather Weather;
	};
	TMap<uint32, FEntry> Entries;
};
