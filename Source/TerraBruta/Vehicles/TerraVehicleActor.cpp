#include "Vehicles/TerraVehicleActor.h"

#include "Camera/CameraComponent.h"
#include "Character/TerraCharacter.h"
#include "Character/TerraHumanComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundWaveProcedural.h"
#include "Terrain/TerrainView.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraUiSettings.h"
#include "Vehicle/VehicleLoad.h"
#include "Vehicles/TerraVehicleMeshes.h"
#include "Vehicles/TerraBikeShapes.h"
#include "Vehicles/TerraVehicleParts.h"
#include "Vehicles/TerraVehicleSound.h"

using terra::EPart;

namespace TerraVeh
{
constexpr int32 SoilMat = TerraMatCount;     // extra material slots after the mesh kit ones
constexpr int32 SmokeMat = TerraMatCount + 1;

// Our own paint for each make, in one warm palette. Deliberately not the colours of the real makers the names play with.
static FLinearColor MakePaint(ETerraVehicle Type)
{
    switch (Type)
    {
    case ETerraVehicle::Dozer: return FLinearColor(0.34f, 0.022f, 0.022f);          // cherry red
    case ETerraVehicle::WheelLoader: return FLinearColor(0.025f, 0.24f, 0.24f);     // petrol
    case ETerraVehicle::Excavator: return FLinearColor(0.80f, 0.20f, 0.025f);       // tangerine
    case ETerraVehicle::ArticulatedTruck: return FLinearColor(0.78f, 0.38f, 0.02f); // construction amber
    case ETerraVehicle::Compactor: return FLinearColor(0.07f, 0.22f, 0.46f);        // sky blue
    case ETerraVehicle::DirtBike: return FLinearColor(0.105f, 0.018f, 0.30f);         // violet
    default: return FLinearColor(0.055f, 0.17f, 0.07f);                             // forest green
    }
}

// Same soils and the same drying as terrain and grains (Tools/Editor/palette.py), so soil keeps its colour from cut to bed.
static FLinearColor SoilColor(terra::ESoil Soil)
{
    switch (Soil)
    {
    case terra::ESoil::Topsoil: return FLinearColor(0.072f, 0.042f, 0.024f);
    case terra::ESoil::Sand: return FLinearColor(0.195f, 0.132f, 0.080f);
    case terra::ESoil::Clay: return FLinearColor(0.150f, 0.090f, 0.058f);
    case terra::ESoil::Gravel: return FLinearColor(0.240f, 0.200f, 0.155f);
    case terra::ESoil::Mud: return FLinearColor(0.070f, 0.042f, 0.024f);
    case terra::ESoil::CoalOre: return FLinearColor(0.030f, 0.028f, 0.028f);
    case terra::ESoil::IronOre: return FLinearColor(0.280f, 0.100f, 0.050f);
    case terra::ESoil::CopperOre: return FLinearColor(0.140f, 0.230f, 0.180f);
    case terra::ESoil::GoldOre: return FLinearColor(0.340f, 0.270f, 0.160f);
    default: return FLinearColor(0.24f, 0.21f, 0.18f);
    }
}
}

ATerraVehicleActor::ATerraVehicleActor()
{
    PrimaryActorTick.bCanEverTick = true;
    AutoPossessAI = EAutoPossessAI::Disabled;
    Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Root);
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(Root);
    Camera->SetUsingAbsoluteLocation(true);
    Camera->SetUsingAbsoluteRotation(true);
    Camera->bUsePawnControlRotation = false;
}

void ATerraVehicleActor::BeginPlay()
{
    Super::BeginPlay();
    Model = &TerraVehicleModel(VehicleType);
    CamDistance = CamArm = Model->Orbit;
    BuildVisuals();
    UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!World || !World->IsRunning())
    {
        UE_LOG(LogTerra, Warning, TEXT("Vehicle spawned without a running simulation; it stays static."));
        return;
    }
    Machine = terra::CreateVehicle(static_cast<terra::EVehicle>(VehicleType), World->Sim(), TerraUnits::ToCore(GetActorLocation()),
                                   FMath::DegreesToRadians(float(GetActorRotation().Yaw)));
    World->RegisterVehicle(this);
    SimHandle = World->OnSimulated.AddUObject(this, &ATerraVehicleActor::OnSimulated);
    CamHeading = float(GetActorRotation().Yaw);
    UpdateParts();
    UpdateRams();
    UpdateLevers(0.f);
}

void ATerraVehicleActor::ReleaseSimulation()
{
    if (UTerraWorldSubsystem* World = GetWorld() ? GetWorld()->GetSubsystem<UTerraWorldSubsystem>() : nullptr) { World->OnSimulated.Remove(SimHandle); }
    SimHandle.Reset();
    Machine.reset();
}

void ATerraVehicleActor::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Reason == EEndPlayReason::Destroyed && DriverCharacter) { Exit(); }
    if (Audio) { Audio->Stop(); }
    ReleaseSimulation();
    if (UTerraWorldSubsystem* World = GetWorld() ? GetWorld()->GetSubsystem<UTerraWorldSubsystem>() : nullptr) { World->UnregisterVehicle(this); }
    Super::EndPlay(Reason);
}

APawn* ATerraVehicleActor::Driver() const { return IsValid(DriverCharacter) ? DriverCharacter.Get() : nullptr; }

bool ATerraVehicleActor::Enter(ATerraCharacter* Who)
{
    if (!Machine || !IsValid(Who) || Driver() || VehicleType == ETerraVehicle::Trailer) { return false; }
    AController* C = Who->GetController();
    if (!C) { return false; }
    DriverCharacter = Who;
    CamHeading = float(GetActorRotation().Yaw);
    CamYaw = 0.f;
    C->Possess(this);
    Who->SetSeated(this);
    return true;
}

void ATerraVehicleActor::Exit()
{
    ATerraCharacter* Who = DriverCharacter;
    DriverCharacter = nullptr;
    ClearInput();
    Given = terra::VehicleInput();
    if (Machine) { Machine->SetInput(terra::VehicleInput()); }
    if (!IsValid(Who)) { return; }
    AController* C = GetController();
    Who->SetSeated(nullptr);
    if (C) { C->Possess(Who); }
}

bool ATerraVehicleActor::Roof(FTransform& Frame, FBox& Room) const
{
    const int32 I = Model && Model->Roof.IsValid ? PartIndex(Model->RoofPart, 0) : INDEX_NONE;
    if (!PartMeshes.IsValidIndex(I) || !PartMeshes[I]) { return false; }
    Frame = PartMeshes[I]->GetComponentTransform();
    Room = FBox(FVector(Model->Roof.Min) * 100.0, FVector(Model->Roof.Max) * 100.0);
    return true;
}

FTransform ATerraVehicleActor::SeatTransform() const
{
    if (!Machine) { return GetActorTransform(); }
    FQuat Turn = FQuat::Identity;
    if (VehicleType == ETerraVehicle::Excavator)
    {
        for (const terra::PartPose& P : Machine->Parts()) { if (P.part == EPart::Cab) { Turn = TerraUnits::ToUE(P.local.rot); } }
    }
    return FTransform(Turn, TerraUnits::ToUE(Machine->SeatLocal())) * GetActorTransform();
}

