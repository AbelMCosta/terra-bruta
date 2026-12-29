// Checks of the motocross bike. -TerraBikeFit measures its drawn parts against each other over the whole steering and travel;
// -TerraBikeTour=<folder> takes the pictures: parked, at full lock, ridden, in mud, and what it costs to draw.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraBikeCheck.generated.h"

class ACameraActor;
class ATerraVehicleActor;

UCLASS()
class UTerraBikeCheck : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static bool Fit(); // logs TERRA_BIKEFIT, true when nothing touches
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses the game

private:
    void Look(const FVector& Eye, const FVector& Target, float Angle);
    void Hold(TArray<FKey> Keys); // presses these and lets go of all others
    void Measure();

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<ATerraVehicleActor> Bike;
    FString Folder;
    TArray<FKey> Down;
    int32 Shot = -1, Frames = 0, CostStep = 0;
    float Time = 0.f, OffAxle = 0.f, Steered = 0.f;
    float Gap[4] = {};
    double Cost[2] = {};
    int32 CostFrames[2] = {};
    bool bSaved = false, bFitted = false;
};