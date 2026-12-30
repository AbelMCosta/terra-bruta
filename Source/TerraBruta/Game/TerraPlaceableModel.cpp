// How the crusher looks and moves, and what it is solid with. What it does with the soil is in TerraPlaceables.cpp.
#include "Game/TerraPlaceables.h"

#include "Camera/PlayerCameraManager.h"
#include "Character/TerraCharacter.h"
#include "Game/TerraGameSubsystem.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/TerraPlaceableMeshes.h"
#include "Game/TerraSoil.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleActor.h"

#define LOCTEXT_NAMESPACE "TerraPlaceables"

using namespace TerraYard;

namespace TerraYardTune
{
constexpr float ApronSpeed = 0.42f, OutletSpeed = 1.5f; // m/s
constexpr float Turning = 9.5f;                         // rad/s of the flywheels
constexpr float ApronRow = 0.115f, OutletRow = 0.105f;  // m between rows of pieces
constexpr float OutletFrom = 0.45f;                     // m along the belt, under the jaws
constexpr double Seen = 12000.0;                        // cm, further away nothing moves
constexpr int32 FirstLoose = 2, LooseKinds = 5;

static float Hash(uint32 A, uint32 B)
{
    uint32 H = A * 0x9E3779B1u ^ (B * 0x85EBCA77u + 0x7F4A7C15u);
    H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
    return float(H >> 8) / 16777216.f;
}
static bool Rock(uint8 S) { return S == uint8(terra::ESoil::Bedrock) || S == uint8(terra::ESoil::Rubble) || (S >= uint8(terra::ESoil::CoalOre) && S <= uint8(terra::ESoil::GoldOre)); }
static uint8 Pick(const terra::SoilLoad& L, float R)
{
    float Left = R * L.Total();
    for (int32 S = 0; S < terra::kSoilCount; ++S) { Left -= L.volume[S]; if (Left < 0.f) { return uint8(S); } }
    return uint8(terra::ESoil::Gravel);
}
static FQuat4f Any(uint32 S)
{
    const float A = Hash(S, 11) * UE_TWO_PI, B = Hash(S, 12) * UE_TWO_PI, U = Hash(S, 13), P = FMath::Sqrt(1.f - U), Q = FMath::Sqrt(U);
    return FQuat4f(P * FMath::Sin(A), P * FMath::Cos(A), Q * FMath::Sin(B), Q * FMath::Cos(B));
}
}

UStaticMeshComponent* ATerraPlaceable::AddPiece(EPiece Id, const V3& At)
{
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
    C->SetupAttachment(Root);
    C->SetStaticMesh(GetWorld()->GetSubsystem<UTerraPlaceableMeshes>()->Mesh(Id));
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetRelativeLocation(FVector(At) * 100.0);
    if (GhostMaterial) { for (int32 I = 0; I < C->GetNumMaterials(); ++I) { C->SetMaterial(I, GhostMaterial); } C->SetCastShadow(false); }
    C->RegisterComponent();
    Meshes.Add(C);
    return C;
}

UInstancedStaticMeshComponent* ATerraPlaceable::AddMany(EPiece Id, int32 Num, bool bGrains)
{
    UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(this);
    C->SetupAttachment(Root);
    C->SetStaticMesh(GetWorld()->GetSubsystem<UTerraPlaceableMeshes>()->Mesh(Id));
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetHasPerInstancePrevTransforms(true);
    C->bAffectDistanceFieldLighting = false;
    C->SetCastShadow(false); // they move every frame between plates that already shade them
    if (bGrains)
    {
        C->SetNumCustomDataFloats(4);
        if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Terra/Terrain/M_Clod.M_Clod"), nullptr, LOAD_NoWarn | LOAD_Quiet)) { C->SetMaterial(0, M); }
    }
    if (GhostMaterial) { for (int32 I = 0; I < C->GetNumMaterials(); ++I) { C->SetMaterial(I, GhostMaterial); } C->SetCastShadow(false); }
    C->RegisterComponent();
    TArray<FTransform> At;
    At.Init(FTransform(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector), Num);
    C->AddInstances(At, false);
    Many.Add(C);
    return C;
}

