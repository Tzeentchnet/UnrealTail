#include "TailfinAtmosphereSubsystem.h"
#include "Engine/World.h"

bool UTailfinAtmosphereSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (!Super::ShouldCreateSubsystem(Outer))
	{
		return false;
	}

	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		return !World->IsNetMode(NM_DedicatedServer);
	}
	return true;
}

void UTailfinAtmosphereSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	ViewExtension = FSceneViewExtensions::NewExtension<FTailfinAtmosphereViewExtension>(GetWorld());
}

void UTailfinAtmosphereSubsystem::Deinitialize()
{
	if (ViewExtension.IsValid())
	{
		ViewExtension->ClearRenderSnapshot();
		ViewExtension.Reset();
	}
	Super::Deinitialize();
}

void UTailfinAtmosphereSubsystem::SetRenderSnapshot(const FTailfinRenderSnapshot& Snapshot)
{
	if (ViewExtension.IsValid())
	{
		ViewExtension->SetRenderSnapshot(Snapshot);
	}
}

void UTailfinAtmosphereSubsystem::ClearRenderSnapshot()
{
	if (ViewExtension.IsValid())
	{
		ViewExtension->ClearRenderSnapshot();
	}
}
