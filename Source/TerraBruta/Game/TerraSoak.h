// -TerraSoak=<minutes>: a dozer cuts and backs up in the rain, unattended, for that long. Logs frame times, memory and
// Windows handles every 30 s, so that leaks and rare crashes show up. The autosave runs as in a normal game.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraSoak.generated.h"

class ACameraActor;
class ATerraVehicleActor;

UCLASS()
class UTerraSoak : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses the game

private:
    void Report();

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<ATerraVehicleActor> Dozer;
    FVector Home = FVector::ZeroVector;
    float Minutes = 0.f, Settle = 0.f, Time = 0.f, NextReport = 30.f;
    bool bProfiled = false;
    TArray<float> Frame, Gpu;
};