void ATerraVehicleActor::UpdateLevers(float Dt)
{
    const terra::VehicleInput& G = Given;
    const float Speed = Machine ? Machine->Telemetry().speed : 0.f;
    const bool bAgainst = G.throttle * Speed < -0.1f; // the other direction brakes first
    const float Want[GiveCount] = { 0.f, G.throttle, bAgainst ? 0.f : FMath::Abs(G.throttle), FMath::Max(G.brake, bAgainst ? FMath::Abs(G.throttle) : 0.f), G.steer,
                                    G.hydraulic[0], G.hydraulic[1], G.hydraulic[2], G.hydraulic[3], FMath::Clamp(G.throttle + G.steer, -1.f, 1.f), FMath::Clamp(G.throttle - G.steer, -1.f, 1.f), DoorHeld };
    DoorHeld = 0.f;
    for (int32 I = 0; I < GiveCount; ++I) { Hold[I] += (Want[I] - Hold[I]) * (1.f - FMath::Exp(-9.f * Dt)); }
    for (int32 I = 0; I < LeverMeshes.Num(); ++I)
    {
        const FTerraLever& L = *Model->Levers[I];
        FQuat Turn = FQuat::Identity;
        for (const FTerraLever::FTurn& T : L.Turns) { Turn = Turn * FQuat(FVector(T.Axis), FMath::DegreesToRadians(double(T.Angle * Hold[int32(T.Give)]))); }
        const int32 F = PartIndex(L.Frame, 0);
        const FTransform Base = PartMeshes.IsValidIndex(F) ? PartMeshes[F]->GetRelativeTransform() : FTransform::Identity;
        LeverMeshes[I]->SetRelativeTransform(FTransform(FQuat(L.Rest.Quaternion()) * Turn, FVector(L.Pivot) * 100.0) * Base);
    }
}

FTransform ATerraVehicleActor::LeverPose(int32 Index) const { return LeverMeshes.IsValidIndex(Index) ? LeverMeshes[Index]->GetComponentTransform() : GetActorTransform(); }

float ATerraVehicleActor::LeverTurn(int32 Index) const
{
    if (!LeverMeshes.IsValidIndex(Index)) { return -1.f; }
    const FTerraLever& L = *Model->Levers[Index];
    const int32 F = PartIndex(L.Frame, 0);
    const FQuat Base = PartMeshes.IsValidIndex(F) ? PartMeshes[F]->GetComponentQuat() : GetActorQuat();
    return float(FMath::RadiansToDegrees((Base * FQuat(L.Rest.Quaternion())).AngularDistance(LeverMeshes[Index]->GetComponentQuat())));
}

void ATerraVehicleActor::Touch(FTerraSeatTouch (&Hands)[2], FTerraSeatTouch (&Feet)[2]) const
{
    if (!Model || PartMeshes.Num() == 0) { return; }
    const FTransform Seat = SeatTransform();
    auto Place = [&](const FTerraGrip& G, FTerraSeatTouch& Out)
    {
        Out.bUsed = G.bUsed;
        if (!G.bUsed) { return; }
        const int32 F = PartIndex(Model->Levers.IsValidIndex(G.Lever) ? Model->Levers[G.Lever]->Frame : G.Frame, 0);
        FTransform At = PartMeshes.IsValidIndex(F) ? PartMeshes[F]->GetComponentTransform() : GetActorTransform();
        FQuat Turn = At.GetRotation();
        if (LeverMeshes.IsValidIndex(G.Lever))
        {
            const FQuat Rest = Turn * FQuat(Model->Levers[G.Lever]->Rest.Quaternion());
            At = LeverMeshes[G.Lever]->GetComponentTransform();
            Turn = FQuat::Slerp(Rest, At.GetRotation(), G.Follow);
        }
        Out.Pos = FVector3f(Seat.InverseTransformPosition(At.TransformPosition(FVector(G.Pos) * 100.0)) * 0.01);
        Out.Along = FVector3f(Seat.InverseTransformVectorNoScale(Turn.RotateVector(FVector(G.Along)))).GetSafeNormal();
        Out.Palm = FVector3f(Seat.InverseTransformVectorNoScale(Turn.RotateVector(FVector(G.Palm)))).GetSafeNormal();
    };
    for (int32 I = 0; I < 2; ++I) { Place(Model->Hands[I], Hands[I]); Place(Model->Feet[I], Feet[I]); }
}

void ATerraVehicleActor::BoardingPoints(TArray<FVector>& Steps, TArray<FVector>& Holds) const
{
    Steps.Reset();
    Holds.Reset();
    if (!Model) { return; }
    const auto Place = [&](const TArray<FTerraVehicleModel::FWay>& From, TArray<FVector>& To)
    {
        for (const FTerraVehicleModel::FWay& W : From)
        {
            const int32 F = PartIndex(W.Frame, 0);
            To.Add((PartMeshes.IsValidIndex(F) ? PartMeshes[F]->GetComponentTransform() : GetActorTransform()).TransformPosition(FVector(W.Pos) * 100.0));
        }
    };
    Place(Model->Steps, Steps);
    Place(Model->Holds, Holds);
}

void ATerraVehicleActor::MeasureHold(float (&Cm)[4]) const
{
    const UTerraHumanComponent* Human = Driver() ? Driver()->FindComponentByClass<UTerraHumanComponent>() : nullptr;
    for (int32 I = 0; I < 4; ++I)
    {
        Cm[I] = -1.f;
        const FTerraGrip& G = I < 2 ? Model->Hands[I] : Model->Feet[I - 2];
        FVector Has;
        if (!G.bUsed || !Human || !Human->HoldPoint(I, Has)) { continue; }
        const int32 F = PartIndex(G.Frame, 0);
        const USceneComponent* On = LeverMeshes.IsValidIndex(G.Lever) ? LeverMeshes[G.Lever] : PartMeshes.IsValidIndex(F) ? PartMeshes[F] : nullptr;
        if (On) { Cm[I] = float(FVector::Dist(Has, On->GetComponentTransform().TransformPosition(FVector(G.Pos) * 100.0))); }
    }
}

void ATerraVehicleActor::SetPaint(const FLinearColor& Color)
{
    PaintColor = Color;
    if (Materials.IsValidIndex(0) && Materials[0])
    {
        Materials[0]->SetVectorParameterValue(TEXT("Paint"), Color);
        Materials[0]->SetVectorParameterValue(TEXT("Color"), Color); // engine fallback material
    }
}

// ---- building ----

UProceduralMeshComponent* ATerraVehicleActor::NewMesh(USceneComponent* Parent)
{
    UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this);
    M->SetupAttachment(Parent);
    M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    M->SetGenerateOverlapEvents(false);
    M->SetCanEverAffectNavigation(false);
    M->RegisterComponent();
    AddInstanceComponent(M);
    return M;
}

int32 ATerraVehicleActor::PartIndex(EPart Part, int32 Index) const
{
    for (int32 I = 0; I < Model->Parts.Num(); ++I) { if (Model->Parts[I]->Part == Part && Model->Parts[I]->Index == Index) { return I; } }
    return INDEX_NONE;
}

