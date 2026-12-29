#include "Volume/TerraVolumeActor.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Misc/FileHelper.h"
#include "Soil/TerraSoilAssets.h"
#include "TerraTypes.h"
#include "Volume/TerraVolumeDebug.h"
#include "Volume/TerraVolumeSettings.h"

namespace
{
constexpr float kInside = 0.02f;          // m a middle may be in the ground before the guard acts
constexpr int64 kLargestSave = 1ll << 30; // bytes
double Now() { return FPlatformTime::Seconds() * 1000.0; }
}

ATerraVolumeActor::ATerraVolumeActor()
{
    PrimaryActorTick.bCanEverTick = true;
    // After the bodies have moved and before the frame is drawn.
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent->SetMobility(EComponentMobility::Static);
    Debug = CreateDefaultSubobject<UTerraVolumeDebug>(TEXT("Debug"));
}

bool ATerraVolumeActor::Start(const UTerraVolumeSettings& Settings)
{
    const terra::VolumeConfig Config = Settings.Config();
    std::string Why;
    if (Field.IsValid() || !terra::CheckVolumeConfig(Config, &Why))
    {
        UE_LOG(LogTerra, Error, TEXT("Diggable volume refused: %s"), UTF8_TO_TCHAR(Why.c_str()));
        return false;
    }
    const double T0 = Now();
    TerraSoils::Apply(); // the soils' Data Assets, before a field counts on them
    Field = MakeUnique<terra::VolumeField>(Config);
    // The soils of the map, with a projection made for ceilings; without it the one of the map does.
    for (const TCHAR* Path : {TEXT("/Game/Terra/Volume/M_Volume.M_Volume"), TEXT("/Game/Terra/Terrain/M_Terrain.M_Terrain")})
    {
        if (!Material) { Material = LoadObject<UMaterialInterface>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }
        if (!Material) { UE_LOG(LogTerra, Warning, TEXT("Missing material %s: run build_terrain.py and build_volume.py in Tools/Editor"), Path); }
    }
    if (!Material) { Material = UMaterial::GetDefaultMaterial(MD_Surface); }
    const int32 N = Field->ChunkCount();
    Last.SetNum(N);
    std::vector<int> All;
    for (int32 I = 0; I < N; ++I)
    {
        // All chunks share one origin: a border vertex has the same coordinates in both meshes.
        UTerraVolumeMesh* M = NewObject<UTerraVolumeMesh>(this, NAME_None, RF_Transient);
        M->SetupAttachment(RootComponent);
        M->SetMaterial(0, Material);
        M->RegisterComponent();
        Meshes.Add(M);
        UTerraVolumeShape* S = NewObject<UTerraVolumeShape>(this, NAME_None, RF_Transient);
        S->SetupAttachment(RootComponent);
        S->RegisterComponent();
        Shapes.Add(S);
        All.push_back(I);
    }
    AddWalls();
    Queue(All);
    Flush();
    UE_LOG(LogTerra, Log, TEXT("Diggable volume ready in %.0f ms: %d chunks"), Now() - T0, N);
    ResetStats();
    return true;
}

// Nobody walks off the edge of the test area.
void ATerraVolumeActor::AddWalls()
{
    const terra::VolumeField& F = *Field;
    const double Rim = 150.0 * F.Config().voxel; // the ground ends one and a half cells inside the lattice
    const FVector Lo = TerraUnits::ToUE(F.PointOf(0, 0, 0)) + FVector(Rim), Hi = TerraUnits::ToUE(F.PointOf(F.CellsX() - 1, F.CellsY() - 1, F.CellsZ())) - FVector(Rim, Rim, 0.0);
    constexpr double Thick = 100.0, High = 3000.0;
    for (int32 Side = 0; Side < 4; ++Side)
    {
        UBoxComponent* B = NewObject<UBoxComponent>(this, NAME_None, RF_Transient);
        const bool bX = Side < 2;
        const FVector Half(bX ? Thick : (Hi.X - Lo.X) * 0.5 + Thick, bX ? (Hi.Y - Lo.Y) * 0.5 + Thick : Thick, (Hi.Z - Lo.Z + High) * 0.5);
        FVector Mid = (Lo + Hi) * 0.5 + FVector(0.0, 0.0, High * 0.5);
        (bX ? Mid.X : Mid.Y) = Side % 2 == 0 ? (bX ? Lo.X : Lo.Y) - Thick : (bX ? Hi.X : Hi.Y) + Thick;
        B->SetMobility(EComponentMobility::Static);
        B->SetBoxExtent(Half);
        B->SetCollisionProfileName(TEXT("InvisibleWall"));
        B->CanCharacterStepUpOn = ECB_No;
        B->SetupAttachment(RootComponent);
        B->SetRelativeLocation(Mid);
        B->RegisterComponent();
        Walls.Add(B);
    }
}

