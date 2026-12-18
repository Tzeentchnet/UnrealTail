#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TailfinTestGameMode.generated.h"

UCLASS()
class UNREALTAIL_API ATailfinTestGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ATailfinTestGameMode();
	virtual void StartPlay() override;
};