void ATerraPlaceable::AddDust()
{
    UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Terra/Terrain/M_Dust.M_Dust"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    if (!M) { return; }
    DustMesh = NewObject<UProceduralMeshComponent>(this);
    DustMesh->SetupAttachment(Root);
    DustMesh->SetUsingAbsoluteLocation(true);
    DustMesh->SetUsingAbsoluteRotation(true);
    DustMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    DustMesh->SetCastShadow(false);
    DustMesh->SetMaterial(0, M);
    DustMesh->RegisterComponent();
    DustMesh->SetWorldTransform(FTransform::Identity);
}

void ATerraPlaceable::BuildWasher()
{
    AddPiece(EPiece::Washer, V3::ZeroVector);
    if (bGhost) { return; }
    AddDust();
    UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!W || !W->IsRunning()) { return; }
    terra::BodyDef D;
    const auto Block = [&D](const V3& Mid, const V3& Half)
    {
        terra::Shape S;
        S.type = terra::Shape::Box;
        S.local.pos = terra::Vec3(Mid.X, Mid.Y, Mid.Z);
        S.halfExtents = terra::Vec3(Half.X, Half.Y, Half.Z);
        D.shapes.push_back(S);
    };
    for (float S : {-1.f, 1.f})
    {
        Block(V3(0.f, S * (WashY + 0.02f), 1.60f), V3(1.12f, 0.16f, 1.68f));
        for (float X : {-1.75f, 1.75f}) { Block(V3(X, S * WashY, 0.45f), V3(0.085f, 0.085f, 0.55f)); }
    }
    Block(V3(0.f, WashY + 1.25f, 0.80f), V3(1.25f, 0.62f, 0.85f));
    D.mass = 1000.f;
    D.transform = TerraUnits::ToCore(GetActorTransform());
    D.flags = terra::BodyKinematic;
    D.userTag = terra::TagStatic;
    Body = W->Sim().CreateBody(D);
}

// Cleans whoever stands between the frames, and draws the jets while it runs.
void ATerraPlaceable::Wash(float Dt)
{
    constexpr float Rate = 0.1f, Start = 0.15f, Clean = 0.06f; // of the dirt per second; dirt at which it starts and stops
    Run = FMath::Max(0.f, Run - Dt);
    const FTransform Here = GetActorTransform();
    const auto Between = [&Here](const FVector& At, double Reach)
    {
        const FVector L = Here.InverseTransformPosition(At) * 0.01;
        return FMath::Abs(L.X) < Reach && FMath::Abs(L.Y) < 2.9 && FMath::Abs(L.Z) < 5.0;
    };
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    for (const TWeakObjectPtr<ATerraVehicleActor>& V : GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Vehicles())
    {
        if (!V.IsValid()) { continue; }
        const FVector At = V->GetActorLocation();
        if (!bToldWasher && V->Driver() && V->Grime() > 0.6f && FVector::DistSquared2D(At, GetActorLocation()) < FMath::Square(5000.0))
        {
            bToldWasher = true;
            Game->Notify(LOCTEXT("WashHint", "Lavador de pressão: para a máquina entre as duas colunas para a lavar."));
        }
        const bool bOn = Washed == V;
        if (!Between(At, 4.5) || V->Grime() < (bOn ? Clean : Start))
        {
            if (bOn) { Washed.Reset(); if (V->Grime() < Clean) { Game->Notify(LOCTEXT("WashDone", "Máquina lavada.")); } }
            continue;
        }
        if (!Washed.IsValid()) { Washed = V; }
        V->Rinse(Rate * Dt);
        Run = 0.4f;
    }
    if (ATerraCharacter* C = Game->PlayerCharacter())
    {
        if (!C->IsHidden() && Between(C->GetActorLocation(), 1.6) && C->Grime() > (Run > 0.f ? Clean : Start)) { C->Rinse(2.f * Rate * Dt); Run = FMath::Max(Run, 0.4f); }
    }
    FVector Eye = GetActorLocation();
    if (const APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (PC->PlayerCameraManager) { Eye = PC->PlayerCameraManager->GetCameraLocation(); } }
    MoveDust(Dt, Eye);
}