// ---------------------------------------------------------------- edits

terra::VolumeDig ATerraVolumeActor::Dig(const terra::VolumeBrush& Brush, float Pascal, float Capacity)
{
    const double T0 = Now();
    terra::VolumeDig R = Field->Excavate(Brush, Pascal, Capacity);
    Numbers.EditMs.Add(float(Now() - T0));
    Queue(R.chunks);
    return R;
}
terra::VolumeDump ATerraVolumeActor::Dump(const FVector& From, const terra::SoilLoad& Load)
{
    const double T0 = Now();
    terra::VolumeDump R = Field->Deposit(TerraUnits::ToCore(From), Load);
    Numbers.EditMs.Add(float(Now() - T0));
    Queue(R.chunks);
    return R;
}
terra::VolumePress ATerraVolumeActor::Press(const FVector& At, float Radius, float Pascal)
{
    const double T0 = Now();
    terra::VolumePress R = Field->Compact(TerraUnits::ToCore(At), Radius, Pascal);
    Numbers.EditMs.Add(float(Now() - T0));
    Queue(R.chunks);
    return R;
}

void ATerraVolumeActor::Queue(const std::vector<int>& Chunks)
{
    if (Chunks.empty()) { return; }
    ++Numbers.Edits;
    if (Pending.Num() == 0) { PendingSince = Now(); }
    for (int C : Chunks) { Pending.Add(C); }
}

// ---------------------------------------------------------------- rebuilding

bool ATerraVolumeActor::FBatch::IsDone() const
{
    for (const UE::Tasks::FTask& T : Tasks) { if (!T.IsCompleted()) { return false; } }
    return true;
}

void ATerraVolumeActor::Launch()
{
    if (Batch.IsValid() || Pending.Num() == 0) { return; }
    const double T0 = Now();
    Batch = MakeShared<FBatch, ESPMode::ThreadSafe>();
    Batch->Since = PendingSince;
    for (int32 C : Pending)
    {
        FTerraVolumeJobPtr Job = MakeShared<FTerraVolumeJob, ESPMode::ThreadSafe>();
        Job->In = Field->Snapshot(C);
        Batch->Jobs.Add(Job);
    }
    Pending.Reset();
    // Tasks hold their input and output and know no UObject: the world may go away at any time.
    for (const FTerraVolumeJobPtr& Job : Batch->Jobs)
    {
        Batch->Tasks.Add(UE::Tasks::Launch(UE_SOURCE_LOCATION, [Job, Owner = TWeakPtr<FBatch, ESPMode::ThreadSafe>(Batch)]
        {
            const TSharedPtr<FBatch, ESPMode::ThreadSafe> B = Owner.Pin();
            if (!B || B->bCancel) { return; }
            const double A = Now();
            terra::BuildVolumeMesh(*Job->In, Job->Mesh);
            const double M = Now();
            Job->Buffers = TerraVolume::MakeBuffers(Job->Mesh);
            if (Job->Buffers) { TerraVolume::AddDistances(*Job->Buffers, *Job->In); }
            const double V = Now();
            Job->Shape = TerraVolume::CookShape(Job->Mesh);
            Job->MeshMs = float(M - A);
            Job->BufferMs = float(V - M);
            Job->CookMs = float(Now() - V);
            Job->In.reset();
        }));
    }
    Numbers.SnapshotMs.Add(float(Now() - T0));
}

