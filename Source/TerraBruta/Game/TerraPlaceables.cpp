#include "Game/TerraPlaceables.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/TerraGameSubsystem.h"
#include "Game/TerraSoil.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"
#include "Terrain/Culvert.h"
#include "TerraWorldSubsystem.h"
#include "UObject/ConstructorHelpers.h"

#define LOCTEXT_NAMESPACE "TerraPlaceables"

namespace TerraPlaceableTune
{
constexpr float BeltSpeed = 1.6f;      // m/s
constexpr float BeltRate = 0.45f;      // loose m3/s scooped at the intake
constexpr float CrushRate = 0.35f;     // loose m3/s
constexpr float PumpRate = 1.5f;       // m3/s
constexpr float PumpRadius = 2.5f;     // m
constexpr float PumpThrow = 25.f;      // m to the outlet
constexpr int32 MostSections = 64;
const FLinearColor Steel(0.12f, 0.13f, 0.14f);
const FLinearColor Yellow(0.75f, 0.45f, 0.02f);
const FLinearColor Rubber(0.015f, 0.015f, 0.015f);
const FLinearColor Spoil(0.12f, 0.07f, 0.035f);
}

ATerraPlaceable::ATerraPlaceable()
{
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> MaterialAsset(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Cube = CubeAsset.Object;
    Cylinder = CylinderAsset.Object;
    BaseMaterial = MaterialAsset.Object;
}

UStaticMeshComponent* ATerraPlaceable::AddBox(const FVector& Centre, const FVector& SizeCm, const FRotator& Rot,
                                              const FLinearColor& Color, UStaticMesh* Mesh)
{
    UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
    C->SetupAttachment(Root);
    C->SetStaticMesh(Mesh ? Mesh : Cube.Get());
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetRelativeLocationAndRotation(Centre, Rot);
    C->SetRelativeScale3D(SizeCm / 100.0);   // engine shapes are 100 cm
    C->RegisterComponent();
    if (BaseMaterial)
    {
        if (UMaterialInstanceDynamic* M = C->CreateDynamicMaterialInstance(0, BaseMaterial))
        {
            M->SetVectorParameterValue(TEXT("Color"), Color);
            Materials.Add(M);
        }
    }
    Meshes.Add(C);
    return C;
}

void ATerraPlaceable::Build(ETerraPlaceable InType, bool bAsGhost)
{
    using namespace TerraPlaceableTune;
    for (UStaticMeshComponent* C : Meshes) { if (C) { C->DestroyComponent(); } }
    for (UInstancedStaticMeshComponent* C : Many) { if (C) { C->DestroyComponent(); } }
    if (DustMesh) { DustMesh->DestroyComponent(); DustMesh = nullptr; }
    Meshes.Reset(); Cleats.Reset(); Lumps.Reset(); Materials.Reset(); Many.Reset(); Loose.Reset(); Puffs.Reset();
    GhostMaterial = nullptr;
    DropSolid();
    Type = InType;
    bGhost = bAsGhost;

    if (Type == ETerraPlaceable::Conveyor)
    {
        const float LenCm = BeltLength * 100.f, RiseCm = BeltRise * 100.f;
        const float Pitch = FMath::RadiansToDegrees(FMath::Atan2(RiseCm, LenCm));
        const float Slant = FMath::Sqrt(LenCm * LenCm + RiseCm * RiseCm);
        const FRotator R(Pitch, 0.f, 0.f);
        const FVector Mid(LenCm * 0.5f, 0.f, 40.f + RiseCm * 0.5f);
        AddBox(Mid, FVector(Slant, 90.f, 8.f), R, Rubber);
        for (float Side : {-52.f, 52.f}) { AddBox(Mid + FVector(0.f, Side, 6.f), FVector(Slant, 8.f, 22.f), R, Yellow); }
        for (int32 I = 0; I <= 2; ++I)
        {
            const float T = I * 0.5f;
            const float Z = 40.f + RiseCm * T;
            for (float Side : {-48.f, 48.f}) { AddBox(FVector(LenCm * T, Side, Z * 0.5f), FVector(10.f, 10.f, Z), FRotator::ZeroRotator, Steel); }
            AddBox(FVector(LenCm * T, 0.f, Z - 8.f), FVector(30.f, 100.f, 30.f), FRotator(0.f, 0.f, 90.f), Steel, Cylinder);
        }
        for (int32 I = 0; I < 16; ++I) { Cleats.Add(AddBox(Mid, FVector(6.f, 88.f, 5.f), R, Steel)); }
        for (int32 I = 0; I < 10; ++I)
        {
            UStaticMeshComponent* L = AddBox(Mid, FVector(40.f), R, Spoil);
            L->SetVisibility(false);
            Lumps.Add(L);
        }
        Animate(0.f);
    }
    else if (Type == ETerraPlaceable::Crusher)
    {
        BuildCrusher();
    }
    else if (Type == ETerraPlaceable::Pump)
    {
        AddBox(FVector(0, 0, 45), FVector(120, 80, 60), FRotator::ZeroRotator, Yellow);
        AddBox(FVector(0, 0, 10), FVector(140, 100, 14), FRotator::ZeroRotator, Steel);
        AddBox(FVector(140, 0, 45), FVector(22, 22, 200), FRotator(90, 0, 0), Rubber, Cylinder); // outlet hose
        Cleats.Add(AddBox(FVector(0, 46, 55), FVector(50, 50, 12), FRotator(0, 0, 90), Steel, Cylinder));
        Cleats.Add(AddBox(FVector(0, 54, 55), FVector(44, 8, 4), FRotator(0, 0, 90), Rubber));
    }
    else if (Type == ETerraPlaceable::Culvert)
    {
        SetPipe(1);
    }
    else if (Type == ETerraPlaceable::Washer)
    {
        BuildWasher();
    }
    else
    {
        AddBox(FVector(0, 0, 60), FVector(8, 8, 120), FRotator::ZeroRotator, Yellow);
        AddBox(FVector(0, 0, 122), FVector(14, 14, 10), FRotator::ZeroRotator, FLinearColor(0.8f, 0.05f, 0.02f));
    }
}

void ATerraPlaceable::SetGhostValid(bool bValid)
{
    const FLinearColor Color = bValid ? FLinearColor(0.05f, 0.7f, 0.1f) : FLinearColor(0.8f, 0.05f, 0.02f);
    for (UMaterialInstanceDynamic* M : Materials) { if (M) { M->SetVectorParameterValue(TEXT("Color"), Color); } }
}

FVector ATerraPlaceable::IntakePoint() const
{
    const float BackCm = Type == ETerraPlaceable::Crusher ? -340.f : 0.f;
    return GetActorTransform().TransformPosition(FVector(BackCm, 0.f, 0.f));
}

FVector ATerraPlaceable::OutputPoint() const
{
    FVector Local = FVector::ZeroVector;
    if (Type == ETerraPlaceable::Conveyor) { Local = FVector(BeltLength * 100.f + 30.f, 0.f, BeltRise * 100.f); }
    else if (Type == ETerraPlaceable::Crusher) { Local = FVector(440.f, 0.f, 40.f); }
    else if (Type == ETerraPlaceable::Pump) { Local = FVector(TerraPlaceableTune::PumpThrow * 100.f, 0.f, 0.f); }
    else if (Type == ETerraPlaceable::Culvert) { Local = FVector(Sections * TerraYard::PipeSection * 100.f, 0.f, 0.f); }
    return GetActorTransform().TransformPosition(Local);
}

float ATerraPlaceable::FootprintRadius() const
{
    switch (Type)
    {
    case ETerraPlaceable::Conveyor: return 1.0f;   // around the intake, so belts can be chained
    case ETerraPlaceable::Crusher: return 3.0f;
    case ETerraPlaceable::Pump: return 1.0f;
    case ETerraPlaceable::Culvert: return 0.9f;
    case ETerraPlaceable::Washer: return 6.0f;
    default: return 0.2f;
    }
}

bool ATerraPlaceable::Accept(const terra::SoilLoad& Load)
{
    if (bGhost) { return false; }
    if (Type == ETerraPlaceable::Conveyor)
    {
        if (Parcels.Num() > 0 && Parcels.Last().Dist < 0.6f) { TerraSoil::Merge(Parcels.Last().Load, Load); }
        else { FTerraParcel P; P.Load = Load; Parcels.Add(P); }
        return true;
    }
    if (Type == ETerraPlaceable::Crusher) { TerraSoil::Merge(Hopper, Load); return true; }
    return false;
}

void ATerraPlaceable::Scoop(float Dt)
{
    UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const FVector In = IntakePoint();
    const FVector Fwd = GetActorForwardVector();
    const FVector Side = GetActorRightVector() * 60.f;
    const FVector Lift(0.f, 0.f, 8.f);   // only material above the installation level is taken
    terra::EdgeStroke S;
    S.prevA = TerraUnits::ToCore(In - Fwd * 30.f - Side + Lift);
    S.prevB = TerraUnits::ToCore(In - Fwd * 30.f + Side + Lift);
    S.currA = TerraUnits::ToCore(In + Fwd * 10.f - Side + Lift);
    S.currB = TerraUnits::ToCore(In + Fwd * 10.f + Side + Lift);
    S.facing = TerraUnits::DirToCore(Fwd);
    S.faceHeight = 0.6f;
    S.capacity = TerraPlaceableTune::BeltRate * Dt;
    const terra::EdgeResult R = World->Terrain().CutEdge(S);
    if (R.picked.Total() > 0.f) { Accept(R.picked); }
}

void ATerraPlaceable::Operate(float Dt)
{
    using namespace TerraPlaceableTune;
    UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    if (bGhost || !World || !World->IsRunning() || !Game) { return; }

    if (Type == ETerraPlaceable::Washer) { Wash(Dt); return; }
    WorkTimer += Dt;
    const bool bWork = WorkTimer >= 0.25f;
    const float Step = WorkTimer;
    if (bWork) { WorkTimer = 0.f; }

    if (Type == ETerraPlaceable::Conveyor)
    {
        const float Slant = FMath::Sqrt(BeltLength * BeltLength + BeltRise * BeltRise);
        for (int32 I = Parcels.Num() - 1; I >= 0; --I)
        {
            Parcels[I].Dist += BeltSpeed * Dt;
            if (Parcels[I].Dist >= Slant)
            {
                const terra::SoilLoad Out = Parcels[I].Load;
                Parcels.RemoveAt(I);
                Game->RouteDischarge(OutputPoint(), Out, this);
            }
        }
        if (bWork) { Scoop(Step); }
    }
    else if (Type == ETerraPlaceable::Crusher)
    {
        if (bWork) { Scoop(Step); }
        if (Hopper.Total() > 0.f)
        {
            FeedMix = Hopper;
            Run = 1.5f;
            terra::SoilLoad Part = TerraSoil::Split(Hopper, CrushRate * Dt);
            const int32 Gravel = static_cast<int32>(terra::ESoil::Gravel);
            float Crushed = Part.volume[Gravel];
            for (int32 S = static_cast<int32>(terra::ESoil::CoalOre); S <= static_cast<int32>(terra::ESoil::GoldOre); ++S) { Crushed += Part.volume[S]; }
            for (const terra::ESoil Kind : {terra::ESoil::Bedrock, terra::ESoil::Rubble})
            {
                const int32 Rock = static_cast<int32>(Kind);
                if (Part.volume[Rock] <= 0.f) { continue; }
                const terra::SoilProps Pr = terra::GetSoilProps(Kind, 0.f);
                const terra::SoilProps Pg = terra::GetSoilProps(terra::ESoil::Gravel, 0.f);
                // Same mass, new loose volume.
                const float Out = Part.volume[Rock] * (Pr.density / Pr.swell) / (Pg.density / Pg.swell);
                Part.volume[Rock] = 0.f;
                Part.volume[Gravel] += Out;
                Crushed += Out;
            }
            Game->CountCrushed(Crushed);
            OutMix = Part;
            TerraSoil::Merge(Pending, Part);
        }
        if (Pending.Total() >= 0.15f || (Hopper.Total() <= 0.f && Pending.Total() > 0.f))
        {
            const terra::SoilLoad Out = Pending;
            Pending = terra::SoilLoad();
            Game->RouteDischarge(OutputPoint(), Out, this);
        }
    }
    else if (Type == ETerraPlaceable::Pump && bWork)
    {
        terra::ITerrain& T = World->Terrain();
        const terra::Vec3 In = TerraUnits::ToCore(IntakePoint());
        auto Water = [&T, &In]()
        {
            const float Cell = T.CellSize();
            double V = 0.0;
            for (float Y = -PumpRadius; Y <= PumpRadius; Y += Cell)
            {
                for (float X = -PumpRadius; X <= PumpRadius; X += Cell)
                {
                    if (X * X + Y * Y <= PumpRadius * PumpRadius) { V += T.Sample(In.x + X, In.y + Y).waterDepth * Cell * Cell; }
                }
            }
            return V;
        };
        const double Before = Water();
        if (Before > 0.001)
        {
            T.AddWater(In, PumpRadius, -FMath::Min(PumpRate * Step, float(Before)));
            // Only what really left the intake reappears at the outlet.
            const double Removed = Before - Water();
            if (Removed > 0.0) { T.AddWater(TerraUnits::ToCore(OutputPoint()), 3.f, float(Removed)); }
        }
    }
    else if (Type == ETerraPlaceable::Culvert && bWork)
    {
        terra::Culvert Pipe;
        Pipe.a = TerraUnits::ToCore(IntakePoint());
        Pipe.b = TerraUnits::ToCore(OutputPoint());
        Pipe.diameter = 2.f * TerraYard::PipeInner;
        const terra::CulvertFlow F = terra::RunCulvert(World->Terrain(), Pipe, Step);
        const float Open = FMath::Min(F.openA, F.openB);
        if (Open < 0.05f && !bChoked) { Game->Notify(LOCTEXT("PipeChoked", "Uma ponta do tubo está tapada com terra: destapa-a para a água passar."), true); }
        bChoked = Open < (bChoked ? 0.3f : 0.05f);
    }
    Animate(Dt);
}

void ATerraPlaceable::Animate(float Dt)
{
    using namespace TerraPlaceableTune;
    if (Type == ETerraPlaceable::Crusher) { MoveCrusher(Dt); return; }
    BeltPhase += Dt;
    if (Type == ETerraPlaceable::Conveyor)
    {
        const FVector Start(0.f, 0.f, 47.f);
        const FVector End(BeltLength * 100.f, 0.f, BeltRise * 100.f + 47.f);
        const float Slant = FMath::Sqrt(BeltLength * BeltLength + BeltRise * BeltRise);
        for (int32 I = 0; I < Cleats.Num(); ++I)
        {
            const float T = FMath::Frac(BeltPhase * BeltSpeed / Slant + float(I) / Cleats.Num());
            Cleats[I]->SetRelativeLocation(FMath::Lerp(Start, End, T));
        }
        for (int32 I = 0; I < Lumps.Num(); ++I)
        {
            const bool bShow = Parcels.IsValidIndex(I) && !bGhost;
            Lumps[I]->SetVisibility(bShow);
            if (bShow)
            {
                Lumps[I]->SetRelativeLocation(FMath::Lerp(Start, End, FMath::Clamp(Parcels[I].Dist / Slant, 0.f, 1.f)) + FVector(0, 0, 10));
                const float Size = FMath::Clamp(FMath::Pow(Parcels[I].Load.Total(), 1.f / 3.f), 0.15f, 0.7f);
                Lumps[I]->SetRelativeScale3D(FVector(Size, Size, Size * 0.6f));
            }
        }
    }
    else if (Cleats.Num() > 1 && Type == ETerraPlaceable::Pump)
    {
        const FQuat Spin = FQuat(FVector::RightVector, Dt * 9.f);
        Cleats[1]->AddRelativeRotation(Spin);
    }
}

void ATerraPlaceable::Flush()
{
    UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!World || !World->IsRunning()) { return; }
    terra::SoilLoad All = Hopper;
    TerraSoil::Merge(All, Pending);
    for (const FTerraParcel& P : Parcels) { TerraSoil::Merge(All, P.Load); }
    if (All.Total() > 0.f) { World->Terrain().Deposit(TerraUnits::ToCore(IntakePoint()), 1.2f, All); }
    Parcels.Reset();
    Hopper = terra::SoilLoad();
    Pending = terra::SoilLoad();
}

void ATerraPlaceable::SerializeContents(FArchive& Ar)
{
    if (Type == ETerraPlaceable::Culvert) // holds nothing but its length
    {
        int32 Long = Sections;
        Ar << Long;
        if (Ar.IsLoading()) { SetPipe(FMath::Clamp(Long, 1, TerraPlaceableTune::MostSections)); }
        return;
    }
    TerraSoil::Serialize(Ar, Hopper);
    TerraSoil::Serialize(Ar, Pending);
    int32 Num = Parcels.Num();
    Ar << Num;
    if (Ar.IsLoading()) { Parcels.SetNum(FMath::Clamp(Num, 0, 4096)); }
    for (FTerraParcel& P : Parcels) { TerraSoil::Serialize(Ar, P.Load); Ar << P.Dist; }
}

#undef LOCTEXT_NAMESPACE
