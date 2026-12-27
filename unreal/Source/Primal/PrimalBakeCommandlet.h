#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "PrimalBakeCommandlet.generated.h"

UCLASS()
class UPrimalBakeCommandlet : public UCommandlet
{
    GENERATED_BODY()
public:
    UPrimalBakeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