void ATerraVolumeActor::Swap()
{
    const double T0 = Now();
    TArray<int32> Chunks;
    FBox Box(ForceInit);
    for (const FTerraVolumeJobPtr& Job : Batch->Jobs)
    {
        const int32 C = Job->Mesh.chunk;
        Chunks.Add(C);
        Shapes[C]->SetShape(Job->Shape);
        Meshes[C]->SetBuffers(Job->Buffers);
        Last[C] = Job;
        ++Numbers.Chunks;
        if (Job->Buffers.IsValid())
        {
            Numbers.MeshMs.Add(Job->MeshMs);
            Numbers.BufferMs.Add(Job->BufferMs);
            Numbers.CookMs.Add(Job->CookMs);
        }
        terra::Vec3 Lo, Hi;
        Field->ChunkBounds(C, Lo, Hi);
        Box += FBox(TerraUnits::ToUE(Lo), TerraUnits::ToUE(Hi));
    }
    ++Numbers.Batches;
    Numbers.SwapMs.Add(float(Now() - T0));
    Numbers.BatchMs.Add(float(Now() - Batch->Since));
    Batch.Reset();

    // What rested on the old shapes must look for its support again.
    TArray<FOverlapResult> Near;
    GetWorld()->OverlapMultiByObjectType(Near, Box.GetCenter(), FQuat::Identity, FCollisionObjectQueryParams(ECC_PhysicsBody), FCollisionShape::MakeBox(Box.GetExtent()));
    for (const FOverlapResult& O : Near) { if (UPrimitiveComponent* P = O.GetComponent()) { P->WakeAllRigidBodies(); } }
    OnSwapped.Broadcast(Chunks);
}

void ATerraVolumeActor::Flush()
{
    while (IsBusy())
    {
        Launch();
        UE::Tasks::Wait(Batch->Tasks);
        Swap();
    }
}

void ATerraVolumeActor::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!Field.IsValid()) { return; }
    if (Batch.IsValid() && Batch->IsDone()) { Swap(); }
    Launch();
    Guard();
}

void ATerraVolumeActor::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Batch.IsValid())
    {
        // The code of a task must not be unloaded under it; a chunk takes about a millisecond.
        Batch->bCancel = true;
        UE::Tasks::Wait(Batch->Tasks);
        Batch.Reset();
    }
    Super::EndPlay(Reason);
}

// ---------------------------------------------------------------- the guard

// Shapes and field agree, so bodies normally rest on the shapes. What the shapes cannot handle is soil that appears
// around a body: a triangle shape has no inside. The field knows, and its slope says which way is out.
void ATerraVolumeActor::Guard()
{
    for (TActorIterator<ACharacter> It(GetWorld()); It; ++It) { if (Rescue(*It)) { ++Numbers.Rescues; } }

    const FBox Box(TerraUnits::ToUE(Field->PointOf(0, 0, 0)), TerraUnits::ToUE(Field->PointOf(Field->CellsX(), Field->CellsY(), Field->CellsZ())));
    TArray<FOverlapResult> Near;
    GetWorld()->OverlapMultiByObjectType(Near, Box.GetCenter(), FQuat::Identity, FCollisionObjectQueryParams(ECC_PhysicsBody), FCollisionShape::MakeBox(Box.GetExtent()));
    TSet<UPrimitiveComponent*> Seen;
    for (const FOverlapResult& O : Near)
    {
        UPrimitiveComponent* P = O.GetComponent();
        bool bSeen = false;
        if (P) { Seen.Add(P, &bSeen); }
        if (!P || bSeen || !P->IsSimulatingPhysics()) { continue; }
        // The ground is a skin of triangles: what moves further than its own size in one step would pass through it.
        if (FBodyInstance* Body = P->GetBodyInstance(); Body && !Body->bUseCCD) { Body->SetUseCCD(true); }
        const FVector Middle = P->Bounds.Origin;
        terra::Vec3 To = TerraUnits::ToCore(Middle);
        if (Field->Distance(To) > -kInside) { continue; }
        UE_LOG(LogTerra, Verbose, TEXT("guard: %s, radius %.0f cm, %.2f m in the ground, speed %s cm/s, last frame %.0f ms, batch %d"), *P->GetName(), P->Bounds.BoxExtent.GetMin(),
            -Field->Distance(To), *P->GetPhysicsLinearVelocity().ToCompactString(), GetWorld()->GetDeltaSeconds() * 1000.f, IsBusy());
        const float Size = float(P->Bounds.BoxExtent.GetMin() * 0.01);
        if (!Field->PushOut(To, Size)) { To = TerraUnits::ToCore(SurfaceAt(Middle.X, Middle.Y)) + terra::Vec3(0.f, 0.f, Size); }
        P->SetWorldLocation(P->GetComponentLocation() + TerraUnits::ToUE(To) - Middle, false, nullptr, ETeleportType::TeleportPhysics);
        const FVector Out = TerraUnits::DirToUE(Field->Normal(To)), V = P->GetPhysicsLinearVelocity();
        if ((V | Out) < 0.0) { P->SetPhysicsLinearVelocity(V - Out * (V | Out)); }
        P->WakeAllRigidBodies();
        ++Numbers.Rescues;
    }
}

