// -TerraRoadReport=<slot>: loads a saved game, writes what keeps the staked road from being accepted, stretch by stretch,
// then drives the roller over it in lanes and writes how the mission moves. Changes nothing on disk. Exits.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraRoadReport.generated.h"

class ATerraVehicleActor;

UCLASS()
class TERRABRUTA_API UTerraRoadReport : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; }

private:
    void Table(const TCHAR* When);
    void Place();
    void Spikes(const TCHAR* When);  // soil that rose since the first look
    void Mire(float Dt);             // -TerraMire=<machine> -TerraMireWay=<0..3>: a machine stuck in the bog of the map spins forwards and backwards

    TWeakObjectPtr<ATerraVehicleActor> Roller;
    float Settle = 0.f, Lane = 0.f, Stuck = 0.f;
    int32 Pass = 0, First = 0, Last = 0, Next = 0;
    TArray<float> Before;
    float MireTime = 0.f, HeldAt = 0.f;
    int32 MireStep = 0, MireWay = 0;
    bool bLoaded = false, bDone = false;
};
