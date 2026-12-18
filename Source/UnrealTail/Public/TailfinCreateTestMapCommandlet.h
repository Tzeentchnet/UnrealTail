#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "TailfinCreateTestMapCommandlet.generated.h"

UCLASS()
class UNREALTAIL_API UTailfinCreateTestMapCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UTailfinCreateTestMapCommandlet();
	virtual int32 Main(const FString& Params) override;
};