bool ATerraVolumeActor::Rescue(ACharacter* Who)
{
    const UCapsuleComponent* Capsule = Who->GetCapsuleComponent();
    if (!Capsule || Capsule->GetCollisionEnabled() == ECollisionEnabled::NoCollision) { return false; }
    const float R = Capsule->GetScaledCapsuleRadius() * 0.01f, H = Capsule->GetScaledCapsuleHalfHeight() * 0.01f - R;
    // The middles of the balls the capsule is made of.
    const auto Tightest = [&](const terra::Vec3& P, terra::Vec3& At)
    {
        float Best = MAX_flt;
        for (int32 K = -2; K <= 2; ++K)
        {
            const terra::Vec3 Q = P + terra::Vec3(0.f, 0.f, H * 0.5f * float(K));
            const float D = Field->Distance(Q);
            if (D < Best) { Best = D; At = Q; }
        }
        return Best;
    };
    const terra::Vec3 From = TerraUnits::ToCore(Who->GetActorLocation());
    terra::Vec3 At, To = From;
    const float Bottom = Field->Origin().z;
    if (Tightest(From, At) > -kInside && From.z > Bottom) { return false; }

    const float Want = FMath::Min(R, Field->Band() * 0.8f), Step = Field->Config().voxel * 0.25f;
    bool bFree = false;
    for (int32 I = 0; I < 24 && !bFree; ++I)
    {
        const float D = Tightest(To, At);
        bFree = D >= Want * 0.95f;
        if (!bFree) { To += Field->Normal(At) * FMath::Max(Want - D, 0.01f); }
    }
    if (!bFree || terra::Length(To - From) > Field->Band() + H)
    {
        // Buried deep: straight up into the first room that fits.
        To = From;
        To.z = FMath::Max(To.z, Bottom);
        const float Top = Bottom + Field->Config().voxel * float(Field->CellsZ()) + 2.f * H + 2.f * R;
        while (To.z < Top && Tightest(To, At) < Want * 0.95f) { To.z += Step; }
    }
    Who->SetActorLocation(TerraUnits::ToUE(To), false, nullptr, ETeleportType::TeleportPhysics);
    if (UCharacterMovementComponent* Move = Who->GetCharacterMovement())
    {
        const FVector Out = TerraUnits::DirToUE(Field->Normal(At));
        if ((Move->Velocity | Out) < 0.0) { Move->Velocity -= Out * (Move->Velocity | Out); }
        Move->bForceNextFloorCheck = true;
    }
    return true;
}

void ATerraVolumeActor::ShowGround(bool bShow) { for (UTerraVolumeMesh* M : Meshes) { M->SetVisibility(bShow); } }

FVector ATerraVolumeActor::SurfaceAt(double X, double Y) const
{
    const float Top = Field->Origin().z + Field->Config().voxel * float(Field->CellsZ());
    const terra::TerrainHit H = Field->Raycast(terra::Vec3(float(X * 0.01), float(Y * 0.01), Top), terra::Vec3(0.f, 0.f, -1.f), 1000.f);
    return H.hit ? TerraUnits::ToUE(H.point) : FVector(X, Y, 0.0);
}

// ---------------------------------------------------------------- saving

bool ATerraVolumeActor::SaveTo(const FString& File) const
{
    std::vector<uint8_t> Bytes;
    Field->Save(Bytes);
    // First aside, then in place: a crash while writing leaves the old save.
    const FString Aside = File + TEXT(".tmp");
    return FFileHelper::SaveArrayToFile(TArrayView64<const uint8>(Bytes.data(), int64(Bytes.size())), *Aside) && IFileManager::Get().Move(*File, *Aside, true);
}

bool ATerraVolumeActor::LoadFrom(const FString& File, FString& Why)
{
    const int64 Size = IFileManager::Get().FileSize(*File);
    TArray64<uint8> Bytes;
    if (Size <= 0 || Size > kLargestSave || !FFileHelper::LoadFileToArray(Bytes, *File)) { Why = TEXT("no readable file"); return false; }
    std::vector<int> Changed;
    std::string Reason;
    if (!Field->Load(Bytes.GetData(), size_t(Bytes.Num()), Changed, &Reason)) { Why = UTF8_TO_TCHAR(Reason.c_str()); return false; }
    Queue(Changed);
    Flush();
    Guard();
    return true;
}