// -TerraShots=<folder>: visual check. Digs for real, visits fixed viewpoints, saves a PNG and the frame time of each, then exits.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraShots.generated.h"

class ACameraActor;
class APlayerController;
class ATerraVehicleActor;

UCLASS()
class TERRABRUTA_API UTerraShots : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

private:
    struct FView { const TCHAR* Name; FVector Eye; FVector Target; float Hold; };
    void Prepare();
    void Dig(float Dt);
    void TickCompare(APlayerController* PC, float Dt);
    TArray<FString> Commands;   // -TerraCompare="on~off|on~off": GPU cost of each console command, in one run
    int32 Step = -1;
    double GpuSum = 0.0;
    float Base = 0.f;

    void Drive(float Dt);                 // a truck crosses the meadow: ruts and flattened grass
    float DriveTime = 0.f;
    UPROPERTY() TObjectPtr<ATerraVehicleActor> Truck;
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    TArray<FView> Views;
    FString Folder;
    FVector Site = FVector::ZeroVector;   // where the trench is dug
    int32 Index = -1;
    float Time = 0.f, Worst = 0.f, DigTime = 0.f;
    int32 Frames = 0;
    bool bShot = false, bPrepared = false;
};