void ATerraVehicleActor::BuildVisuals()
{
    UTerraVehicleMeshes* Shared = GetWorld()->GetSubsystem<UTerraVehicleMeshes>();
    if (!Shared) { return; }
    for (int32 I = 0; I <= TerraVeh::SmokeMat; ++I)
    {
        UMaterialInterface* Base = Model->bMoto ? Shared->MotoMaterial(I) : Shared->Material(I);
        UMaterialInstanceDynamic* Mid = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
        if (Mid && I < TerraMatCount)
        {
            // Only seen when the real material is missing.
            static const FLinearColor Plain[TerraMatCount] = { FLinearColor(0.85f, 0.42f, 0.03f), FLinearColor(0.03f, 0.03f, 0.035f), FLinearColor(0.13f, 0.125f, 0.12f), FLinearColor(0.015f, 0.015f, 0.016f),
                                                               FLinearColor(0.05f, 0.08f, 0.09f), FLinearColor(0.6f, 0.6f, 0.6f), FLinearColor(0.04f, 0.04f, 0.045f), FLinearColor(0.9f, 0.9f, 0.85f), FLinearColor(0.35f, 0.01f, 0.01f), FLinearColor(0.72f, 0.66f, 0.54f), FLinearColor(0.17f, 0.095f, 0.05f) };
            Mid->SetVectorParameterValue(TEXT("Color"), Plain[I]);
        }
        Materials.Add(Mid);
    }
    SetPaint(PaintColor.A > 0.f ? PaintColor : TerraVeh::MakePaint(VehicleType));
    auto Dress = [this](UStaticMesh* Mesh, TArray<TObjectPtr<UStaticMeshComponent>>& List)
    {
        UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(this);
        M->SetupAttachment(Root);
        M->SetMobility(EComponentMobility::Movable);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetGenerateOverlapEvents(false);
        M->SetCanEverAffectNavigation(false);
        M->SetStaticMesh(Mesh);
        for (int32 I = 0; I < Mesh->GetStaticMaterials().Num(); ++I) { M->SetMaterial(I, Materials[UTerraVehicleMeshes::SlotOf(*Mesh, I)]); }
        M->RegisterComponent();
        AddInstanceComponent(M);
        List.Add(M);
    };
    const FTerraVehicleMeshSet& Set = Shared->Meshes(VehicleType);
    for (UStaticMesh* Mesh : Set.Parts) { Dress(Mesh, PartMeshes); }
    for (UStaticMesh* Mesh : Set.Rams) { Dress(Mesh, RamMeshes); }
    for (UStaticMesh* Mesh : Set.Levers) { Dress(Mesh, LeverMeshes); }
    if (Model->Track.bUsed || Model->bMoto)
    {
        for (int32 I = 0; I < (Model->bMoto ? 1 : 2) * Set.Shoes.Num(); ++I) // filled by the first update
        {
            UStaticMesh* Shoe = Set.Shoes[I % Set.Shoes.Num()];
            UInstancedStaticMeshComponent* M = NewObject<UInstancedStaticMeshComponent>(this);
            M->SetupAttachment(Root);
            M->SetMobility(EComponentMobility::Movable);
            M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            M->bDisableCollision = true;
            M->SetGenerateOverlapEvents(false);
            M->SetCanEverAffectNavigation(false);
            M->SetStaticMesh(Shoe);
            for (int32 S = 0; S < Shoe->GetStaticMaterials().Num(); ++S) { M->SetMaterial(S, Materials[UTerraVehicleMeshes::SlotOf(*Shoe, S)]); }
            M->RegisterComponent();
            AddInstanceComponent(M);
            TrackMeshes.Add(M);
        }
    }
    for (const FTerraLamp& L : Model->Lamps)
    {
        const int32 P = PartIndex(L.Part, 0);
        USpotLightComponent* Light = NewObject<USpotLightComponent>(this);
        Light->SetupAttachment(PartMeshes.IsValidIndex(P) ? static_cast<USceneComponent*>(PartMeshes[P]) : Root.Get());
        Light->SetRelativeLocationAndRotation(FVector(L.Pos) * 100.0 + FVector(12.0, 0.0, 0.0), FRotator(L.Pitch, L.Yaw, 0.f));
        Light->SetMobility(EComponentMobility::Movable);
        // Not the inverse square: with it a blade 3 m away gets ten times the light of the ground at 10 m and burns out.
        // This law keeps 80 % at 10 m, 40 % at 20 m, 10 % at 30 m. The beam also dims from its middle to its edge.
        Light->bUseInverseSquaredFalloff = false;
        Light->LightFalloffExponent = 8.f;
        Light->Intensity = L.Power;
        Light->InnerConeAngle = 2.f;
        Light->OuterConeAngle = L.Cone;
        Light->AttenuationRadius = 6000.f;
        Light->SourceRadius = 6.f;
        Light->VolumetricScatteringIntensity = 0.15f;
        Light->bUseTemperature = true;
        Light->Temperature = 5200.f;
        Light->SetVisibility(false);
        Light->RegisterComponent();
        AddInstanceComponent(Light);
        Lights.Add(Light);
    }
    const int32 Tool = PartIndex(EPart::Bed, 0) != INDEX_NONE ? PartIndex(EPart::Bed, 0) : PartIndex(EPart::Bucket, 0);
    if (Tool != INDEX_NONE) { LoadMesh = NewMesh(PartMeshes[Tool]); }
    if (!Model->Exhaust.IsZero())
    {
        if (Materials[TerraVeh::SmokeMat])
        {
            SmokeMesh = NewMesh(Root);
            SmokeMesh->SetUsingAbsoluteLocation(true);
            SmokeMesh->SetUsingAbsoluteRotation(true);
            SmokeMesh->SetWorldTransform(FTransform::Identity);
            SmokeMesh->SetCastShadow(false);
        }
        Sound = NewObject<UTerraVehicleSound>(this);
        Sound->Setup(VehicleType);
        Audio = NewObject<UAudioComponent>(this);
        Audio->SetupAttachment(Root);
        Audio->bAutoActivate = false;
    Audio->bIsUISound = true; // the engine cuts a paused voice without a fade; TerraSoundscape fades it instead
        Audio->bOverrideAttenuation = true;
        Audio->AttenuationOverrides.bAttenuate = true;
        Audio->AttenuationOverrides.bSpatialize = true;
        Audio->AttenuationOverrides.AttenuationShapeExtents = FVector(700.0, 0.0, 0.0);
        Audio->AttenuationOverrides.FalloffDistance = 14000.f;
        Audio->SetSound(Sound->Wave);
        Audio->RegisterComponent();
        AddInstanceComponent(Audio);
    }
}

// ---- per frame ----

void ATerraVehicleActor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    // Input goes in before the simulation subsystem ticks. Without a driver the core input is left alone.
    if (Machine && Driver() && GetController()) { ReadInput(DeltaTime); }
}

void ATerraVehicleActor::OnSimulated(float Dt)
{
    if (!Machine) { return; }
    SetActorTransform(TerraUnits::ToUE(Machine->ModelTransform()));
    UpdateParts();
    UpdateRams();
    UpdateLevers(Dt);
    if (Driver()) { DriverCharacter->RideSeat(Dt); } // now that the machine has moved, so that the hands stay on the controls
    UpdateLoad(Dt);
    UpdateSurface(Dt);
    UpdateSmoke(Dt);
    UpdateSound(Dt);
    if (IsLocallyControlled()) { UpdateCamera(Dt); }
    UpdateScreens(Dt);
}

