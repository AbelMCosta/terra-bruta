// -TerraPush=<folder>: a dozer drives its blade fast into soil, seen from the side. A bed of dry sand, topsoil or clay with a
// heap on it is laid on level ground; the machine runs up with the blade raised and drops it. A picture every
// -TerraPushEvery=<s> (0.5), or with -TerraPushTimes no pictures, only frame times. -TerraPushOnly=0,2 for some of the soils.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraTypes.h"
#include "TerraPushScene.generated.h"

class ACameraActor;
class ATerraVehicleActor;

UCLASS()
class UTerraPushScene : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses the game

private:
    void FindSite();
    void Begin();
    void Work(float DeltaTime);
    void Report();
    FVector At(float X, float Y, float Z) const; // site metres, height above the ground there

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<ATerraVehicleActor> Machine;
    FString Folder;
    TArray<int32> Parts;
    TArray<FVector> Used;
    FVector Site = FVector::ZeroVector;
    int32 Index = 0, Part = 0, Laid = 0, Most = 0;
    float Settle = 0.f, Time = 0.f, NextShot = 0.f, Every = 0.5f, Floor = 0.f, Fastest = 0.f, Highest = 0.f, Force = 0.f;
    double Before = 0.0;
    bool bTimes = false, bDriving = false;
    TArray<float> Frame, Gpu, Game, Render, Solve;
};