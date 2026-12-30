// Drainage pump: a diesel set on two floats. It stands on wet ground, rides on deeper water, and its hose follows the
// ground to where the water comes out. What it does with the water is in TerraPlaceables.cpp.
#include "Game/TerraPlaceables.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Game/TerraPlaceableMeshes.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "TerraWorldSubsystem.h"

namespace TerraYard
{
namespace
{
constexpr float FloatY = 0.62f, FloatR = 0.27f, FloatHalf = 1.12f; // m
constexpr float ShaftZ = 0.92f;
const V3 Wheel(0.33f, 0.f, ShaftZ);          // between engine and pump, turns about X
const V3 Bend(1.0146f, 0.27f, 1.2036f), OutDir(0.7648f, 0.f, -0.6442f); // end of the outlet bend and where it points
const V3 Mouth = Bend + OutDir * 0.17f;      // where the hose begins
constexpr float HoseR = 0.085f, Draught = 0.24f;

struct FAlongX : FTerraMesh::FScope { FAlongX(FTerraMesh& M, const V3& At) : FScope(M, At, FRotator3f(0.f, -90.f, 0.f)) {} }; // lathes turn about Y

// Two flanges bolted together on a pipe along X.
void Flange(FTerraMesh& M, FTerraMesh& D, const V3& At, float R)
{
    const ETerraMat Old = M.Mat;
    M.Mat = ETerraMat::Steel;
    { FAlongX S(M, At); M.Lathe({V2(-0.024f, 0.f), V2(-0.024f, R - 0.004f), V2(-0.020f, R), V2(-0.003f, R), V2(-0.002f, R - 0.008f), V2(0.002f, R - 0.008f), V2(0.003f, R), V2(0.020f, R), V2(0.024f, R - 0.004f), V2(0.024f, 0.f)}, 32); }
    FAlongX S(D, At);
    D.Mat = ETerraMat::Chrome;
    for (float Out : {-1.f, 1.f}) { D.Bolts(V3(0.f, Out * 0.024f, 0.f), R - 0.022f, 8, 0.011f, Out); }
    M.Mat = Old;
}
}

void PumpMesh(FTerraMesh& M, FTerraMesh& D)
{
    M.Fine = D.Fine = 1.6f;
    // Floats with domed ends, welded seams and straps
    for (float S : {-1.f, 1.f})
    {
        const V3 C(0.f, S * FloatY, FloatR);
        M.Mat = ETerraMat::Accent;
        {
            FAlongX Lie(M, C);
            const float R = FloatR, L = FloatHalf - 0.13f;
            M.Lathe({V2(-L - 0.13f, 0.f), V2(-L - 0.115f, 0.10f), V2(-L - 0.07f, 0.19f), V2(-L, R - 0.01f), V2(-L + 0.02f, R), V2(-0.02f, R), V2(-0.012f, R + 0.006f), V2(0.012f, R + 0.006f), V2(0.02f, R),
                V2(L - 0.02f, R), V2(L, R - 0.01f), V2(L + 0.07f, 0.19f), V2(L + 0.115f, 0.10f), V2(L + 0.13f, 0.f)}, 40);
        }
        for (float X : {-0.62f, 0.62f})
        {
            M.Mat = ETerraMat::Frame;
            { FAlongX Lie(M, C + V3(X, 0.f, 0.f)); M.Lathe({V2(-0.035f, FloatR - 0.01f), V2(-0.035f, FloatR + 0.009f), V2(0.035f, FloatR + 0.009f), V2(0.035f, FloatR - 0.01f)}, 40); }
            M.Box(C + V3(X, 0.f, FloatR + 0.03f), V3(0.07f, 0.10f, 0.035f), 0.008f); // saddle
            D.Mat = ETerraMat::Chrome;
            for (float B : {-0.065f, 0.065f}) { D.Cylinder(C + V3(X, B, FloatR + 0.06f), C + V3(X, B, FloatR + 0.085f), 0.013f, 6, 0.003f); }
        }
        // Towing eyes at the ends
        M.Mat = ETerraMat::Steel;
        for (float X : {-1.f, 1.f}) { M.Tube({C + V3(X * 1.08f, 0.f, 0.05f), C + V3(X * 1.17f, 0.f, 0.05f), C + V3(X * 1.20f, 0.f, 0.f), C + V3(X * 1.17f, 0.f, -0.05f), C + V3(X * 1.08f, 0.f, -0.05f)}, 0.011f, 8); }
    }
    // Cross beams and the deck of tread plate
    M.Mat = ETerraMat::Frame;
    for (float X : {-0.62f, 0.62f}) { M.Box(V3(X, 0.f, 0.60f), V3(0.045f, FloatY + 0.10f, 0.035f), 0.006f); }
    for (float Y : {-0.30f, 0.30f}) { M.Box(V3(0.02f, Y, 0.60f), V3(0.90f, 0.03f, 0.035f), 0.006f); }
    M.Box(V3(-0.16f, 0.f, 0.643f), V3(0.72f, 0.42f, 0.008f), 0.003f);
    D.Mat = ETerraMat::Steel;
    for (int32 I = 0; I < 11; ++I) { for (float S : {-1.f, 1.f}) { const float X = -0.82f + 0.13f * I; D.Strut(V3(X, S * 0.36f, 0.653f), V3(X + 0.05f, S * 0.40f, 0.653f), V3(0, 0, 1), 0.007f, 0.003f, 0.002f); } }

    // Engine: block, sump, finned cylinders, hood over it
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-0.20f, 0.f, 0.86f), V3(0.34f, 0.17f, 0.17f), 0.02f);
    M.Box(V3(-0.20f, 0.f, 0.69f), V3(0.28f, 0.13f, 0.05f), 0.015f);
    for (float X : {-0.44f, 0.04f}) { for (float S : {-1.f, 1.f}) { M.Mat = ETerraMat::Rubber; M.Cylinder(V3(X, S * 0.20f, 0.65f), V3(X, S * 0.20f, 0.70f), 0.035f, 14, 0.006f); M.Mat = ETerraMat::Frame; M.Box(V3(X, S * 0.19f, 0.715f), V3(0.045f, 0.045f, 0.015f), 0.004f); } }
    M.Mat = ETerraMat::Paint;
    M.Prism({V2(-0.63f, 0.98f), V2(-0.63f, 1.30f), V2(-0.60f, 1.355f), V2(-0.54f, 1.38f), V2(0.05f, 1.38f), V2(0.13f, 1.35f), V2(0.18f, 1.28f), V2(0.20f, 1.18f), V2(0.20f, 0.98f)}, -0.27f, 0.27f, 0.022f);
    M.Mat = ETerraMat::Frame;
    M.Prism({V2(-0.63f, 0.70f), V2(-0.63f, 0.975f), V2(-0.50f, 0.975f), V2(-0.50f, 0.70f)}, -0.26f, 0.26f, 0.012f); // radiator
    M.Mat = ETerraMat::Steel;
    M.Grille(V3(-0.635f, 0.f, 1.02f), V2(0.21f, 0.26f), 13, 0.02f);
    for (float S : {-1.f, 1.f})
    {
        M.Mat = ETerraMat::Frame;
        M.GrilleSide(V3(-0.37f, S * 0.272f, 1.17f), V2(0.17f, 0.11f), 9, S);
        D.Mat = ETerraMat::Chrome;
        for (float X : {-0.10f, 0.12f}) { D.Box(V3(X, S * 0.278f, 1.03f), V3(0.022f, 0.008f, 0.035f), 0.003f); } // latches
        // Under the hood: injection pump, starter, filters and lines
        M.Mat = S > 0.f ? ETerraMat::Accent : ETerraMat::Steel;
        M.Cylinder(V3(-0.33f, S * 0.225f, 0.74f), V3(-0.33f, S * 0.225f, 0.90f), 0.047f, 18, 0.008f);
        M.Mat = ETerraMat::Steel;
        M.Cylinder(V3(-0.17f, S * 0.215f, 0.80f), V3(0.05f, S * 0.215f, 0.80f), 0.045f, 18, 0.008f);
        D.Mat = ETerraMat::Rubber;
        D.Tube({V3(-0.33f, S * 0.225f, 0.90f), V3(-0.31f, S * 0.24f, 0.95f), V3(-0.18f, S * 0.235f, 0.945f), V3(-0.05f, S * 0.225f, 0.90f), V3(0.0f, S * 0.215f, 0.85f)}, 0.009f, 8);
    }
    // Filler cap, air cleaner, exhaust with silencer and rain flap
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(-0.46f, -0.12f, 1.375f), V3(-0.46f, -0.12f, 1.415f), 0.045f, 20, 0.008f);
    M.Cylinder(V3(-0.42f, 0.10f, 1.38f), V3(-0.42f, 0.10f, 1.41f), 0.05f, 20, 0.004f);
    M.Cylinder(V3(-0.42f, 0.10f, 1.41f), V3(-0.42f, 0.10f, 1.50f), 0.085f, 24, 0.02f);
    M.Mat = ETerraMat::Steel;
    M.Tube({V3(0.02f, 0.12f, 1.36f), V3(0.02f, 0.12f, 1.46f), V3(0.02f, 0.12f, 1.80f), V3(0.015f, 0.12f, 1.86f), V3(-0.02f, 0.12f, 1.91f), V3(-0.07f, 0.12f, 1.94f)}, 0.026f, 14);
    M.Cylinder(V3(0.02f, 0.12f, 1.45f), V3(0.02f, 0.12f, 1.74f), 0.062f, 24, 0.018f);
    // Control box with key, gauge and lamp
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-0.80f, 0.22f, 1.02f), V3(0.045f, 0.11f, 0.13f), 0.010f);
    M.Strut(V3(-0.80f, 0.22f, 0.65f), V3(-0.80f, 0.22f, 0.90f), V3(1, 0, 0), 0.025f, 0.012f, 0.004f);
    { FAlongX S(M, V3(-0.848f, 0.18f, 1.08f)); M.Mat = ETerraMat::Chrome; M.Lathe({V2(-0.012f, 0.026f), V2(-0.012f, 0.034f), V2(0.006f, 0.036f)}, 24); M.Mat = ETerraMat::Glass; M.Lathe({V2(-0.006f, 0.f), V2(-0.006f, 0.028f), V2(0.004f, 0.030f)}, 24); }
    M.Mat = ETerraMat::Lamp;
    M.Cylinder(V3(-0.862f, 0.27f, 1.09f), V3(-0.842f, 0.27f, 1.09f), 0.014f, 14, 0.004f);

    // Pump: casing, scroll that rises into the outlet, bend towards the hose
    M.Mat = ETerraMat::Paint;
    {
        FAlongX S(M, V3(0.58f, 0.f, ShaftZ));
        M.Lathe({V2(-0.15f, 0.f), V2(-0.15f, 0.10f), V2(-0.10f, 0.12f), V2(-0.095f, 0.235f), V2(-0.085f, 0.25f), V2(0.085f, 0.25f), V2(0.095f, 0.235f), V2(0.10f, 0.15f), V2(0.17f, 0.115f), V2(0.20f, 0.11f), V2(0.20f, 0.f)}, 40);
    }
    TArray<V3> Scroll;
    for (int32 I = 0; I <= 22; ++I)
    {
        const float P = float(I) / 22.f, A = FMath::DegreesToRadians(FMath::Lerp(60.f, 360.f, P)), R = FMath::Lerp(0.17f, 0.27f, P); // from the top backwards round to the right side
        Scroll.Add(V3(0.58f, R * FMath::Cos(A), ShaftZ + R * FMath::Sin(A)));
    }
    for (const V3& P : {V3(0.58f, 0.27f, 0.98f), V3(0.58f, 0.27f, 1.08f)}) { Scroll.Add(P); }
    for (int32 I = 1; I <= 7; ++I) { const float A = 0.5f * UE_PI * float(I) / 7.f; Scroll.Add(V3(0.76f - 0.18f * FMath::Cos(A), 0.27f, 1.08f + 0.18f * FMath::Sin(A))); }
    for (int32 I = 1; I <= 5; ++I) { const float A = 0.7f * float(I) / 5.f; Scroll.Add(V3(0.86f + 0.24f * FMath::Sin(A), 0.27f, 1.26f - 0.24f * (1.f - FMath::Cos(A)))); }
    M.Tube(Scroll, HoseR, 20);
    { FAlongX S(D, V3(0.58f, 0.f, ShaftZ)); D.Mat = ETerraMat::Steel; D.Bolts(V3(0.f, 0.096f, 0.f), 0.215f, 12, 0.012f, 1.f); D.Bolts(V3(0.f, -0.096f, 0.f), 0.215f, 12, 0.012f, -1.f); }
    // Feet under the casing
    M.Mat = ETerraMat::Frame;
    for (float S : {-1.f, 1.f}) { M.Strut(V3(0.58f, S * 0.15f, 0.63f), V3(0.58f, S * 0.12f, 0.76f), V3(1, 0, 0), 0.05f, 0.05f, 0.008f); }
    // Suction bend down between the floats, with its basket
    M.Mat = ETerraMat::Steel;
    TArray<V3> Suck = {V3(0.78f, 0.f, ShaftZ)};
    for (int32 I = 0; I <= 7; ++I) { const float A = 0.5f * UE_PI * float(I) / 7.f; Suck.Add(V3(0.83f + 0.15f * FMath::Sin(A), 0.f, ShaftZ - 0.15f * (1.f - FMath::Cos(A)))); }
    Suck.Add(V3(0.98f, 0.f, 0.34f));
    M.Tube(Suck, 0.082f, 20);
    Flange(M, D, V3(0.795f, 0.f, ShaftZ), 0.135f);
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(0.98f, 0.f, 0.03f), V3(0.98f, 0.f, 0.05f), 0.135f, 24, 0.005f);
    M.Cylinder(V3(0.98f, 0.f, 0.33f), V3(0.98f, 0.f, 0.35f), 0.135f, 24, 0.005f);
    for (int32 I = 0; I < 20; ++I) { const float A = UE_TWO_PI * float(I) / 20.f; const V3 P(0.98f + 0.125f * FMath::Cos(A), 0.125f * FMath::Sin(A), 0.f); M.Cylinder(P + V3(0, 0, 0.04f), P + V3(0, 0, 0.34f), 0.006f, 6, 0.f); }

    // Guard frame of bent pipe over everything, with the eye for the crane
    M.Mat = ETerraMat::Accent;
    for (float S : {-1.f, 1.f})
    {
        const float Y = S * 0.40f;
        TArray<V3> Bow = {V3(-0.74f, Y, 0.64f), V3(-0.74f, Y, 1.40f)};
        for (int32 I = 1; I <= 5; ++I) { const float A = 0.5f * UE_PI * float(I) / 5.f; Bow.Add(V3(-0.60f - 0.14f * FMath::Cos(A), Y, 1.46f + 0.14f * FMath::Sin(A))); }
        for (int32 I = 0; I <= 5; ++I) { const float A = 0.5f * UE_PI * float(I) / 5.f; Bow.Add(V3(0.26f + 0.14f * FMath::Sin(A), Y, 1.46f + 0.14f * FMath::Cos(A))); }
        Bow.Add(V3(0.40f, Y, 0.64f));
        M.Tube(Bow, 0.024f, 14);
        M.Mat = ETerraMat::Frame;
        for (float X : {-0.74f, 0.40f}) { M.Box(V3(X, Y, 0.655f), V3(0.05f, 0.05f, 0.008f), 0.003f); }
        M.Mat = ETerraMat::Accent;
    }
    for (float X : {-0.55f, 0.24f}) { M.Tube({V3(X, -0.40f, 1.60f), V3(X, 0.40f, 1.60f)}, 0.022f, 14); }
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-0.155f, 0.f, 1.60f), V3(0.42f, 0.03f, 0.022f), 0.005f);
    M.Mat = ETerraMat::Steel;
    TArray<V3> Eye;
    for (int32 I = 0; I <= 14; ++I) { const float A = UE_PI * (float(I) / 14.f * 1.2f - 0.1f); Eye.Add(V3(-0.155f + 0.06f * FMath::Cos(A), 0.f, 1.66f + 0.06f * FMath::Sin(A))); }
    M.Tube(Eye, 0.013f, 10);
}

