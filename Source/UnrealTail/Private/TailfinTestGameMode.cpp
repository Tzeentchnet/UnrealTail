#include "TailfinTestGameMode.h"
#include "TailfinTestSceneActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"

ATailfinTestGameMode::ATailfinTestGameMode()
{
	DefaultPawnClass = nullptr;
}

void ATailfinTestGameMode::StartPlay()
{
	Super::StartPlay();

	if (UWorld* World = GetWorld())
	{
		bool bHasSceneActor = false;
		for (TActorIterator<ATailfinTestSceneActor> It(World); It; ++It)
		{
			bHasSceneActor = true;
			break;
		}
		if (!bHasSceneActor)
		{
			World->SpawnActor<ATailfinTestSceneActor>();
		}
	}
}
