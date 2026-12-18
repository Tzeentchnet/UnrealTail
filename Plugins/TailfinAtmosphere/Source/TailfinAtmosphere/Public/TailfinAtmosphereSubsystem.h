#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TailfinAtmosphereViewExtension.h"
#include "TailfinAtmosphereSubsystem.generated.h"

UCLASS()
class TAILFINATMOSPHERE_API UTailfinAtmosphereSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	void SetRenderSnapshot(const FTailfinRenderSnapshot& Snapshot);
	void ClearRenderSnapshot();

private:
	TSharedPtr<FTailfinAtmosphereViewExtension, ESPMode::ThreadSafe> ViewExtension;
};
