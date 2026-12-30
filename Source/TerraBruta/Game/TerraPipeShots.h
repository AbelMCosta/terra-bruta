// -TerraPipeShots=<folder>: digs a pond near the player, splits it with an earth fill over a concrete pipe, takes pictures,
// checks that the water passes and that the length is saved, and exits.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraPipeShots.generated.h"

class ACameraActor;
class ATerraPlaceable;

UCLASS()
class TERRABRUTA_API UTerraPipeShots : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses

private:
    void Dig();
    void WasherTour(float Dt);               // then the washer of the yard, with a muddy dozer in it
    void Fill();
    float Level(float Along) const;           // m above the bed
    FVector At(const FVector3f& Local) const; // m from the inlet, X along the pipe

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<ATerraPlaceable> Pipe;
    FString Folder;
    FVector2f Middle = FVector2f::ZeroVector;
    float Bed = 0.f, Settle = 0.f, Time = 0.f, StartA = 0.f, StartB = 0.f;
    int32 View = 0;
    TWeakObjectPtr<class ATerraVehicleActor> Muddy;
    bool bShot = false, bDone = false, bPipeGood = false;
};
