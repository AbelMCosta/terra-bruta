// On-foot motion: captured tracks (TerraHumanMocapData.inl) played on our skeleton, blended by real speed,
// with the feet planted in world space and placed on the terrain.
#pragma once
// The tracks are Epic Games content and not in the public repository: Tools/Editor/human/mocap_bake.py makes them from an installed engine.
#if __has_include("TerraHumanMocapData.inl")
#define TERRA_HAS_MOCAP 1
#else
#define TERRA_HAS_MOCAP 0
#endif

#include "TerraHumanAnim.h"

// Ground under a world point: height in metres above the feet of the body, and its normal in world space.
using FTerraGroundFn = TFunction<bool(const FVector& World, float& Height, FVector& Normal)>;

class FTerraHumanMocap
{
public:
    // Replaces (by Weight) the procedural pose while walking, standing, jumping and landing. Seated, climbing,
    // swimming, sliding and mantling keep the procedural pose.
    void Apply(const TerraHuman::FModel& Model, const FTerraAnimInput& In, float Dt, const FTransform& Component,
               const FTerraGroundFn& Ground, bool bFirstPerson, FTerraPoseResult& Out);

    float Weight = 0.f;
    float Phase = 0.f;            // gait cycles
    float Moving = 0.f;           // 0 standing .. 1 walking or running
    bool bPlanted[2] = { false, false }; // left, right: the foot is held on the ground

private:
    struct FFoot
    {
        bool bLocked = false, bStepping = false;
        FVector Lock = FVector::ZeroVector;   // world, cm
        float LockYaw = 0.f, Step = 0.f, StepYaw = 0.f;
        FVector StepFrom = FVector::ZeroVector;
        FVector3f Residual = FVector3f::ZeroVector; // what was left when the foot was let go, fades out
        float Along = 0.f;                          // of the clip's foot along the way, last update
    };
    FFoot Feet[2];
    float Time = 0.f, Speed = 0.f, DirAngle = 0.f, AirTime = 0.f, LandTime = 10.f, LandWeight = 0.f;
    float PelvisDrop = 0.f, LastYaw = 0.f, HeadYaw = 0.f, HeadPitch = 0.f, BaseBlend = 1.f;
    int32 Base = 0, PrevBase = 0; // 0 forwards, 1 right, 2 backwards, 3 left
    bool bJumped = false, bWasAir = false;
    float Squat = 0.f, Leap = 0.f, AirLean = 0.f; // hips lowered, 0 jump from standing .. 1 at a run, trunk forward
    float ArmUp[2] = { 0.f, 0.f }, ArmBend = 0.3f, ArmOut = 0.17f, ArmWeight = 0.f; // the swing of the arms in a jump
    int32 Lead = 0;               // the leg that goes first in a leap
    float Touch = 0.f;            // 1 on touching the ground, fades: the stride takes the feet over from the fall
    FVector3f AirFoot[2] = { FVector3f::ZeroVector, FVector3f::ZeroVector };
    FQuat4f AirTurn[2] = { FQuat4f::Identity, FQuat4f::Identity };
    FVector LastLocation = FVector::ZeroVector;
};
