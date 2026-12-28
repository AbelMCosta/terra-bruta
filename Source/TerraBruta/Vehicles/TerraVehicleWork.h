// -TerraVehWork=<folder>: machines at work with loose soil, with grains (-TerraGrains) or without. A dozer pushes,
// a loader and an excavator dig and fill the truck, the truck tips. A picture every half second (-TerraVehEvery=<s>),
// or frame times only with -TerraVehTimes. Logs the soil balance of every part.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraTypes.h"
#include "TerraVehicleWork.generated.h"

class ACameraActor;
class ATerraVehicleActor;

UCLASS()
class UTerraVehicleWork : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses the game

private:
    enum EPart : int32 { Push, Load, Dig, Tip, kParts };
    void FindSite();
    void Begin();
    void Work(float DeltaTime);
    void Look();
    void Report();
    ATerraVehicleActor* Add(ETerraVehicle Type, float X, float Y, float Yaw);
    FVector At(float X, float Y, float Z) const;     // site metres, height above the ground there
    float Loads() const;                             // kg in all machines

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TArray<TObjectPtr<ATerraVehicleActor>> Party; // 0 the machine at work, 1 the truck
    FString Folder;
    TArray<FVector> Used;
    FVector Site = FVector::ZeroVector;
    int32 Part = 0, Only = -1, Stage = 0, Shot = 0, Most = 0;
    float Settle = 0.f, Time = -1.f, StageTime = 0.f, NextShot = 0.f, Every = 0.5f, Yaw = 0.f, Turn = 0.f;
    double Before = 0.0, LastTotal = 0.0;
    float Best = 0.f;
    bool bTimes = false;
    TArray<float> Frame, Game, Render, Gpu, Solve;
};