#pragma once
#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"
#include "ForestBakeCommandlet.generated.h"

UCLASS()
class UForestBakeCommandlet final : public UCommandlet
{
    GENERATED_BODY()
public:
    UForestBakeCommandlet();
    virtual int32 Main(const FString& Params) override;
};