void ATerraPlaceable::BuildCrusher()
{
    if (bGhost && BaseMaterial)
    {
        GhostMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Materials.Add(GhostMaterial);
    }
    AddPiece(EPiece::Body, V3::ZeroVector);
    const V3 Pivot = House + JawPivot;
    Cleats.Add(AddPiece(EPiece::Jaw, Pivot));
    Cleats[0]->SetCastShadow(false);
    Cleats.Add(AddPiece(EPiece::FlyWheel, Pivot + V3(0.f, FlyY, 0.f)));
    Cleats.Add(AddPiece(EPiece::FlyWheel, Pivot - V3(0.f, FlyY, 0.f)));
    AddMany(EPiece::Pan, Pans, false);
    AddMany(EPiece::Cleat, TerraYard::Cleats, false);
    if (!bGhost)
    {
        for (int32 K = 0; K < TerraYardTune::LooseKinds; ++K) { AddMany(EPiece(int32(EPiece::Stone0) + K), 96, true); }
        Drawn.Init(0, TerraYardTune::LooseKinds);
        AddDust();
        MakeSolid();

    }
    Speed = 1.f; // lays out the pans and the ribs once
    MoveCrusher(0.f);
    Speed = 0.f;
}

// ---------------------------------------------------------------- concrete pipe

void ATerraPlaceable::SetPipe(int32 InSections)
{
    if (Type != ETerraPlaceable::Culvert) { return; }
    if (bGhost && BaseMaterial && !GhostMaterial)
    {
        GhostMaterial = UMaterialInstanceDynamic::Create(BaseMaterial, this);
        Materials.Add(GhostMaterial);
    }
    if (Many.Num() == 0)
    {
        UInstancedStaticMeshComponent* C = AddMany(EPiece::Pipe, 0, false);
        C->SetCastShadow(!bGhost);
        if (!bGhost)
        {
            for (const TCHAR* Path : {TEXT("/Game/Terra/Props/M_Concrete.M_Concrete"), TEXT("/Game/Terra/Props/M_Rock.M_Rock")})
            {
                if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) { C->SetMaterial(0, M); break; }
            }
        }
        Sections = 0;
    }
    if (Sections != InSections)
    {
        Sections = InSections;
        TArray<FTransform> At;
        for (int32 I = 0; I < Sections; ++I) { At.Add(FTransform(FVector(I * PipeSection * 100.f, 0.f, 0.f))); }
        Many[0]->ClearInstances();
        Many[0]->AddInstances(At, false);
    }
    if (!bGhost) { SolidPipe(); }
}

// Solid from outside; under a fill it lies below the wheels and nobody notices it.
void ATerraPlaceable::SolidPipe()
{
    DropSolid();
    UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!W || !W->IsRunning()) { return; }
    const float Half = 0.5f * Sections * PipeSection;
    terra::Shape S;
    S.type = terra::Shape::Capsule;
    S.radius = PipeOuter;
    S.halfHeight = FMath::Max(0.05f, Half - PipeOuter);
    S.local.pos = terra::Vec3(Half, 0.f, PipeInner);
    terra::BodyDef D;
    D.shapes.push_back(S);
    D.mass = 1000.f;
    D.transform = TerraUnits::ToCore(GetActorTransform());
    D.flags = terra::BodyKinematic;
    D.userTag = terra::TagStatic;
    Body = W->Sim().CreateBody(D);
}

// ---------------------------------------------------------------- solid shapes

