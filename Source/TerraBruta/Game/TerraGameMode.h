#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TerraGameMode.generated.h"

UCLASS()
class TERRABRUTA_API ATerraGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ATerraGameMode();
    virtual void StartPlay() override;
};