void PumpWheelMesh(FTerraMesh& M, FTerraMesh& D) // flywheel and coupling, about X
{
    M.Fine = 1.2f;
    FAlongX S(M, V3::ZeroVector);
    M.Mat = ETerraMat::Steel;
    M.Lathe({V2(-0.03f, 0.f), V2(-0.03f, 0.16f), V2(-0.036f, 0.17f), V2(-0.036f, 0.200f), V2(-0.030f, 0.205f), V2(0.030f, 0.205f), V2(0.036f, 0.200f), V2(0.036f, 0.17f), V2(0.012f, 0.16f), V2(0.012f, 0.07f), V2(0.12f, 0.06f), V2(0.12f, 0.f)}, 44);
    M.Mat = ETerraMat::Accent;
    M.Prism({V2(-0.045f, 0.09f), V2(0.045f, 0.09f), V2(0.065f, 0.155f), V2(-0.065f, 0.155f)}, 0.008f, 0.024f, 0.004f); // mark that shows it turning
    M.Mat = ETerraMat::Rubber;
    for (int32 I = 0; I < 6; ++I) { const float A = UE_TWO_PI * (float(I) + 0.5f) / 6.f; const V3 P(0.115f * FMath::Cos(A), 0.f, 0.115f * FMath::Sin(A)); if (I != 1) { M.Cylinder(P + V3(0, 0.010f, 0), P + V3(0, 0.016f, 0), 0.026f, 16, 0.f); } }
    (void)D;
}
}