void ATerraPlaceable::MakeSolid()
{
    UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!W || !W->IsRunning()) { return; }
    const auto Vec = [](const V3& P) { return terra::Vec3(P.X, P.Y, P.Z); };
    terra::BodyDef D;
    const auto Block = [&](const V3& Mid, const V3& Half, float PitchDeg = 0.f)
    {
        terra::Shape S;
        S.type = terra::Shape::Box;
        S.local.pos = Vec(Mid);
        S.local.rot = TerraUnits::ToCore(FQuat(FRotator(PitchDeg, 0.f, 0.f)));
        S.halfExtents = Vec(Half);
        D.shapes.push_back(S);
    };
    // Plate through four points: A B along the foot, C over B, E over A. It also holds grains back.
    const auto Wall = [&](const V3& A, const V3& B, const V3& C, const V3& E, float Thick, bool bBody)
    {
        const V3 X = ((B - A) + (C - E)).GetSafeNormal(), Z = X.Cross((E - A) + (C - B)).GetSafeNormal(), Y = Z.Cross(X);
        terra::Shape S;
        S.type = terra::Shape::Box;
        S.local.pos = Vec((A + B + C + E) * 0.25f);
        S.local.rot = TerraUnits::ToCore(FQuat(FMatrix(FVector(X), FVector(Y), FVector(Z), FVector::ZeroVector)));
        S.halfExtents = terra::Vec3(0.25f * ((B - A).Size() + (C - E).Size()), 0.25f * FMath::Abs(((E - A) + (C - B)).Dot(Y)), Thick);
        if (bBody) { D.shapes.push_back(S); }
        terra::ToolPart T;
        T.half = S.halfExtents;
        T.half.z = FMath::Max(Thick, 0.035f);
        T.pose = S.local;
        T.inner = terra::Vec3(0.f, 0.f, 0.f);
        Plates.Parts.push_back(T);
    };
    Block(V3(0.17f, 0.f, 1.40f), V3(1.13f, 0.62f, 0.62f));                 // jaw box
    Block(V3(0.72f, 0.f, 1.78f), V3(0.96f, 1.08f, 0.78f));                 // flywheels, guards and motor
    Block(V3(0.75f, 0.f, 0.72f), V3(2.20f, 0.87f, 0.12f));                 // chassis
    Block(V3(2.28f, 0.f, 1.42f), V3(0.68f, 0.84f, 0.55f));                 // power pack
    for (float S : {-1.f, 1.f}) { Block(V3(0.45f, S * 1.16f, 0.36f), V3(1.62f, 0.23f, 0.36f)); } // tracks
    Block(V3(1.10f, -1.43f, 1.04f), V3(1.66f, 0.34f, 0.05f));              // walkway, its rail and the ladder
    Block(V3(0.72f, -1.74f, 1.58f), V3(1.24f, 0.03f, 0.52f));
    Block(V3(2.20f, -1.90f, 0.55f), V3(0.25f, 0.12f, 0.50f));
    Block(Outlet.At(0.5f * Outlet.Length(), 0.f, -0.18f), V3(0.5f * Outlet.Length() + 0.2f, 0.53f, 0.22f), Outlet.Pitch());
    Block(V3(3.42f, 0.f, 0.40f), V3(0.06f, 0.66f, 0.40f));
    // Hopper: sides, flared wings, the apron as a ramp. The toe stays free, so that a blade can push up to it.
    const float L = Apron.Length();
    Wall(Apron.At(-0.1f, -0.5f, 0.f), Apron.At(L, -0.5f, 0.f), Apron.At(L, 0.5f, 0.f), Apron.At(-0.1f, 0.5f, 0.f), 0.05f, true);
    Block(Apron.At(0.5f * L + 0.1f, 0.f, -0.20f), V3(0.5f * L - 0.1f, 0.62f, 0.16f), Apron.Pitch());
    for (float S : {-1.f, 1.f})
    {
        Wall(V3(-3.62f, S * 0.56f, 0.12f), V3(-0.80f, S * 0.56f, 1.95f), V3(-0.80f, S * 0.56f, 2.36f), V3(-3.62f, S * 0.56f, 0.98f), 0.035f, true);
        Wall(V3(-3.62f, S * 0.56f, 0.98f), V3(-0.80f, S * 0.56f, 2.36f), V3(-0.83f, S * 0.96f, 2.82f), V3(-3.75f, S * 0.96f, 1.39f), 0.035f, true);
    }
    const terra::Transform Here = TerraUnits::ToCore(GetActorTransform());
    D.mass = 1000.f;
    D.transform = Here;
    D.flags = terra::BodyKinematic;
    D.userTag = terra::TagStatic;
    Body = W->Sim().CreateBody(D);
    for (terra::ToolPart& T : Plates.Parts) { T.pose.pos = Here.ToWorld(T.pose.pos); T.pose.rot = Here.rot * T.pose.rot; }
    Plates.Terrain = &W->Terrain();
    W->Sim().AddListener(&Plates);
}

