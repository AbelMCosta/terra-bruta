// Procedural animation of the human skeleton. Build space: metres, +X forward, +Y right, feet on z = 0.
#pragma once

#include "TerraHumanShape.h"

enum class ETerraPose : uint8 { Ground, Air, Slide, Swim, Climb, Mantle, Seated };

// What a hand holds or a foot stands on, from the hips, m.
struct FTerraSeatTouch
{
    bool bUsed = false;
    FVector3f Pos = FVector3f::ZeroVector;      // middle of the grip, or the point under the ankle on the pedal
    FVector3f Along = FVector3f(1.f, 0.f, 0.f); // where the knuckles or toes point
    FVector3f Palm = FVector3f(0.f, 0.f, -1.f); // where the palm or the sole faces
};

struct FTerraAnimInput
{
    ETerraPose Pose = ETerraPose::Ground;
    FVector2f LocalVel = FVector2f::ZeroVector; // m/s in the character frame
    float SlopePitch = 0.f;       // rad, positive = walking uphill
    float ClimbLean = 0.f;        // rad, leaning to the machine one climbs
    bool bCrouch = false;
    float VerticalSpeed = 0.f;    // m/s
    float LandSeverity = -1.f;    // 0..1 on the frame of a landing, negative otherwise
    float Mantle = 0.f, MantleHeight = 1.f;
    float FootGround[2] = { 0.f, 0.f };  // ground height under each foot relative to the feet origin
    FVector3f FootNormal[2] = { FVector3f(0, 0, 1), FVector3f(0, 0, 1) };
    FVector3f LookDir = FVector3f(1, 0, 0);
    // Seated: targets relative to the hips.
    FTerraSeatTouch SeatHands[2], SeatFeet[2];          // left, right; the two below stand in where nothing is held
    FVector3f SeatHand = FVector3f(0.42f, 0.2f, 0.22f); // right hand; left mirrors Y
    FVector3f SeatFoot = FVector3f(0.45f, 0.17f, -0.42f);
    float SeatLean = -0.08f;      // rad, positive = forward
    float SeatElbows = 0.f;       // 0 low beside the body, 1 raised and out as on a motocross bike
    float Sink = 0.f;             // m the boots sink into the ground (mud)
    float Gather = 0.f;           // 0..1 through the wind-up of a jump: down, then up on the toes
};

struct FTerraPoseResult
{
    FQuat4f Rot[TerraHuman::BoneCount]; // component space, relative to bind
    FVector3f Pos[TerraHuman::BoneCount];
};

class FTerraHumanAnimator
{
public:
    float ForcedLid = -1.f; // 0..1 holds the eyelids there (pictures and checks); negative: blink on its own
    void Evaluate(const TerraHuman::FModel& Model, const FTerraAnimInput& In, float Dt, FTerraPoseResult& Out);

private:
    float Phase = 0.f, Time = 0.f;
    float Move = 0.f, Run = 0.f, Crouch = 0.f, Air = 0.f, Slide = 0.f, Swim = 0.f, Climb = 0.f, Dip = 0.f;
    float Blink = 0.f, NextBlink = 2.f, Saccade = 0.f, NextSaccade = 1.f;
    FVector2f Dir = FVector2f(1, 0);
    float HeadYaw = 0.f, HeadPitch = 0.f;
};