void ATerraVehicleActor::UpdateParts()
{
    for (const terra::PartPose& P : Machine->Parts())
    {
        if (P.part == EPart::TrackLeft || P.part == EPart::TrackRight)
        {
            UpdateTrack(P.part == EPart::TrackLeft ? 0 : 1, P.spin);
            continue;
        }
        const int32 I = PartIndex(P.part, P.index);
        if (!PartMeshes.IsValidIndex(I)) { continue; }
        FTransform T = TerraUnits::ToUE(P.local);
        if (Model->bMoto && P.part == EPart::Wheel && P.index == 1) { ChainSpin = P.spin; }
        if (P.part == EPart::Wheel || P.part == EPart::Drum) { T.SetRotation(T.GetRotation() * FQuat(FVector(0.0, 1.0, 0.0), FMath::Fmod(double(P.spin), 2.0 * UE_DOUBLE_PI))); }
        PartMeshes[I]->SetRelativeTransform(T);
    }
    for (const FTerraLink& L : Model->Links)
    {
        const int32 I = PartIndex(L.Frame, L.Index), F = PartIndex(L.Frame, 0), Wa = PartIndex(EPart::Wheel, L.WheelA), Wb = PartIndex(EPart::Wheel, L.WheelB);
        if (I == INDEX_NONE || F == INDEX_NONE || Wa == INDEX_NONE || Wb == INDEX_NONE) { continue; }
        const FTransform Base = PartMeshes[F]->GetRelativeTransform();
        const FVector A = Base.InverseTransformPosition(PartMeshes[Wa]->GetRelativeLocation()), B = Base.InverseTransformPosition(PartMeshes[Wb]->GetRelativeLocation());
        const FVector Ra = FVector(L.A) * 100.0, Rb = FVector(L.B) * 100.0;
        const FQuat Turn = FQuat::FindBetweenVectors(Rb - Ra, B - A);
        PartMeshes[I]->SetRelativeTransform(FTransform(Turn, 0.5 * (A + B) - Turn.RotateVector(0.5 * (Ra + Rb))) * Base);
    }
    if (Model->bMoto) { UpdateChain(); }
    const int32 Gate = PartIndex(EPart::Bed, 1);
    if (PartMeshes.IsValidIndex(Gate))
    {
        // Latched while the bed is down, then hangs plumb from its top hinge.
        const FTransform Bed = PartMeshes[PartIndex(EPart::Bed, 0)]->GetRelativeTransform();
        const FVector Down = Bed.InverseTransformVectorNoScale(GetActorTransform().InverseTransformVectorNoScale(FVector(0.0, 0.0, -1.0)));
        const double Swing = Bed.GetRotation().Rotator().Pitch > 2.9 ? FMath::Clamp(FMath::Atan2(Down.X, -Down.Z), -1.5, 0.0) : 0.0;
        PartMeshes[Gate]->SetRelativeTransform(FTransform(FQuat(FVector(0.0, 1.0, 0.0), -Swing), FVector(Model->Gate) * 100.0) * Bed);
    }
}

void ATerraVehicleActor::UpdateRams()
{
    for (int32 I = 0; I < Model->Rams.Num(); ++I)
    {
        const FTerraRam& R = Model->Rams[I];
        const int32 Pa = PartIndex(R.PartA, 0), Pb = PartIndex(R.PartB, 0);
        if (Pa == INDEX_NONE || Pb == INDEX_NONE) { continue; }
        const FTransform Ta = PartMeshes[Pa]->GetRelativeTransform();
        const int32 P0 = R.bBase ? PartIndex(R.Base, 0) : Pa;
        if (P0 == INDEX_NONE) { continue; }
        const FVector A = PartMeshes[P0]->GetRelativeTransform().TransformPosition(FVector(R.A) * 100.0);
        FVector B = PartMeshes[Pb]->GetRelativeTransform().TransformPosition(FVector(R.B) * 100.0);
        if (R.Crank > 0.f)
        {
            // Far pin of the rocker: where the circles of the two links meet.
            const FVector Q = Ta.InverseTransformPosition(B) * 0.01;
            const FVector2D P(R.Rocker.X, R.Rocker.Z), E(Q.X, Q.Z), U = (E - P).GetSafeNormal(), N(-U.Y, U.X);
            const double C = R.Crank, L = R.Push, W = FMath::Clamp((E - P).Size(), FMath::Abs(C - L) + 0.001, C + L - 0.001), Along = (C * C - L * L + W * W) / (2.0 * W);
            const FVector2D J = P + U * Along + N * (R.Bend * FMath::Sqrt(FMath::Max(0.0, C * C - Along * Along)));
            auto Place = [&](int32 Index, const FVector2D& From, const FVector2D& To)
            {
                const int32 K = PartIndex(R.LinkPart, Index);
                if (PartMeshes.IsValidIndex(K)) { PartMeshes[K]->SetRelativeTransform(FTransform(FRotator(FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X)), 0.0, 0.0), FVector(From.X, 0.0, From.Y) * 100.0) * Ta); }
            };
            Place(1, P, J);
            Place(2, J, E);
            const FVector2D K = (J - P) / C, End = P + K * R.RamEnd.X + FVector2D(-K.Y, K.X) * R.RamEnd.Y;
            B = Ta.TransformPosition(FVector(End.X, 0.0, End.Y) * 100.0);
        }
        const double Dist = FMath::Max(5.0, FVector::Dist(A, B)), Barrel = R.Barrel * 100.0;
        const FQuat Rot = (R.Style == ETerraRam::Hydraulic ? FRotationMatrix::MakeFromXZ(B - A, Ta.GetUnitAxis(EAxis::Z)) : FRotationMatrix::MakeFromXY(B - A, Ta.GetUnitAxis(EAxis::Y))).ToQuat();
        const double Fit = FMath::Min(1.0, (Dist - R.Radius * 160.0) / Barrel); // never pokes through the far pin
        RamMeshes[I * 3]->SetRelativeTransform(FTransform(Rot, A, FVector(FMath::Max(0.2, Fit), 1.0, 1.0)));
        const double Start = Barrel * FMath::Max(0.2, Fit) * 0.9;
        RamMeshes[I * 3 + 1]->SetRelativeTransform(FTransform(Rot, A + Rot.GetForwardVector() * Start, FVector(FMath::Max(0.01, (Dist - Start - R.Radius * 80.0) / 100.0), 1.0, 1.0)));
        RamMeshes[I * 3 + 2]->SetRelativeTransform(FTransform(Rot, B));
    }
}