void ATerraPlaceable::DropSolid()
{
    UTerraWorldSubsystem* W = GetWorld() ? GetWorld()->GetSubsystem<UTerraWorldSubsystem>() : nullptr;
    if (W && W->IsRunning())
    {
        if (Plates.Terrain) { W->Sim().RemoveListener(&Plates); }
        if (Body) { W->Sim().DestroyBody(Body); }
    }
    Plates.Terrain = nullptr;
    Plates.Parts.clear();
    Plates.bActive = false;
    Body = 0;
}

void ATerraPlaceable::EndPlay(const EEndPlayReason::Type Reason)
{
    DropSolid();
    Super::EndPlay(Reason);
}

// ---------------------------------------------------------------- movement

void ATerraPlaceable::MoveCrusher(float Dt)
{
    using namespace TerraYardTune;
    FVector Eye = GetActorLocation();
    if (const APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (PC->PlayerCameraManager) { Eye = PC->PlayerCameraManager->GetCameraLocation(); } }
    if (Dt > 0.f)
    {
        Run = FMath::Max(0.f, Run - Dt);
        Speed = FMath::FInterpConstantTo(Speed, Run > 0.f ? 1.f : 0.f, Dt, Run > 0.f ? 1.2f : 0.35f); // heavy wheels run on for a while
        Plates.bActive = false;
        const UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : W->Vehicles()) { if (V.IsValid() && FVector::DistSquared(V->GetActorLocation(), GetActorLocation()) < FMath::Square(1600.0)) { Plates.bActive = true; break; } }
    }
    if (FVector::DistSquared(Eye, GetActorLocation()) > FMath::Square(Seen) && Dt > 0.f) { return; }
    if (Speed > 0.001f && Meshes.Num() > 0)
    {
        Turned = FMath::Fmod(Turned + Turning * Speed * Dt, UE_TWO_PI);
        const float Deg = FMath::RadiansToDegrees(Turned);
        // The eccentric shaft moves the jaw round at the top and in and out at the foot.
        const V3 Pivot = House + JawPivot;
        Cleats[0]->SetRelativeLocationAndRotation(FVector(Pivot + V3(0.010f * FMath::Cos(Turned), 0.f, 0.010f * FMath::Sin(Turned))) * 100.0, FRotator(1.3f * FMath::Sin(Turned), 0.f, 0.f));
        for (int32 I = 1; I < 3; ++I) { Cleats[I]->SetRelativeRotation(FRotator(-Deg, 0.f, 0.f)); }
        const auto Round = [](UInstancedStaticMeshComponent* C, const FBelt& B, int32 Num, float Way, float Moved, bool bBends)
        {
            TArray<FTransform> Now, Before;
            for (int32 I = 0; I < Num; ++I)
            {
                for (int32 Old = 0; Old < 2; ++Old)
                {
                    V3 P;
                    float Pitch, Trough;
                    B.OnLoop(Way + B.Loop() * float(I) / float(Num) - (Old ? Moved : 0.f), P, Pitch, Trough);
                    (Old ? Before : Now).Add(FTransform(FRotator(Pitch, 0.f, 0.f), FVector(P) * 100.0, FVector(1.0, 1.0, bBends ? FMath::Max(Trough, 0.12f) : 1.0)));
                }
            }
            C->BatchUpdateInstancesTransforms(0, Now, Before, false, true, false);
        };
        const float A = ApronSpeed * Speed * Dt, B = OutletSpeed * Speed * Dt;
        ApronWay = FMath::Fmod(ApronWay + A, Apron.Loop());
        OutletWay = FMath::Fmod(OutletWay + B, Outlet.Loop());
        Round(Many[0], Apron, Pans, ApronWay, A, false);
        Round(Many[1], Outlet, TerraYard::Cleats, OutletWay, B, true);
    }
    if (bGhost || Dt <= 0.f) { return; }
    MoveLoose(Dt);
    MoveDust(Dt, Eye);
}

