// -TerraPumpShots=<folder>: buys a pump, sets it into the nearest pond with its hose towards dry ground, checks that it rides
// on the water, moves water and can be turned, takes pictures and exits.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraPumpShots.generated.h"

class ACameraActor;
class ATerraPlaceable;

UCLASS()
class UTerraPumpShots : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraPumpShots, STATGROUP_Tickables); }
    virtual bool IsTickableWhenPaused() const override { return true; }

private:
    void Expect(bool bOk, const FString& What);
    double Water(const FVector& At, float Radius) const; // m3
    void Look(const FVector& Eye, const FVector& To, float Fov);

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    TWeakObjectPtr<ATerraPlaceable> Pump;
    FString Folder;
    FVector Spot = FVector::ZeroVector;
    float Yaw = 0.f, Settle = 0.f, Time = 0.f;
    double Before = 0.0, There = 0.0;
    int32 Step = -1, Bad = 0;
    bool bShot = false;
};