// Every shoe is an instance of a shared mesh and keeps its place in the chain, so that only its transform changes.
void ATerraVehicleActor::UpdateTrack(int32 Side, float Travel)
{
    const int32 Kinds = TrackMeshes.Num() / 2;
    if (Kinds == 0) { return; }
    const FTerraTrack& T = Model->Track;
    const float L = T.HalfLength, R = T.Radius, Zc = R + T.Grouser, Arc = UE_PI * R, Round = 4.f * L + 2.f * Arc;
    const int32 Links = FMath::RoundToInt32(Round / T.Pitch);
    const float Step = Round / float(Links), Along = FMath::Fmod(Travel, Round);
    if (FMath::Abs(Along - TrackDrawn[Side]) < 0.0008f) { return; }
    const bool bFirst = TrackDrawn[Side] > 1.e8f;
    // Far away the individual shoes are not visible: keep the last pose.
    if (!bFirst)
    {
        const APlayerController* PC = GetWorld()->GetFirstPlayerController();
        if (PC && PC->PlayerCameraManager && FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) > FMath::Square(9000.0)) { return; }
    }
    TrackDrawn[Side] = Along;

    const double Y = (Side == 0 ? -1.0 : 1.0) * T.Side * 100.0;
    TArray<TArray<FTransform>, TInlineAllocator<8>> Places;
    Places.SetNum(Kinds);
    for (int32 K = 0; K < Links; ++K)
    {
        // Bottom run goes backwards when the machine drives forward, then up round the sprocket and back over the top.
        const float D = FMath::Fmod(float(K) * Step + Along + Round, Round);
        float X, Z, Tx, Tz;
        if (D < 2.f * L) { X = L - D; Z = Zc - R; Tx = -1.f; Tz = 0.f; }
        else if (D < 2.f * L + Arc) { const float A = (D - 2.f * L) / R; X = -L - FMath::Sin(A) * R; Z = Zc - FMath::Cos(A) * R; Tx = -FMath::Cos(A); Tz = FMath::Sin(A); }
        else if (D < 4.f * L + Arc)
        {
            const float U = D - 2.f * L - Arc;
            X = -L + U; Z = Zc + R - 0.03f * FMath::Square(FMath::Sin(UE_PI * U / L)) * 0.7f; Tx = 1.f; Tz = 0.f; // sags between the carrier rollers
        }
        else { const float A = (D - 4.f * L - Arc) / R; X = L + FMath::Sin(A) * R; Z = Zc + FMath::Cos(A) * R; Tx = FMath::Cos(A); Tz = -FMath::Sin(A); }
        // Local X follows the chain, local Z points away from the wheels.
        const FMatrix Turn(FVector(Tx, 0.0, Tz), FVector(0.0, 1.0, 0.0), FVector(-Tz, 0.0, Tx), FVector::ZeroVector);
        Places[K % Kinds].Add(FTransform(FQuat(Turn), FVector(X * 100.0, Y, Z * 100.0)));
    }
    for (int32 K = 0; K < Kinds; ++K)
    {
        UInstancedStaticMeshComponent* M = TrackMeshes[Side * Kinds + K];
        if (bFirst) { M->AddInstances(Places[K], false); }
        else { M->BatchUpdateInstancesTransforms(0, Places[K], false, true); }
    }
}

// Drive chain of the bike: pieces of two pitches along the two arcs and the two runs between the sprockets, moving with the rear wheel.
void ATerraVehicleActor::UpdateChain()
{
    using namespace TerraParts;
    const int32 Wheel = PartIndex(EPart::Wheel, 1);
    if (TrackMeshes.Num() != 1 || !PartMeshes.IsValidIndex(Wheel)) { return; }
    const FVector End = PartMeshes[Wheel]->GetRelativeLocation();
    if (FMath::Abs(ChainSpin - ChainDrawn) < 0.004f && FVector::DistSquared(End, ChainEnd) < 0.01) { return; }
    const bool bFirst = ChainDrawn > 1.e8f;
    if (!bFirst) // too small to see from afar
    {
        const APlayerController* PC = GetWorld()->GetFirstPlayerController();
        if (PC && PC->PlayerCameraManager && FVector::DistSquared(PC->PlayerCameraManager->GetCameraLocation(), GetActorLocation()) > FMath::Square(2500.0)) { return; }
    }
    ChainDrawn = ChainSpin;
    ChainEnd = End;
    const FVector2D A(Moto::Cog.X, Moto::Cog.Z), B(End.X * 0.01, End.Z * 0.01), D = A - B, Ahead = D.GetSafeNormal(), Over(-Ahead.Y, Ahead.X);
    const double L = D.Size(), Rf = Moto::FrontCog, Rr = Moto::RearCog, Tilt = FMath::Asin((Rr - Rf) / L), Run = FMath::Sqrt(L * L - FMath::Square(Rr - Rf));
    const double ArcF = (UE_DOUBLE_PI - 2.0 * Tilt) * Rf, ArcR = (UE_DOUBLE_PI + 2.0 * Tilt) * Rr, Round = 2.0 * Run + ArcF + ArcR;
    const int32 Links = FMath::RoundToInt32(Round / ChainStep);
    const double Step = Round / Links, Along = FMath::Fmod(double(ChainSpin) * Rr, Step);
    const auto Ray = [&](double Angle) { return Ahead * FMath::Cos(Angle) + Over * FMath::Sin(Angle); }; // 0 ahead, a quarter turn up
    const double Lift = 0.5 * UE_DOUBLE_PI + Tilt; // where the runs leave the sprockets
    TArray<FTransform> Places;
    for (int32 K = 0; K < Links; ++K)
    {
        // Over the top to the front, round the small sprocket, back below, round the large one.
        double S = FMath::Fmod(K * Step + Along + Round, Round);
        FVector2D P, Out;
        if (S < Run) { Out = Ray(Lift); P = FMath::Lerp(B + Out * Rr, A + Out * Rf, S / Run) - Over * (0.006 * FMath::Sin(UE_DOUBLE_PI * S / Run)); }
        else if ((S -= Run) < ArcF) { Out = Ray(Lift - S / Rf); P = A + Out * Rf; }
        else if ((S -= ArcF) < Run) { Out = Ray(-Lift); P = FMath::Lerp(A + Out * Rf, B + Out * Rr, S / Run) - Over * (0.012 * FMath::Sin(UE_DOUBLE_PI * S / Run)); }
        else { Out = Ray(-Lift - (S - Run) / Rr); P = B + Out * Rr; }
        const FMatrix Turn(FVector(Out.Y, 0.0, -Out.X), FVector(0.0, 1.0, 0.0), FVector(Out.X, 0.0, Out.Y), FVector::ZeroVector);
        Places.Add(FTransform(FQuat(Turn), FVector(P.X, Moto::ChainY, P.Y) * 100.0));
    }
    // Its length changes a little as the arm moves: the count may differ by one.
    UInstancedStaticMeshComponent* M = TrackMeshes[0];
    while (M->GetInstanceCount() > Places.Num()) { M->RemoveInstance(M->GetInstanceCount() - 1); }
    while (M->GetInstanceCount() < Places.Num()) { M->AddInstance(Places[M->GetInstanceCount()]); }
    M->BatchUpdateInstancesTransforms(0, Places, false, true);
}