void ATerraPlaceable::MoveLoose(float Dt)
{
    using namespace TerraYardTune;
    const float A = ApronSpeed * Speed * Dt, B = OutletSpeed * Speed * Dt;
    const auto Add = [&](uint8 Place, uint8 Soil, float Way, float Y, float High, const V3& Size, float Moisture, bool bFlat)
    {
        const uint32 S = Seed++;
        FTerraLoose& L = Loose.AddDefaulted_GetRef();
        const float R = Hash(S, 3);
        L.Place = Place;
        L.Soil = Soil;
        L.Mesh = uint8(Rock(Soil) || Soil == uint8(terra::ESoil::Gravel) ? int32(R * 2.999f) : 3 + int32(R * 1.999f));
        L.Way = Way;
        L.At = V3(0.f, Y, High);
        L.Size = Size;
        L.Turn = bFlat ? FQuat4f(V3(0.f, 0.f, 1.f), Hash(S, 5) * UE_TWO_PI) : Any(S);
        L.Moisture = Moisture;
        L.Random = Hash(S, 4);
    };
    if (Run > 0.f && FeedMix.Total() > 0.f)
    {
        for (ApronOwed += A; ApronOwed > ApronRow; ApronOwed -= ApronRow)
        {
            for (int32 K = 0; K < 7; ++K)
            {
                const uint32 S = Seed + 7919u;
                const uint8 Soil = Pick(FeedMix, Hash(S, 1));
                const float Q = Hash(S, 2), R = Rock(Soil) ? FMath::Lerp(0.055f, 0.165f, Q * Q) : FMath::Lerp(0.040f, 0.105f, Q * Q);
                const bool bSecond = K > 4; // a second layer in the middle
                const float Y = bSecond ? (Hash(S, 6) - 0.5f) * 0.42f : (float(K) - 2.f + Hash(S, 6) - 0.5f) * 0.175f;
                Add(0, Soil, -0.10f + Hash(S, 7) * ApronRow, FMath::Clamp(Y, -0.46f + R, 0.46f - R), R * 0.55f + (bSecond ? 0.12f : 0.015f), V3(R), FeedMix.moisture, false);
            }
        }
    }
    else { ApronOwed = 0.f; }
    if (Run > 0.f && OutMix.Total() > 0.f)
    {
        for (OutletOwed += B; OutletOwed > OutletRow; OutletOwed -= OutletRow)
        {
            for (int32 K = 0; K < 7; ++K)
            {
                const uint32 S = Seed + 7919u;
                const uint8 Soil = Pick(OutMix, Hash(S, 1));
                const float Way = OutletFrom + Hash(S, 7) * OutletRow;
                if (K < 2) { Add(1, Soil, Way, (float(K) - 0.5f) * 0.15f, 0.018f, V3(0.105f, 0.125f, 0.060f + 0.02f * Hash(S, 8)), OutMix.moisture, true); continue; } // the bed
                const float Q = Hash(S, 2), R = FMath::Lerp(0.020f, 0.046f, Q * Q), Y = (Hash(S, 6) - 0.5f) * 0.42f;
                Add(1, Soil, Way, Y, 0.085f * (1.f - FMath::Square(Y / 0.24f)) + 0.4f * R, V3(R), OutMix.moisture, false);
            }
        }
    }
    else { OutletOwed = 0.f; }

    // Loose pieces travel with their surface, then fall.
    TArray<FTransform> Now[LooseKinds], Before[LooseKinds];
    TArray<float> Data[LooseKinds];
    for (int32 I = Loose.Num() - 1; I >= 0; --I)
    {
        FTerraLoose& L = Loose[I];
        V3 P, Was;
        FQuat4f Turn = L.Turn;
        if (L.Place < 2)
        {
            const FBelt& Belt = L.Place ? Outlet : Apron;
            const float Step = L.Place ? B : A;
            L.Way += Step;
            const float Side = FMath::Max(0.f, FMath::Abs(L.At.Y) / Belt.Half - 0.36f) / 0.64f;
            P = Belt.At(L.Way, L.At.Y, L.At.Z + Belt.Trough * Belt.Edge(FMath::Max(L.Way, 0.f)) * Side);
            Was = P - Belt.Dir() * Step;
            Turn = FQuat4f(FRotator3f(Belt.Pitch(), 0.f, 0.f)) * Turn;
            if (L.Way > Belt.Length() + 0.03f)
            {
                L.Turn = Turn;
                L.At = P;
                L.Vel = Belt.Dir() * (L.Place ? OutletSpeed : ApronSpeed) + V3(0.15f * (L.Random - 0.5f), 0.35f * (FMath::Frac(L.Random * 7.f) - 0.5f), 0.f);
                L.Stop = L.Place ? 0.03f : 1.25f;
                L.Place = 2;
            }
        }
        else
        {
            Was = L.At;
            L.Vel.Z -= 9.81f * Dt;
            L.At += L.Vel * Dt;
            L.Turn = FQuat4f(V3(0.f, 1.f, 0.f), 5.f * Dt) * L.Turn;
            P = L.At;
            Turn = L.Turn;
            if (P.Z < L.Stop) { Loose.RemoveAtSwap(I, 1, EAllowShrinking::No); continue; }
        }
        const FVector Size(L.Size);
        Now[L.Mesh].Add(FTransform(FQuat(Turn), FVector(P) * 100.0, Size));
        Before[L.Mesh].Add(FTransform(FQuat(Turn), FVector(Was) * 100.0, Size));
        Data[L.Mesh].Append({TerraSoil::Look(L.Soil), L.Moisture, L.Random, (L.Size.X + L.Size.Y + L.Size.Z) / 3.f});
    }
    const FTransform Hidden(FQuat::Identity, FVector::ZeroVector, FVector::ZeroVector);
    for (int32 K = 0; K < LooseKinds; ++K)
    {
        const int32 Used = Now[K].Num();
        if (Used == 0 && Drawn[K] == 0) { continue; }
        UInstancedStaticMeshComponent* C = Many[FirstLoose + K];
        if (Used > C->GetInstanceCount())
        {
            TArray<FTransform> More;
            More.Init(Hidden, Used - C->GetInstanceCount() + 32);
            C->AddInstances(More, false);
        }
        for (int32 I = Used; I < Drawn[K]; ++I) { Now[K].Add(Hidden); Before[K].Add(Hidden); }
        if (Used > 0) { C->SetCustomData(0, Used - 1, MakeArrayView(Data[K].GetData(), Used * 4), false); }
        C->BatchUpdateInstancesTransforms(0, Now[K], Before[K], false, true, false);
        Drawn[K] = Used;
    }
}

