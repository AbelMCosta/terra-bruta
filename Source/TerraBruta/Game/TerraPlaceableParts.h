// Shapes of the machines that stay where they are put, in metres: X is the way of the material, origin on the ground.
// Made with the mesh kit and the materials of the vehicles. TerraPlaceableMeshes turns them into static meshes.
#pragma once

#include "CoreMinimal.h"
#include "Vehicles/TerraMeshKit.h"

namespace TerraYard
{
using V2 = FVector2f;
using V3 = FVector3f;

// A belt or apron: from the tail to the head, both points on the carrying surface over the drum axles.
struct FBelt
{
    V3 Tail, Head;
    float Drum;     // m, radius of the drums
    float Half;     // m, half width
    float Trough;   // m, how much the edges stand above the middle
    float Station;  // m between the roller sets
    float Length() const { return (Head - Tail).Size(); }
    V3 Dir() const { return (Head - Tail).GetSafeNormal(); }
    V3 Up() const { const V3 D = Dir(); return V3(-D.Z, 0.f, D.X); }
    V3 At(float S, float Y, float H) const { return Tail + Dir() * S + Up() * H + V3(0.f, Y, 0.f); }
    float Pitch() const { return FMath::RadiansToDegrees(FMath::Atan2(Head.Z - Tail.Z, Head.X - Tail.X)); }
    float Loop() const { return 2.f * Length() + UE_TWO_PI * Drum; }
    float Edge(float S) const { return FMath::SmoothStep(0.f, 0.7f, S) * FMath::SmoothStep(0.f, 0.7f, Length() - S); } // 0..1 of the trough
    // Place on the closed loop, from the tail over the top: point on the surface, pitch in degrees, share of the trough.
    void OnLoop(float S, V3& Point, float& PitchDeg, float& TroughShare) const;
};

// Crusher. The steel apron starts at ground level at the intake, 3.4 m behind the origin, and climbs to the jaws.
inline const FBelt Apron{V3(-3.20f, 0.f, 0.32f), V3(-0.98f, 0.f, 2.10f), 0.15f, 0.47f, 0.f, 0.f};
inline const FBelt Outlet{V3(-0.50f, 0.f, 0.35f), V3(4.16f, 0.f, 1.16f), 0.13f, 0.36f, 0.09f, 0.8f};
const V3 House(0.45f, 0.f, 0.12f);           // the jaw box and its drive are drawn about this point
const V3 JawPivot(0.10f, 0.f, 1.75f);        // from House
constexpr float FlyRadius = 0.62f, FlyY = 0.88f;
const V3 MotorAxis(1.30f, FlyY, 1.32f);      // from House
constexpr float MotorPulley = 0.14f;
constexpr int32 Pans = 26, Cleats = 35;      // round the apron and the belt

// Concrete pipe, laid in sections along X. The origin lies on its floor, at the inlet.
constexpr float PipeSection = 2.5f, PipeInner = 0.60f, PipeOuter = 0.75f;

// Pressure washer of the yard: two frames with nozzles, machines drive through between them along X.
constexpr float WashY = 3.1f, WashNozzleY = 2.88f, WashTop = 3.05f; // m
inline const float WashX[2] = {-0.6f, 0.6f};

enum class EPiece : uint8 { Body, Jaw, FlyWheel, Pan, Cleat, Stone0, Stone1, Stone2, Clod0, Clod1, Pipe, Washer, Pump, PumpWheel, Count };
void PumpMesh(FTerraMesh& M, FTerraMesh& Detail);      // TerraPlaceablePump.cpp
void PumpWheelMesh(FTerraMesh& M, FTerraMesh& Detail);
struct FPiece
{
    void (*Build)(FTerraMesh& M, FTerraMesh& Detail); // Detail: bolts and wires, only drawn close up
    float GroundZ;                                    // height of the origin above the ground, for the dirt
    bool bRaw;                                        // stones: no dirt or shading baked in
};
const FPiece& Piece(EPiece Id);
float RockDust(EPiece Id, const V3& P);               // 0..1, where the passing rock leaves dust
}