// The load has the outline the core computed for this tilt, soil and moisture, crowned across the width.
void ATerraVehicleActor::UpdateLoad(float Dt)
{
    if (!LoadMesh) { return; }
    LoadTimer -= Dt;
    if (LoadTimer > 0.f) { return; }
    const float Volume = Machine->Load().Total();
    const terra::LoadProfile Lp = terra::GetLoadProfile(*Machine);
    const FVector Up = TerraUnits::DirToUE(Lp.up);
    if (FMath::Abs(Volume - LoadDrawn) < 0.004f && (Volume <= 0.f || FVector::DistSquared(Up, LoadUp) < 2.e-4)) { return; }
    LoadTimer = 0.05f;
    LoadDrawn = Volume;
    LoadUp = Up;
    if (Lp.count < 3) { LoadMesh->ClearAllMeshSections(); return; }

    // Outline with extra points so that lumps have something to move.
    TArray<FVector2D> P;
    FVector2D Mid = FVector2D::ZeroVector;
    for (int32 I = 0; I < Lp.count; ++I)
    {
        const FVector2D A(Lp.x[I], Lp.z[I]), B(Lp.x[(I + 1) % Lp.count], Lp.z[(I + 1) % Lp.count]);
        const int32 K = FMath::Clamp(FMath::CeilToInt32(FVector2D::Distance(A, B) / 0.06), 1, 60);
        for (int32 J = 0; J < K; ++J) { P.Add(FMath::Lerp(A, B, double(J) / K)); }
    }
    for (const FVector2D& Q : P) { Mid += Q / double(P.Num()); }
    const FVector2D U2 = FVector2D(Up.X, Up.Z).GetSafeNormal();
    double Low = 1.e9, High = -1.e9;
    for (const FVector2D& Q : P) { const double H = Q.Dot(U2); Low = FMath::Min(Low, H); High = FMath::Max(High, H); }
    // The texture runs along the outline; its seam lies at the lowest point, against the steel.
    int32 Seam = 0;
    for (int32 I = 1; I < P.Num(); ++I) { if (P[I].Dot(U2) < P[Seam].Dot(U2)) { Seam = I; } }
    TArray<FVector2D> Turned;
    TArray<double> Along;
    for (int32 I = 0; I < P.Num(); ++I)
    {
        Turned.Add(P[(I + Seam) % P.Num()]);
        Along.Add(I ? Along.Last() + FVector2D::Distance(Turned[I], Turned[I - 1]) : 0.0);
    }
    P = MoveTemp(Turned);
    // Loose soil has no sharp crest: the free surface, the part that looks up, is rounded between its ends on the steel.
    const int32 Total = P.Num();
    int32 From = INDEX_NONE, To = INDEX_NONE;
    const double Wind = [&P, Total] { double A = 0.0; for (int32 I = 0; I < Total; ++I) { A += FVector2D::CrossProduct(P[I], P[(I + 1) % Total]); } return A > 0.0 ? 1.0 : -1.0; }();
    for (int32 I = 0, Start = 0; I < Total; ++I)
    {
        const FVector2D E = (P[(I + 1) % Total] - P[I]).GetSafeNormal() * Wind;
        if (FVector2D(E.Y, -E.X).Dot(U2) < 0.35) { Start = I + 1; }
        else if (From == INDEX_NONE || I + 1 - Start > To - From) { From = Start; To = I + 1; }
    }
    if (From != INDEX_NONE)
    {
        To = FMath::Min(To, Total - 1);
        TArray<FVector2D> Old = P;
        for (int32 Pass = 0; Pass < 24; ++Pass)
        {
            Old = P;
            for (int32 I = From + 1; I < To; ++I) { P[I] = 0.5 * Old[I] + 0.25 * (Old[I - 1] + Old[I + 1]); }
        }
    }

    const terra::SoilLoad& Load = Machine->Load();
    FLinearColor Soil(0.f, 0.f, 0.f);
    for (int32 I = 0; I < terra::kSoilCount; ++I) { Soil += TerraVeh::SoilColor(static_cast<terra::ESoil>(I)) * (Load.volume[I] / FMath::Max(Volume, 1.e-5f)); }
    // The material darkens by moisture and by its own lumps; both are taken out again.
    const float Damp = FMath::Clamp(Load.moisture, 0.f, 1.f);
    Soil *= FMath::Lerp(0.80f, 0.40f, FMath::SmoothStep(0.15f, 0.75f, Damp)) / (0.88f * (1.f - 0.5f * Damp));
    const FColor Tint(uint8(FMath::Clamp(Soil.R, 0.f, 1.f) * 255.f), uint8(FMath::Clamp(Soil.G, 0.f, 1.f) * 255.f), uint8(FMath::Clamp(Soil.B, 0.f, 1.f) * 255.f), uint8(FMath::Clamp(Load.moisture, 0.f, 1.f) * 255.f));

    const int32 N = P.Num(), Slices = FMath::Clamp(FMath::CeilToInt32(Lp.width / 0.06f), 7, 46) + 1;
    TArray<FVector> V, Nr;
    TArray<FVector2D> UV;
    TArray<FColor> Col;
    TArray<int32> Tri;
    // Only a crust of the truck load is drawn, or its straight ends would cut through the bent sides of the body.
    const bool bVee = VehicleType == ETerraVehicle::ArticulatedTruck;
    TArray<double> Crust;
    if (bVee)
    {
        for (const FVector2D& A : P)
        {
            double Highest = A.Y;
            for (const FVector2D& B : P) { if (FMath::Abs(A.X - B.X) < 0.10) { Highest = FMath::Max(Highest, B.Y); } }
            Crust.Add(Highest - 0.28);
        }
    }
    for (int32 S = 0; S < Slices; ++S)
    {
        const double T = 2.0 * S / (Slices - 1) - 1.0, Y = T * Lp.width * 0.495;
        for (int32 I = 0; I < N; ++I)
        {
            const FVector2D& Q = P[I];
            const double H = (Q.Dot(U2) - Low) / FMath::Max(0.05, High - Low);
            const double Top = FMath::Clamp((H - 0.45) / 0.55, 0.0, 1.0);
            const double Drop = Top * 0.42 * (High - Low) * FMath::Square(T);
            // Uneven heap with clods: ridged noise gives rounded lumps with sharp gaps between them.
            const double Clod = 1.0 - 2.0 * FMath::Abs(FMath::PerlinNoise3D(FVector(Q.X * 4.3, Y * 4.3 + 9.1, Q.Y * 4.3)));
            const double Lump = Top * (0.11 * FMath::PerlinNoise3D(FVector(Q.X * 2.1, Y * 2.1, Q.Y * 2.1 + 3.7)) + 0.05 * (Clod - 0.5) + 0.035 * FMath::PerlinNoise3D(FVector(Q.X * 11.0, Y * 11.0, Q.Y * 11.0)));
            const FVector2D W = Q + U2 * (Lump - Drop) + (Mid - Q) * 0.012; // slightly inside the steel
            if (bVee)
            {
                // Same volume as the core's box, spread over the V of the drawn body.
                const float Rise = TerraTruckRise(float(W.X));
                const double Z = TerraTruckFloor + Rise + TerraTruckFill(float(FMath::Max(W.Y, Crust[I]) - Lump - TerraTruckFloor) - Rise, Rise) + Lump;
                V.Add(FVector(W.X, T * (TerraTruckHalf(float(Z)) - 0.012f), Z) * 100.0);
            }
            else { V.Add(FVector(W.X, Y, W.Y) * 100.0); }
            // Across the heap the texture follows the surface too, so that it does not stretch on the flanks.
            const double Wide = S ? UV[(S - 1) * N + I].X + FVector::Dist(V.Last(), V[(S - 1) * N + I]) * 0.01 : 0.0;
            UV.Add(FVector2D(Wide, Along[I]));
            Col.Add(Tint);
        }
    }
    auto Quad = [&Tri](int32 A, int32 B, int32 C, int32 D) { Tri.Append({ A, B, C, A, C, D }); };
    for (int32 S = 0; S + 1 < Slices; ++S)
    {
        for (int32 I = 0; I < N; ++I) { const int32 J = (I + 1) % N; Quad(S * N + I, S * N + J, (S + 1) * N + J, (S + 1) * N + I); }
    }
    for (int32 End : { 0, Slices - 1 })
    {
        const int32 C = V.Num();
        V.Add(FVector(Mid.X, (End == 0 ? -0.495 : 0.495) * Lp.width, Mid.Y) * 100.0);
        UV.Add(Mid);
        Col.Add(Tint);
        // The side of the heap has points of its own, mapped as seen from the side.
        for (int32 I = 0; I < N; ++I) { const FVector Q = V[End * N + I]; V.Add(Q); UV.Add(FVector2D(Q.X, Q.Z) * 0.01); Col.Add(Tint); }
        for (int32 I = 0; I < N; ++I) { Tri.Append({ C, C + 1 + I, C + 1 + (I + 1) % N }); }
    }
    // Orientation from the centre of the body, normals from the triangles.
    const FVector Centre = FVector(Mid.X, 0.0, Mid.Y) * 100.0;
    Nr.SetNumZeroed(V.Num());
    for (int32 I = 0; I < Tri.Num(); I += 3)
    {
        const FVector A = V[Tri[I]], B = V[Tri[I + 1]], C = V[Tri[I + 2]];
        FVector Fn = FVector::CrossProduct(B - A, C - A);
        if (Fn.Dot((A + B + C) / 3.0 - Centre) > 0.0) { Swap(Tri[I + 1], Tri[I + 2]); }
        else { Fn = -Fn; }
        for (int32 K = 0; K < 3; ++K) { Nr[Tri[I + K]] += Fn; }
    }
    // Loose lumps on the surface, of the size of the grains; each keeps its place on the heap while the load changes.
    if (From != INDEX_NONE && To - From > 2)
    {
        double Run = 0.0;
        for (int32 I = From; I < To; ++I) { Run += FVector2D::Distance(P[I], P[I + 1]); }
        static const float G = 1.618034f;
        static const FVector Ico[12] = { { -1, G, 0 }, { 1, G, 0 }, { -1, -G, 0 }, { 1, -G, 0 }, { 0, -1, G }, { 0, 1, G }, { 0, -1, -G }, { 0, 1, -G }, { G, 0, -1 }, { G, 0, 1 }, { -G, 0, -1 }, { -G, 0, 1 } };
        static const int32 Side[60] = { 0,11,5, 0,5,1, 0,1,7, 0,7,10, 0,10,11, 1,5,9, 5,11,4, 11,10,2, 10,7,6, 7,1,8, 3,9,4, 3,4,2, 3,2,6, 3,6,8, 3,8,9, 4,9,5, 2,4,11, 6,2,10, 8,6,7, 9,8,1 };
        FRandomStream Rand(4711);
        const int32 Lumps = FMath::Min(420, int32(Run * Lp.width * 85.0));
        for (int32 K = 0; K < Lumps; ++K)
        {
            const float Fs = Rand.FRandRange(0.02f, 0.98f) * (Slices - 1), Fi = From + Rand.FRandRange(0.03f, 0.97f) * (To - From), Size = FMath::Lerp(1.8f, 5.5f, FMath::Square(Rand.FRand()));
            const FQuat Spin = FRotator(Rand.FRandRange(-90.f, 90.f), Rand.FRandRange(0.f, 360.f), 0.f).Quaternion();
            const FVector Shape(Rand.FRandRange(0.75f, 1.2f), Rand.FRandRange(0.7f, 1.1f), Rand.FRandRange(0.55f, 0.9f));
            const float Tone = Rand.FRandRange(0.72f, 1.18f);
            const int32 At = FMath::FloorToInt32(Fs) * N + FMath::FloorToInt32(Fi), First = V.Num();
            const FVector Place = V[At] + (V[At + N] - V[At]) * FMath::Frac(Fs) + (V[At + 1] - V[At]) * FMath::Frac(Fi) + Nr[At].GetSafeNormal() * (0.25f * Size);
            const auto Shaded = [Tone](uint8 X) { return uint8(FMath::Clamp(X * Tone, 0.f, 255.f)); };
            for (int32 I = 0; I < 12; ++I)
            {
                const FVector D = Ico[I].GetSafeNormal() * Shape * (0.85 + 0.3 * FMath::Frac(0.37 * I + 0.61 * K));
                V.Add(Place + Spin.RotateVector(D) * Size);
                Nr.Add(Spin.RotateVector(D / (Shape * Shape)));
                UV.Add(FVector2D(D.X + D.Z, D.Y - D.Z) * (Size * 0.003) + // nearly one spot of the texture: no stripes where it runs edge-on
                     FVector2D(0.173 * K, 0.291 * K));
                Col.Add(FColor(Shaded(Tint.R), Shaded(Tint.G), Shaded(Tint.B), Tint.A));
            }
            for (int32 I = 0; I < 60; I += 3)
            {
                const int32 A = First + Side[I], B = First + Side[I + 1], C = First + Side[I + 2];
                const bool bTurn = FVector::CrossProduct(V[B] - V[A], V[C] - V[A]).Dot(V[A] + V[B] + V[C] - Place * 3.0) > 0.0;
                Tri.Append({ A, bTurn ? C : B, bTurn ? B : C });
            }
        }
    }
    TArray<FProcMeshTangent> Tan;
    for (FVector& Q : Nr) { Q = Q.GetSafeNormal(); Tan.Add(FProcMeshTangent((FVector(0.0, 1.0, 0.0) - Q * Q.Y).GetSafeNormal(), false)); }
    LoadMesh->CreateMeshSection(0, V, Tri, Nr, UV, Col, Tan, false);
    if (UMaterialInstanceDynamic* SoilMid = Materials[TerraVeh::SoilMat])
    {
        FLinearColor Shade = Soil * (1.f - 0.45f * FMath::Clamp(Load.moisture, 0.f, 1.f));
        Shade.A = 1.f;
        SoilMid->SetVectorParameterValue(TEXT("Color"), Shade); // engine fallback material
        LoadMesh->SetMaterial(0, SoilMid);
    }
}