using namespace TerraYard;

void ATerraPlaceable::BuildPump()
{
    if (bGhost && BaseMaterial)
    {
        GhostMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Materials.Add(GhostMaterial);
    }
    Cleats.Add(AddPiece(EPiece::Pump, V3::ZeroVector));
    Cleats.Add(AddPiece(EPiece::PumpWheel, Wheel));
    HoseMesh = NewObject<UProceduralMeshComponent>(this);
    HoseMesh->SetupAttachment(Root);
    HoseMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HoseMesh->SetCastShadow(!bGhost);
    UTerraPlaceableMeshes* Shared = GetWorld()->GetSubsystem<UTerraPlaceableMeshes>();
    for (int32 I = 0; I < TerraMatCount; ++I) { HoseMesh->SetMaterial(I, GhostMaterial ? static_cast<UMaterialInterface*>(GhostMaterial) : Shared->Material(I)); }
    HoseMesh->RegisterComponent();
    HoseAt.Reset();
    Afloat = -1.f;
    if (!bGhost)
    {
        AddDust();
        UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
        if (W && W->IsRunning())
        {
            terra::BodyDef D;
            terra::Shape S;
            S.type = terra::Shape::Box;
            S.local.pos = terra::Vec3(0.f, 0.f, 0.30f);
            S.halfExtents = terra::Vec3(1.12f, 0.88f, 0.34f);
            D.shapes.push_back(S);
            S.local.pos = terra::Vec3(0.05f, 0.f, 1.10f);
            S.halfExtents = terra::Vec3(0.85f, 0.42f, 0.50f);
            D.shapes.push_back(S);
            D.mass = 1000.f;
            D.transform = TerraUnits::ToCore(GetActorTransform());
            D.flags = terra::BodyKinematic;
            D.userTag = terra::TagStatic;
            Body = W->Sim().CreateBody(D);
        }
    }
    LayHose();
}

