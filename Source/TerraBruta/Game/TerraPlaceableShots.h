// -TerraPlaceableShots=<folder>: goes to the crusher of the map, feeds it, takes its pictures from fixed places,
// times the view with and without it, checks its solid body and exits.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraPlaceableShots.generated.h"

class ACameraActor;
class ATerraPlaceable;

UCLASS()
class TERRABRUTA_API UTerraPlaceableShots : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses

private:
    void Prepare();
    void Feed(float Dt);
    void Solid();
    FVector At(const FVector3f& Local) const; // m from the crusher, X the way of the material

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<ATerraPlaceable> Crusher;
    FString Folder, Only;
    TArray<double> Gpu[2], Game[2]; // 0 = shown, 1 = hidden
    float Settle = 0.f, Time = 0.f;
    int32 View = 0;
    UPROPERTY() TObjectPtr<ATerraPlaceable> GhostActor;
    bool bShot = false, bDone = false, bGhostDone = false;
};