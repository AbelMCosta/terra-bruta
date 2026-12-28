// -TerraVehShots=<folder>: visual check of the machines. Spawns each one, poses it, saves PNGs from fixed views, then exits.
// -TerraVehOnly=<n> limits it to one type.
// With -TerraVehCab: the player sits in each machine and works every control to both ends; pictures from the seat, gap between hands and controls.
// With -TerraVehGrade: automatic levelling of the dozer, away from stakes and on them.
// With -TerraVehDrive as well: the player gets in and drives each machine with simulated key presses instead.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraVehicleShots.generated.h"

class ACameraActor;
class ATerraVehicleActor;
struct FKey;

UCLASS()
class UTerraVehicleShots : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses the game

private:
    void Pose();
    void Aim();
    void Drive(float DeltaTime);
    void Hills();
    void Cabs(); // TerraVehicleCabCheck.cpp
    void Grades();
    void Holds();
    void Press(const FKey& Key, bool bDown) const;
    void Save(const FString& Name, bool bClean = false) const; // clean: without the HUD

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<ATerraVehicleActor> Vehicle;
    FString Folder;
    int32 Type = -1, View = 0, Last = 6, Frames = 0;
    float Time = 0.f;
    struct FClimb { double Yaw; FVector From; float Best, Tilt, Slope; bool bUp; };
    UPROPERTY() TArray<TObjectPtr<ATerraVehicleActor>> Party; // machines on the slopes of the map
    TArray<FClimb> Climbs;
    bool bHills = false, bCabs = false, bGrades = false, bHolds = false;
    TArray<FVector> HoldLast, HoldStep; // bones of both hands in the space of their levers
    TArray<float> HoldWorst;
    int32 HoldFrames = 0;
    TArray<float> Travel;     // degrees each control of the cab was drawn away from rest
    float Worked[11] = {};    // share of its full stroke each command reached
    float Miss[4] = {}, MissAll[4] = {}; // cm: largest gap between left hand, right hand, left foot, right foot and their controls
    int32 KeyStep = 0;
    bool bShot = false, bDrive = false, bFailed = false;
    int32 StageShown = 0;  // truck at work: 1 tipping, 2 turning
    float StageTime = 0.f;
    float BrakeFrom = 0.f; // m/s when Space went down
    int32 Step = 0;
    FVector From = FVector::ZeroVector;
    FTransform OldTool;
};