// Height of the water it rides on, and the hose over the ground or the water to the outlet.
void ATerraPlaceable::LayHose()
{
    UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (Type != ETerraPlaceable::Pump || !HoseMesh || !W || !W->IsRunning()) { return; }
    const terra::ITerrain& T = W->Terrain();
    const FTransform Here = GetActorTransform();
    const auto Surface = [&](float X, float Y) // m above the origin
    {
        const FVector P = Here.TransformPosition(FVector(X, Y, 0.f) * 100.0) * 0.01;
        const terra::TerrainSample S = T.Sample(float(P.X), float(P.Y));
        return S.height + S.waterDepth - float(Here.GetLocation().Z * 0.01);
    };
    const float Rides = FMath::Max(0.f, Surface(0.f, 0.f) - Draught);
    if (Afloat < 0.f) { FloatUp = Rides; }
    Afloat = Rides;

    const float End = (OutputPoint() - Here.GetLocation()).Size2D() * 0.01f, Step = 0.4f;
    const int32 Num = FMath::CeilToInt32((End - Mouth.X) / Step) + 1;
    TArray<V3> P;
    TArray<float> Low;
    for (int32 I = 0; I < Num; ++I)
    {
        const float X = FMath::Lerp(Mouth.X, End, float(I) / float(Num - 1)), In = FMath::SmoothStep(1.5f, 5.f, X) * FMath::SmoothStep(0.f, 4.f, End - X);
        const float Y = Mouth.Y * (1.f - FMath::SmoothStep(3.f, End - 1.f, X)) + In * (0.38f * FMath::Sin(X * 0.42f) + 0.16f * FMath::Sin(X * 1.1f + 1.f));
        Low.Add(Surface(X, Y) + HoseR * 0.85f);
        P.Add(V3(X, Y, Low.Last()));
    }
    // From the pump it hangs down, at the end it rests on a stand; between them it bridges small hollows.
    P[0].Z = Mouth.Z + FloatUp;
    P.Last().Z = Low.Last() + 0.24f;
    for (int32 Pass = 0; Pass < 12; ++Pass) { for (int32 I = 1; I + 1 < Num; ++I) { P[I].Z = FMath::Max(Low[I], 0.35f * P[I].Z + 0.65f * (0.5f * (P[I - 1].Z + P[I + 1].Z) - 0.035f)); } }
    HoseEnd = Here.TransformPosition(FVector(P.Last() + V3(0.42f, 0.f, 0.02f)) * 100.0);

    bool bSame = HoseAt.Num() == Num;
    for (int32 I = 0; bSame && I < Num; ++I) { bSame = FMath::Abs(HoseAt[I] - P[I].Z) < 0.02f; }
    if (bSame) { return; }
    HoseAt.Reset();
    for (const V3& Q : P) { HoseAt.Add(Q.Z); }

    FTerraMesh M;
    M.Mat = ETerraMat::Rubber;
    P.Insert(P[0] - OutDir * 0.20f, 0); // pushed over the end of the bend
    TArray<V3> Fine; // rounder bends
    for (int32 I = 0; I + 1 < P.Num(); ++I)
    {
        const V3 A = P[FMath::Max(I - 1, 0)], B = P[I], C = P[I + 1], E = P[FMath::Min(I + 2, P.Num() - 1)];
        for (int32 K = 0; K < 3; ++K) { const float U = K / 3.f; Fine.Add(FMath::CubicInterp(B, (C - A) * 0.5f, C, (E - B) * 0.5f, U)); }
    }
    Fine.Add(P.Last());
    M.Tube(Fine, HoseR, 14);
    for (int32 I = 1; I < P.Num(); I += 15) // couplings
    {
        const V3 D = I == 1 ? OutDir : (P[FMath::Min(I + 1, P.Num() - 1)] - P[I - 1]).GetSafeNormal(), C = I == 1 ? P[1] - OutDir * 0.13f : P[I]; // the first one covers the joint with the pump
        M.Mat = ETerraMat::Chrome;
        M.Cylinder(C - D * 0.09f, C + D * 0.09f, HoseR + 0.012f, 20, 0.006f);
        M.Mat = ETerraMat::Steel;
        for (float S : {-0.045f, 0.045f}) { M.Cylinder(C + D * (S - 0.012f), C + D * (S + 0.012f), HoseR + 0.026f, 20, 0.005f); }
    }
    // Outlet pipe on its stand
    const V3 Q = P.Last(), Tip = Q + V3(0.42f, 0.f, 0.02f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(Q - V3(0.08f, 0.f, 0.f), Tip, HoseR + 0.010f, 24, 0.004f);
    M.Cylinder(Tip - V3(0.03f, 0.f, 0.f), Tip, HoseR + 0.030f, 24, 0.004f);
    M.Mat = ETerraMat::Rubber;
    M.Cylinder(Tip, Tip + V3(0.002f, 0.f, 0.f), HoseR - 0.006f, 24, 0.f); // dark bore
    M.Mat = ETerraMat::Accent;
    for (float S : {-1.f, 1.f}) { M.Strut(Q + V3(0.20f, S * 0.05f, -0.06f), Q + V3(0.20f, S * 0.24f, -0.75f), V3(1.f, 0.f, 0.f), 0.022f, 0.022f, 0.004f); }
    M.Strut(Q + V3(0.20f, -0.12f, -HoseR - 0.02f), Q + V3(0.20f, 0.12f, -HoseR - 0.02f), V3(0.f, 0.f, 1.f), 0.03f, 0.018f, 0.004f);
    for (FTerraVehSection& S : M.Sections) { for (int32 I = 0; I < S.Col.Num(); ++I) { S.Col[I] = FColor(60, uint8(S.Nrm[I].Z < -0.2 ? 150 : 90), uint8(170.0 + 85.0 * FMath::Clamp(S.Nrm[I].Z + 0.6, 0.0, 1.0)), 128); } }
    HoseMesh->ClearAllMeshSections();
    M.Create(HoseMesh);
}

void ATerraPlaceable::MovePump(float Dt)
{
    if (Cleats.Num() < 2) { return; }
    Run = FMath::Max(0.f, Run - Dt);
    BeltPhase += Dt;
    HoseWait -= Dt;
    if (HoseWait <= 0.f) { HoseWait = 0.5f; LayHose(); }
    Speed = FMath::FInterpConstantTo(Speed, Run > 0.f ? 1.f : 0.f, Dt, 0.7f);
    FloatUp = FMath::FInterpTo(FloatUp, FMath::Max(Afloat, 0.f), Dt, 2.f);
    // Afloat it bobs; the engine shakes it.
    const float Free = FMath::Clamp(FloatUp * 6.f, 0.f, 1.f), Shake = 0.0012f * Speed;
    const FVector Up(0.0, 0.0, 100.0 * (FloatUp + Free * 0.012f * FMath::Sin(BeltPhase * 1.7f) + Shake * FMath::Sin(BeltPhase * 71.f)));
    const FRotator Tilt(Free * 0.7f * FMath::Sin(BeltPhase * 1.3f), 0.f, Free * 0.9f * FMath::Sin(BeltPhase * 1.05f + 0.7f) + 6.f * Shake * FMath::Sin(BeltPhase * 57.f));
    Turned = FMath::Fmod(Turned + 23.f * Speed * Dt, UE_TWO_PI);
    Cleats[0]->SetRelativeLocationAndRotation(Up, Tilt);
    Cleats[1]->SetRelativeLocationAndRotation(Up + Tilt.RotateVector(FVector(Wheel) * 100.0), Tilt.Quaternion() * FQuat(FVector::ForwardVector, double(Turned)));
    UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (Body && W && W->IsRunning())
    {
        const terra::Transform At = TerraUnits::ToCore(FTransform(GetActorQuat(), GetActorLocation() + FVector(0.0, 0.0, 100.0 * FloatUp)));
        const terra::Transform Was = W->Sim().GetState(Body).transform;
        if (FMath::Abs(At.pos.z - Was.pos.z) > 0.02f || FMath::Abs(At.rot.z - Was.rot.z) > 0.001f) { W->Sim().SetTransform(Body, At, true); }
    }
    FVector Eye = GetActorLocation();
    if (const APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (PC->PlayerCameraManager) { Eye = PC->PlayerCameraManager->GetCameraLocation(); } }
    MoveDust(Dt, Eye);
}

// Free of charge: only where it points changes.
void ATerraPlaceable::Turn(float Degrees)
{
    AddActorWorldRotation(FRotator(0.f, Degrees, 0.f));
    HoseAt.Reset();
    LayHose();
}