// Dirt builds up when working in loose or wet ground and washes off in rain and water.
void ATerraVehicleActor::UpdateSurface(float Dt)
{
    const terra::VehicleTelemetry T = Machine->Telemetry();
    SurfaceTimer += Dt;
    if (SurfaceTimer >= 0.1f)
    {
        const terra::ITerrain& Ground = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
        const terra::Vec3 At = Machine->ModelTransform().pos;
        const terra::TerrainSample S = Ground.Sample(At.x, At.y);
        const float Rain = Ground.Rain(), Work = FMath::Min(1.f, FMath::Abs(T.speed) * 0.12f + T.slip * 0.5f + T.bladeForce * 4.e-6f);
        Dirt += SurfaceTimer * Work * (0.0015f + 0.012f * S.moisture * (1.f - S.compaction));
        if (S.waterDepth > 0.15f) { Dirt -= SurfaceTimer * 0.05f * S.waterDepth; Wet = 1.f; }
        Dirt = FMath::Clamp(Dirt - SurfaceTimer * Rain * 0.00012f, 0.05f, 1.f);
        Wet = FMath::Clamp(Wet + SurfaceTimer * (Rain > 0.1f ? 0.02f + Rain * 0.002f : -0.01f), 0.f, 1.f);
        for (int32 I = 0; I < TerraMatCount; ++I)
        {
            if (!Materials[I]) { continue; }
            Materials[I]->SetScalarParameterValue(TEXT("Dirt"), Dirt);
            Materials[I]->SetScalarParameterValue(TEXT("Wet"), Wet);
        }
        for (USpotLightComponent* L : Lights) { L->SetVisibility(bLights); }
        if (Materials[int32(ETerraMat::Lamp)]) { Materials[int32(ETerraMat::Lamp)]->SetScalarParameterValue(TEXT("Glow"), bLights ? 1.f : 0.f); }
        // Tail lamps glow with the lights and flare when braking.
        if (Materials[int32(ETerraMat::BrakeLamp)]) { Materials[int32(ETerraMat::BrakeLamp)]->SetScalarParameterValue(TEXT("Glow"), bBraking ? 1.f : (bLights ? 0.2f : 0.f)); }
        SurfaceTimer = 0.f;
    }
}