void ATerraPlaceable::MoveDust(float Dt, const FVector& Eye)
{
    if (!DustMesh) { return; }
    const float Dry = FMath::Clamp(1.f - FeedMix.moisture / 0.5f, 0.f, 1.f);
    const bool bPump = Type == ETerraPlaceable::Pump, bWater = bPump || Type == ETerraPlaceable::Washer;
    if (bPump)
    {
        // The jet at the end of the hose.
        for (DustOwed += Speed > 0.4f ? 170.f * Speed * Dt : 0.f; DustOwed >= 1.f && Puffs.Num() < 170; DustOwed -= 1.f)
        {
            FTerraYardPuff Q;
            Q.Pos = HoseEnd + FMath::VRand() * 5.0 + GetActorForwardVector() * FMath::FRandRange(0.f, 12.f);
            Q.Vel = GetActorForwardVector() * FMath::FRandRange(330.f, 430.f) + FVector(0.0, 0.0, 40.0) + FMath::VRand() * 28.0;
            Q.Life = FMath::FRandRange(0.35f, 0.65f);
            Q.Size = FMath::FRandRange(5.f, 9.f);
            Q.Alpha = FMath::FRandRange(0.35f, 0.6f);
            Puffs.Add(Q);
        }
    }
    else if (bWater && Run > 0.f)
    {
        // Fans of fine drops from every nozzle towards the middle.
        for (DustOwed += 260.f * Dt; DustOwed >= 1.f && Puffs.Num() < 260; DustOwed -= 1.f)
        {
            const float S = FMath::RandBool() ? 1.f : -1.f;
            const V3 P(WashX[FMath::RandHelper(2)], S * WashNozzleY, FMath::Lerp(0.40f, WashTop, float(FMath::RandHelper(6)) / 5.f));
            FTerraYardPuff Q;
            Q.Pos = GetActorTransform().TransformPosition(FVector(P) * 100.0);
            Q.Vel = GetActorTransform().TransformVectorNoScale(FVector(FMath::FRandRange(-260.f, 260.f), -S * FMath::FRandRange(620.f, 820.f), FMath::FRandRange(-90.f, 120.f)));
            Q.Life = FMath::FRandRange(0.35f, 0.75f);
            Q.Size = FMath::FRandRange(3.f, 6.f);
            Q.Alpha = FMath::FRandRange(0.25f, 0.45f);
            Puffs.Add(Q);
        }
    }
    else if (Run > 0.f && Speed > 0.5f)    {
        for (DustOwed += 9.f * Dry * Dt; DustOwed >= 1.f && Puffs.Num() < 40; DustOwed -= 1.f)
        {
            // Two out of three rise from the jaws, the others where the gravel lands.
            const bool bMouth = FMath::FRand() < 0.66f;
            const V3 P = bMouth ? V3(-0.40f + 0.4f * FMath::FRand(), 0.8f * (FMath::FRand() - 0.5f), 2.15f) : V3(4.45f + 0.2f * FMath::FRand(), 0.5f * (FMath::FRand() - 0.5f), 0.35f);
            FTerraYardPuff Q;
            Q.Pos = GetActorTransform().TransformPosition(FVector(P) * 100.0);
            Q.Vel = FVector(0.0, 0.0, bMouth ? 75.0 : 25.0) + FMath::VRand() * 30.0;
            Q.Life = FMath::FRandRange(1.6f, 3.0f);
            Q.Size = FMath::FRandRange(14.f, 24.f);
            Q.Alpha = (bMouth ? 0.16f : 0.12f) * FMath::FRandRange(0.6f, 1.f);
            Puffs.Add(Q);
        }
    }
    DustOwed = FMath::Min(DustOwed, 1.f);
    TArray<FVector> V, N;
    TArray<FVector2D> UV, Age, None;
    TArray<FColor> C;
    TArray<FProcMeshTangent> Tn;
    TArray<int32> I;
    for (int32 K = Puffs.Num() - 1; K >= 0; --K) { Puffs[K].Age += Dt; if (Puffs[K].Age >= Puffs[K].Life) { Puffs.RemoveAtSwap(K); } }
    if (Puffs.Num() == 0) { if (DustMesh->GetNumSections() > 0) { DustMesh->ClearAllMeshSections(); } return; }
    Puffs.Sort([&Eye](const FTerraYardPuff& A, const FTerraYardPuff& B) { return FVector::DistSquared(A.Pos, Eye) > FVector::DistSquared(B.Pos, Eye); });
    for (FTerraYardPuff& Q : Puffs)
    {
        Q.Vel = FMath::VInterpTo(Q.Vel, bWater ? FVector(0.0, 0.0, -260.0) : FVector(45.0, 22.0, 14.0), Dt, bWater ? 2.2f : 1.6f);
        Q.Pos += Q.Vel * Dt;
        Q.Size += (bWater ? 60.f : 34.f) * Dt;
        const FVector To = (Eye - Q.Pos).GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector), R = FVector::CrossProduct(FVector::UpVector, To).GetSafeNormal(UE_SMALL_NUMBER, FVector::RightVector), U = FVector::CrossProduct(To, R);
        const FColor Tint = (bWater ? FLinearColor(0.78f, 0.84f, 0.88f, 1.f) : FLinearColor(0.42f, 0.36f, 0.28f, 1.f)).ToFColor(false);
        const uint8 A = uint8(255.f * Q.Alpha * FMath::Min(Q.Age * (bWater ? 30.f : 5.f), 1.f) * FMath::Square(1.f - Q.Age / Q.Life));
        const int32 F = V.Num();
        for (int32 K = 0; K < 4; ++K)
        {
            const double X = K & 1, Y = K >> 1;
            V.Add(Q.Pos + R * ((X * 2.0 - 1.0) * Q.Size) + U * ((1.0 - Y * 2.0) * Q.Size));
            N.Add(To);
            UV.Add(FVector2D(X, Y));
            Age.Add(FVector2D(Q.Age / Q.Life, Q.Life));
            C.Add(FColor(Tint.R, Tint.G, Tint.B, A));
            Tn.Add(FProcMeshTangent(R, false));
        }
        I.Append({F, F + 1, F + 3, F, F + 3, F + 2, F, F + 3, F + 1, F, F + 2, F + 3});
    }
    DustMesh->CreateMeshSection(0, V, I, N, UV, Age, None, None, C, Tn, false);
}
#undef LOCTEXT_NAMESPACE
