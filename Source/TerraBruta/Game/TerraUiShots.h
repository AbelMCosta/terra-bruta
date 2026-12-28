// -TerraUiShots=<folder>: opens each menu screen in each language, saves a picture of it, then exits.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraUiShots.generated.h"

UCLASS()
class TERRABRUTA_API UTerraUiShots : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickableWhenPaused() const override { return true; }   // menus pause the game
    virtual TStatId GetStatId() const override;

private:
    FString Folder;
    int32 Index = -1;
    double Since = 0.0;
    bool bShot = false;
};