void ATerraVehicleActor::UpdateSmoke(float Dt)
{
    if (!SmokeMesh) { return; }
    const terra::VehicleTelemetry T = Machine->Telemetry();
    const bool bOn = T.engineRunning && Driver() != nullptr;
    const int32 P = PartIndex(Model->ExhaustPart, 0);
    if (bOn && PartMeshes.IsValidIndex(P))
    {
        // Diesels: thin and grey, darker under load. The small petrol engine: hardly visible until the throttle is wide open.
        const bool bPetrol = VehicleType == ETerraVehicle::DirtBike;
        const float Hard = bPetrol ? FMath::Clamp((T.engineLoad - 0.6f) / 0.4f, 0.f, 1.f) : T.engineLoad * T.engineLoad;
        PuffDebt += Dt * (bPetrol ? 5.f + 9.f * Hard : 7.f + 12.f * Hard);
        while (PuffDebt >= 1.f && Puffs.Num() < 48)
        {
            PuffDebt -= 1.f;
            const FTransform W = PartMeshes[P]->GetComponentTransform();
            FPuff Q;
            Q.Pos = W.TransformPosition(FVector(Model->Exhaust) * 100.0);
            Q.Vel = (bPetrol ? W.TransformVectorNoScale(FVector(-0.95, 0.1, 0.3)) * 150.0 : W.GetUnitAxis(EAxis::Z) * (160.0 + 220.0 * T.engineLoad)) + FMath::VRand() * 20.0;
            Q.Age = 0.f;
            Q.Life = bPetrol ? FMath::FRandRange(0.25f, 0.5f) : FMath::FRandRange(0.6f, 1.1f);
            Q.Size = bPetrol ? FMath::Lerp(2.5f, 4.f, Hard) : FMath::Lerp(5.f, 9.f, T.engineLoad);
            Q.Alpha = bPetrol ? 0.05f + 0.16f * Hard : 0.13f + 0.30f * Hard;
            Q.Grey = uint8(bPetrol ? 120.f : FMath::Lerp(90.f, 28.f, Hard));
            Puffs.Add(Q);
        }
        PuffDebt = FMath::Min(PuffDebt, 1.f);
    }
    if (Puffs.Num() == 0) { if (SmokeMesh->GetNumSections() > 0) { SmokeMesh->ClearAllMeshSections(); } return; }
    FVector Eye = GetActorLocation() + FVector(0.0, 0.0, 500.0);
    if (const APlayerController* PC = GetWorld()->GetFirstPlayerController()) { if (PC->PlayerCameraManager) { Eye = PC->PlayerCameraManager->GetCameraLocation(); } }
    TArray<FVector> V, N;
    TArray<FVector2D> UV;
    TArray<FColor> C;
    TArray<FProcMeshTangent> Tn;
    TArray<int32> I;
    for (int32 K = Puffs.Num() - 1; K >= 0; --K)
    {
        FPuff& Q = Puffs[K];
        Q.Age += Dt;
        if (Q.Age >= Q.Life) { Puffs.RemoveAtSwap(K); continue; }
        Q.Vel *= FMath::Exp(-2.2f * Dt);
        Q.Pos += (Q.Vel + FVector(35.0, 12.0, 45.0)) * Dt;
        const float A = Q.Age / Q.Life;
        const double S = Q.Size * (1.0 + 4.5 * A);
        const FVector D = (Eye - Q.Pos).GetSafeNormal(), R = FVector::CrossProduct(FVector::UpVector, D).GetSafeNormal(), U = FVector::CrossProduct(D, R);
        const FColor Cl(Q.Grey, Q.Grey, Q.Grey, uint8(255.f * Q.Alpha * (1.f - A) * FMath::Min(1.f, A * 8.f)));
        const int32 B = V.Num();
        for (int32 J = 0; J < 4; ++J)
        {
            const double X = (J == 0 || J == 3) ? -1.0 : 1.0, Y = J < 2 ? -1.0 : 1.0;
            V.Add(Q.Pos + (R * X + U * Y) * S);
            N.Add(D);
            UV.Add(FVector2D(0.5 + 0.5 * X, 0.5 - 0.5 * Y));
            C.Add(Cl);
            Tn.Add(FProcMeshTangent(R, false));
        }
        I.Append({ B, B + 1, B + 2, B, B + 2, B + 3, B, B + 2, B + 1, B, B + 3, B + 2 });
    }
    SmokeMesh->CreateMeshSection(0, V, I, N, UV, C, Tn, false);
    SmokeMesh->SetMaterial(0, Materials[TerraVeh::SmokeMat]);
}

void ATerraVehicleActor::MuteSound() { if (Sound) { Sound->Mute(); } }

void ATerraVehicleActor::UpdateSound(float Dt)
{
    if (!Sound || !Audio) { return; }
    const terra::VehicleTelemetry T = Machine->Telemetry();
    const terra::BodyId Body = Machine->Chassis();
    for (const terra::ContactEvent& E : GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Sim().Contacts())
    {
        if (E.a == Body || E.b == Body) { Impact = FMath::Max(Impact, FMath::Clamp(E.impulse / 20000.f, 0.f, 1.f)); }
    }
    const terra::Vec3 Here = Machine->ModelTransform().pos;
    // One cell as drawn: ITerrain::Sample would also map the heaps of loose grains, milliseconds when there are many.
    const terra::ITerrain& Ground = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    const terra::Vec3 Corner = Ground.Origin();
    terra::TerrainVertex Under;
    terra::ReadTerrainPatch(Ground, FMath::RoundToInt((Here.x - Corner.x) / Ground.CellSize()), FMath::RoundToInt((Here.y - Corner.y) / Ground.CellSize()), 1, 1, 1, &Under);
    const float Soft = FMath::Clamp(1.f - Under.compaction / 255.f + 0.5f * Under.moisture / 255.f, 0.f, 1.f);
    const bool bOn = T.engineRunning && Driver() != nullptr;
    Sound->Update(bOn ? T.rpm : 0.f, T.engineLoad, T.hydraulicPressure, T.speed, FMath::Clamp(T.bladeForce / 120000.f, 0.f, 1.f), Impact, Soft, FMath::Square(UTerraUiSettings::Get().MachineVolume));
    Impact = FMath::Max(0.f, Impact - Dt * 6.f);
    if (bOn && !Audio->IsPlaying()) { Audio->Play(); }
    if (!bOn && Audio->IsPlaying() && Sound->IsSilent()) { Audio->Stop(); }
}
