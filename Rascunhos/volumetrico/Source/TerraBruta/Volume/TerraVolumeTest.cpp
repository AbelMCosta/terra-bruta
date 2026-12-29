#include "Volume/TerraVolumeTest.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "GameFramework/HUD.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "TerraWorldSubsystem.h"
#include "UnrealClient.h"
#include "Volume/TerraVolumeActor.h"
#include "Volume/TerraVolumeDebug.h"
#include "Volume/TerraVolumeGame.h"
#include "Volume/TerraVolumeSettings.h"

namespace
{
constexpr int32 kStormDigs = 260;
constexpr float kAny = 1e12f; // Pa
constexpr double kDeep = 0.05; // m a middle may be in the ground after the guard has run: no more than this
const FVector kTrench(400.0, -300.0, 0.0); // cm, one end of it

struct FView { const TCHAR* Name; FVector From, To; int32 Debug; };
// Debug: -1 none, otherwise ETerraVolumeView.
const FView kViews[] = {
    {TEXT("02_depois"), FVector(-1050.0, -1050.0, 620.0), FVector(100.0, 100.0, -120.0), -1},
    {TEXT("03_camadas_vala"), FVector(420.0, -270.0, 60.0), FVector(800.0, 20.0, -170.0), -1},
    {TEXT("04_camadas_parede"), FVector(480.0, -270.0, -120.0), FVector(640.0, 20.0, -130.0), -1},
    {TEXT("05_tunel"), FVector(700.0, -60.0, -210.0), FVector(700.0, 600.0, -235.0), -1},
    {TEXT("06_dentro_do_tunel"), FVector(700.0, 420.0, -215.0), FVector(690.0, -300.0, -215.0), -1},
    {TEXT("07_montes"), FVector(-250.0, -900.0, 330.0), FVector(300.0, -650.0, 40.0), -1},
    {TEXT("10_vista_chunks"), FVector(-1050.0, -1050.0, 620.0), FVector(100.0, 100.0, -120.0), 0},
    {TEXT("11_vista_sdf"), FVector(250.0, 150.0, 170.0), FVector(700.0, 150.0, -110.0), 1},
    {TEXT("11b_vista_sdf_monte"), FVector(-300.0, -650.0, 260.0), FVector(150.0, -650.0, 70.0), 1},
    {TEXT("12_vista_superficies"), FVector(360.0, -520.0, 160.0), FVector(760.0, 0.0, -190.0), 2},
    {TEXT("13_vista_colisoes"), FVector(360.0, -520.0, 160.0), FVector(760.0, 0.0, -190.0), 3},
    {TEXT("14_vista_modificadas"), FVector(-1050.0, -1050.0, 620.0), FVector(100.0, 100.0, -120.0), 4},
    {TEXT("15_vista_tempos"), FVector(-1050.0, -1050.0, 620.0), FVector(100.0, 100.0, -120.0), 5},
};
}

ATerraVolumeTest::ATerraVolumeTest()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork; // sees what the volume left behind in this frame
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ATerraVolumeTest::BeginPlay()
{
    Super::BeginPlay();
    FParse::Value(FCommandLine::Get(), TEXT("TerraVolumeTest="), Folder);
    FParse::Value(FCommandLine::Get(), TEXT("TerraVolumeRays="), RaysPerSwap);
    Volume = ATerraVolumeGameMode::Volume(GetWorld());
    Digger = Cast<ATerraVolumeDigger>(GetWorld()->GetFirstPlayerController()->GetPawn());
    Camera = GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->SetFieldOfView(75.f);
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    Lamp = NewObject<USpotLightComponent>(Camera); // the player's
    ATerraVolumeDigger::MakeLamp(*Lamp);
    Lamp->SetupAttachment(Camera->GetCameraComponent());
    Lamp->SetRelativeLocation(FVector(0.0, 14.0, 12.0));
    Lamp->SetVisibility(false);
    Lamp->RegisterComponent();
    if (!Volume || !Digger) { UE_LOG(LogTerra, Error, TEXT("TERRA_VOLUME FAIL no volume or no player")); FPlatformMisc::RequestExitWithStatus(false, 1); Phase = EPhase::Done; return; }
    Volume->OnSwapped.AddWeakLambda(this, [this](const TArray<int32>&) { ++Swaps; if (!Volume->IsBusy()) { Compare(RaysPerSwap); } });
    Camera->SetActorLocationAndRotation(kViews[0].From, (kViews[0].To - kViews[0].From).Rotation());
    GetWorld()->GetFirstPlayerController()->SetViewTarget(Camera);
    Next(EPhase::Settle);
}

void ATerraVolumeTest::Next(EPhase To) { Phase = To; Began = GetWorld()->GetTimeSeconds(); Frame = 0; }

void ATerraVolumeTest::Check(bool bOk, const FString& What)
{
    if (!bOk) { ++Failures; }
    UE_LOG(LogTerra, Display, TEXT("TERRA_VOLUME %s %s"), bOk ? TEXT("PASS") : TEXT("FAIL"), *What);
}

void ATerraVolumeTest::Report(const TCHAR* Name, TArray<float> V) const
{
    if (V.Num() == 0) { return; }
    V.Sort();
    double Sum = 0.0;
    for (float X : V) { Sum += X; }
    UE_LOG(LogTerra, Display, TEXT("TERRA_VOLUME TIME %s: mean %.3f  p95 %.3f  worst %.3f ms  (%d)"), Name, Sum / V.Num(), V[FMath::Min(V.Num() - 1, V.Num() * 95 / 100)], V.Last(), V.Num());
}

// Rays through the physics scene against rays through the field, right after a swap.
void ATerraVolumeTest::Compare(int32 Count)
{
    const terra::VolumeField& F = Volume->Ground();
    for (int32 Tries = 0, Done = 0; Done < Count && Tries < Count * 20; ++Tries)
    {
        const FVector From(Random.FRandRange(-1130.f, 1130.f), Random.FRandRange(-1130.f, 1130.f), Random.FRandRange(-600.f, 300.f));
        if (F.Distance(TerraUnits::ToCore(From)) < 0.2f) { continue; }
        const FVector Dir = Tries % 2 == 0 ? FVector(0.0, 0.0, -1.0) : FVector(Random.VRand());
        ++Done;
        const terra::TerrainHit A = F.Raycast(TerraUnits::ToCore(From), TerraUnits::DirToCore(Dir), 12.f);
        FHitResult B;
        FCollisionQueryParams Q(SCENE_QUERY_STAT(TerraVolumeTest), true);
        Q.AddIgnoredActor(Digger);
        Q.AddIgnoredActor(this);
        const bool bHit = GetWorld()->LineTraceSingleByChannel(B, From, From + Dir * 1200.0, ECC_Visibility, Q);
        ++Rays;
        if (bHit)
        {
            const double Off = FMath::Abs(F.Distance(TerraUnits::ToCore(B.ImpactPoint)));
            RayWorst = FMath::Max(RayWorst, Off);
            RaySum += Off;
        }
        // A ray that grazes a crest may just miss it in one of the two; one that meets the ground squarely may not.
        const bool bSquare = A.hit && terra::Dot(A.normal, TerraUnits::DirToCore(Dir)) < -0.35f;
        if (bSquare && (!bHit || B.Distance * 0.01 > A.distance + 0.3))
        {
            ++Holes;
            Explain(From, Dir);
            UE_LOG(LogTerra, Display, TEXT("TERRA_VOLUME hole? from %s towards %s: field %.2f m, shape %s"), *From.ToString(), *Dir.ToString(), A.distance, bHit ? *FString::SanitizeFloat(B.Distance * 0.01) : TEXT("none"));
        }
    }
}

// Which of the steps from field to physics scene lost the ground.
void ATerraVolumeTest::Explain(const FVector& From, const FVector& Dir) const
{
    double Mesh = 1e9, Shape = 1e9;
    int32 InMesh = -1, InShape = -1;
    for (int32 C = 0; C < Volume->Built().Num(); ++C)
    {
        const terra::VolumeMesh& M = Volume->Built()[C]->Mesh;
        for (size_t T = 0; T < M.triangles.size(); T += 3)
        {
            const FVector A = TerraUnits::ToUE(M.vertices[M.triangles[T]].pos), B = TerraUnits::ToUE(M.vertices[M.triangles[T + 1]].pos), D = TerraUnits::ToUE(M.vertices[M.triangles[T + 2]].pos);
            FVector P, N;
            if (FMath::SegmentTriangleIntersection(From, From + Dir * 1200.0, A, B, D, P, N) && FVector::Dist(P, From) < Mesh) { Mesh = FVector::Dist(P, From); InMesh = C; }
        }
        const Chaos::FTriangleMeshImplicitObjectPtr& S = Volume->Shape(C)->Shape();
        Chaos::FReal Time = 0.0;
        Chaos::FVec3 P, N;
        int32 Face = -1;
        if (S.IsValid() && S->Raycast(From, Dir, 1200.0, 0.0, Time, P, N, Face) && Time < Shape) { Shape = Time; InShape = C; }
    }
    FHitResult Again, Beside;
    FCollisionQueryParams Q(SCENE_QUERY_STAT(TerraVolumeTest), true);
    Q.AddIgnoredActor(Digger);
    Q.AddIgnoredActor(this);
    const bool bAgain = GetWorld()->LineTraceSingleByChannel(Again, From, From + Dir * 1200.0, ECC_Visibility, Q);
    const bool bBeside = GetWorld()->LineTraceSingleByChannel(Beside, From + FVector(0.1, 0.1, 0.0), From + FVector(0.1, 0.1, 0.0) + Dir * 1200.0, ECC_Visibility, Q);
    UE_LOG(LogTerra, Display, TEXT("TERRA_VOLUME   mesh %.3f (chunk %d), shape %.3f (chunk %d), scene again %.3f, 1 mm beside %.3f cm"), Mesh, InMesh, Shape, InShape, bAgain ? Again.Distance : -1.f, bBeside ? Beside.Distance : -1.f);
}

void ATerraVolumeTest::Watch()
{
    const terra::VolumeField& F = Volume->Ground();
    const UCapsuleComponent* C = Digger->GetCapsuleComponent();
    const double Low = C->GetScaledCapsuleHalfHeight() - C->GetScaledCapsuleRadius();
    const double D = F.Distance(TerraUnits::ToCore(Digger->GetActorLocation() - FVector(0.0, 0.0, Low)));
    ++WalkerFrames;
    WalkerLowest = FMath::Min(WalkerLowest, D);
    if (D < -kDeep || Digger->GetActorLocation().Z < -800.0) { ++WalkerDeep; }
    for (const UStaticMeshComponent* B : Balls)
    {
        const double E = F.Distance(TerraUnits::ToCore(B->GetComponentLocation()));
        ++BallFrames;
        BallLowest = FMath::Min(BallLowest, E);
        if (E < -kDeep || B->GetComponentLocation().Z < -800.0) { ++BallDeep; }
    }
}

// Round and round, now and then a jump.
void ATerraVolumeTest::Walk()
{
    const double T = GetWorld()->GetTimeSeconds();
    Digger->AddMovementInput(FVector(FMath::Cos(T * 0.7), FMath::Sin(T * 0.7), 0.0), 1.f);
    if (Frame % 97 == 0) { Digger->Jump(); }
    else if (Frame % 97 == 10) { Digger->StopJumping(); }
}

void ATerraVolumeTest::DropBalls(const FVector& Around, int32 Count)
{
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for (int32 I = 0; I < Count; ++I)
    {
        UStaticMeshComponent* B = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
        B->SetStaticMesh(Sphere);
        B->SetMobility(EComponentMobility::Movable);
        B->SetCollisionProfileName(TEXT("PhysicsActor"));
        const float Size = Random.FRandRange(0.24f, 0.6f);
        const FVector P = Around + FVector(Random.FRandRange(-450.f, 450.f), Random.FRandRange(-450.f, 450.f), 0.0);
        B->SetWorldTransform(FTransform(FQuat::Identity, Volume->SurfaceAt(P.X, P.Y) + FVector(0.0, 0.0, 150.0 + 25.0 * I), FVector(Size)));
        B->RegisterComponent();
        B->SetSimulatePhysics(true);
        Balls.Add(B);
    }
}

// A clean trench through all layers and a tunnel out of its wall.
void ATerraVolumeTest::DigSite()
{
    const FVector Ground = Volume->SurfaceAt(kTrench.X, kTrench.Y);
    for (int32 Layer = 0; Layer < 7; ++Layer)
    {
        for (int32 Step = 0; Step <= 10; ++Step)
        {
            const FVector P(kTrench.X + 55.0 * Step, kTrench.Y + 150.0, Ground.Z + 40.0 - 55.0 * Layer);
            terra::VolumeBrush Bucket = terra::VolumeBrush::MakeBox(TerraUnits::ToCore(P), terra::Quat(), terra::Vec3(0.45f, 1.4f, 0.4f));
            Bucket.radius = 0.25f;
            Volume->Dig(Bucket, kAny, 0.f);
            ++Digs;
        }
    }
    for (int32 Step = 0; Step < 14; ++Step)
    {
        const FVector A(700.0, -30.0 + 50.0 * Step, -230.0), B = A + FVector(10.0 * FMath::Sin(Step * 0.8), 50.0, 0.0);
        Volume->Dig(terra::VolumeBrush::MakeCapsule(TerraUnits::ToCore(A), TerraUnits::ToCore(B), 1.1f), kAny, 0.f);
        ++Digs;
    }
}

// The same chunks through the engine's procedural mesh: what the game thread pays for a change.
void ATerraVolumeTest::CompareWithProcedural()
{
    TArray<float> Create, Shape;
    for (const FTerraVolumeJobPtr& Job : Volume->Built())
    {
        if (!Job || Job->Mesh.triangles.empty() || Create.Num() >= 40) { continue; }
        TArray<FVector> P, N;
        TArray<int32> T;
        TArray<FVector2D> UV;
        TArray<FColor> Color;
        TArray<FProcMeshTangent> Tangents;
        for (const terra::VolumeVertex& V : Job->Mesh.vertices) { P.Add(TerraUnits::ToUE(V.pos)); N.Add(TerraUnits::DirToUE(V.normal)); UV.Add(FVector2D::ZeroVector); Color.Add(FColor::White); }
        for (uint32 I : Job->Mesh.triangles) { T.Add(int32(I)); }
        for (int32 Pass = 0; Pass < 2; ++Pass)
        {
            UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, NAME_None, RF_Transient);
            M->SetVisibility(false);
            M->RegisterComponent();
            const double T0 = FPlatformTime::Seconds();
            M->CreateMeshSection(0, P, T, N, UV, UV, UV, UV, Color, Tangents, Pass == 1);
            (Pass == 0 ? Create : Shape).Add(float((FPlatformTime::Seconds() - T0) * 1000.0));
            M->DestroyComponent();
        }
    }
    Report(TEXT("ProceduralMesh, one chunk, game thread, mesh only (proxy not counted)"), Create);
    Report(TEXT("ProceduralMesh, one chunk, game thread, mesh and collision cooked at once"), Shape);
}

bool ATerraVolumeTest::TickViews()
{
    // Per view: aim, wait for light and history to settle, ask for the picture, let it be written.
    if (Shot >= int32(UE_ARRAY_COUNT(kViews))) { return true; }
    const FView& V = kViews[Shot];
    if (ShotStep == 0)
    {
        for (int32 I = 0; I < int32(ETerraVolumeView::Count); ++I) { UTerraVolumeDebug::Set(ETerraVolumeView(I), I == V.Debug); }
        Camera->SetActorLocationAndRotation(V.From, (V.To - V.From).Rotation());
        GetWorld()->GetFirstPlayerController()->GetHUD()->bShowHUD = V.Debug >= 0;
        Lamp->SetVisibility(FCString::Strstr(V.Name, TEXT("tunel")) || FCString::Strstr(V.Name, TEXT("camadas")));
    }
    if (ShotStep == 70) { FScreenshotRequest::RequestScreenshot(Folder / FString(V.Name) + TEXT(".png"), V.Debug >= 0, false); }
    if (V.Debug == 0 && ShotStep == 66) { Volume->Press(FVector(-300.0, 100.0, 50.0), 0.6f, 9e5f); } // so that the view shows chunks just rebuilt
    if (++ShotStep > 76) { ShotStep = 0; ++Shot; }
    return false;
}

void ATerraVolumeTest::Tick(float Dt)
{
    Super::Tick(Dt);
    if (Phase == EPhase::Done) { return; }
    const float Ms = float(FApp::GetDeltaTime() * 1000.0);
    const double Time = GetWorld()->GetTimeSeconds() - Began;
    ++Frame;
    if (Phase != EPhase::Settle && Phase != EPhase::Leave) { Watch(); }

    switch (Phase)
    {
    case EPhase::Settle:
        if (Time > 7.0 && Frame > 200)
        {
            if (ShotStep == 0) { IdleMs.Add(Ms); } // later frames write the first picture
            if (Ms > 40.f) { UE_LOG(LogTerra, Display, TEXT("TERRA_VOLUME slow frame at rest: %.0f ms, %.1f s after the start, step %d of the picture"), Ms, Time, ShotStep); }
        }
        if (Time < 8.0 || Frame < 320) { break; }
        if (ShotStep == 0) { GetWorld()->GetFirstPlayerController()->GetHUD()->bShowHUD = false; }
        if (ShotStep == 2) { FScreenshotRequest::RequestScreenshot(Folder / TEXT("01_antes.png"), false, false); }
        if (++ShotStep < 6) { break; }
        ShotStep = 0;
        {
            const UTerraWorldSubsystem* Main = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
            Check(!Main || !Main->IsRunning(), TEXT("the simulation of the main game is not running here"));
        }
        Compare(400);
        Check(Holes == 0 && RayWorst < 0.1, FString::Printf(TEXT("untouched ground: %d rays, no hole, worst %.0f mm from the field"), Rays, RayWorst * 1000.0));
        Mass = Volume->Ground().TotalMass();
        Volume->ResetStats();
        Next(EPhase::Site);
        break;

    case EPhase::Site:
        if (Frame == 1) { DigSite(); DropBalls(FVector(-500.0, 0.0, 0.0), 14); }
        if (Frame == 60) { Digger->SetActorLocation(FVector(700.0, 250.0, -220.0)); } // stands in the tunnel
        if (Frame > 60 && Frame < 240) { Digger->AddMovementInput(FVector(0.0, Frame % 120 < 60 ? 1.0 : -1.0, 0.0), 1.f); }
        if (Frame < 260) { break; }
        {
            const FVector P = Digger->GetActorLocation();
            Check(P.Z < -100.0 && P.Z > -400.0, FString::Printf(TEXT("the player walks in the tunnel, at %.1f m under the surface"), (Volume->SurfaceAt(P.X, P.Y).Z - P.Z) * 0.01));
        }
        Digger->SetActorLocation(Volume->SurfaceAt(-450.0, 0.0) + FVector(0.0, 0.0, 120.0));
        Volume->ResetStats();
        FrameMs.Reset();
        Next(EPhase::Storm);
        break;

    case EPhase::Storm:
        Walk();
        FrameMs.Add(Ms);
        // A cut every other frame: a third under the player's feet, a third under a ball, the rest around.
        if (Frame % 2 == 0 && Digs < 91 + kStormDigs)
        {
            FVector P = Digger->GetActorLocation() - FVector(0.0, 0.0, 95.0);
            if (Digs % 3 == 1) { P = Balls[Random.RandHelper(Balls.Num())]->GetComponentLocation() - FVector(0.0, 0.0, 20.0); }
            if (Digs % 3 == 2) { P = Volume->SurfaceAt(P.X + Random.FRandRange(-350.f, 350.f), P.Y + Random.FRandRange(-350.f, 350.f)); }
            if (P.X < 200.0) { Volume->Dig(terra::VolumeBrush::MakeSphere(TerraUnits::ToCore(P), Random.FRandRange(0.3f, 0.75f)), 5e6f, 0.f); }
            ++Digs;
        }
        // The walker stays in his half, so that the trench keeps its shape for the pictures.
        if (Digger->GetActorLocation().X > 100.0) { Digger->AddMovementInput(FVector(-1.0, 0.0, 0.0), 3.f); }
        if (Digs < 91 + kStormDigs || Volume->IsBusy() || Frame % 60 != 0) { break; }
        Compare(20000);
        RescuesDry = Volume->Stats().Rescues;
        Check(Digs >= 200 && Holes == 0, FString::Printf(TEXT("%d digs, %d swaps, %d rays compared right after them: %d holes, mean %.1f mm, worst %.0f mm from the field"), Digs, Swaps, Rays, Holes, RaySum / FMath::Max(1, Rays) * 1000.0, RayWorst * 1000.0));
        Check(RayWorst < 0.125, TEXT("the shape is never half a voxel from the field"));
        Check(WalkerDeep == 0 && BallDeep == 0, FString::Printf(TEXT("nobody falls through while digging: walker %d frames, lowest %.0f mm; balls %d, lowest %.0f mm"), WalkerFrames, WalkerLowest * 1000.0, BallFrames, BallLowest * 1000.0));
        Check(RescuesDry == 0, FString::Printf(TEXT("without soil falling on anyone the guard is not needed (%d)"), RescuesDry));
        Report(TEXT("frame while digging every other frame"), FrameMs);
        Report(TEXT("frame at rest"), IdleMs);
        {
            const FTerraVolumeStats& S = Volume->Stats();
            Report(TEXT("edit of the field (game thread)"), S.EditMs);
            Report(TEXT("snapshots of a batch (game thread)"), S.SnapshotMs);
            Report(TEXT("swap of a batch (game thread)"), S.SwapMs);
            Report(TEXT("from edit to swap"), S.BatchMs);
            Report(TEXT("mesh of a chunk (worker)"), S.MeshMs);
            Report(TEXT("vertex buffers of a chunk (worker)"), S.BufferMs);
            Report(TEXT("collision of a chunk (worker)"), S.CookMs);
            UE_LOG(LogTerra, Display, TEXT("TERRA_VOLUME %d chunks in %d batches"), S.Chunks, S.Batches);
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("TerraVolumeQuick"))) { Next(EPhase::Leave); break; }
        CompareWithProcedural();
        Next(EPhase::Rim);
        break;

    case EPhase::Rim:
        // At the outer edge, where the ground ends: the player and a few balls stand there while it is dug and filled.
        if (Frame == 1) { Digger->SetActorLocation(Volume->SurfaceAt(-1080.0, -700.0) + FVector(0.0, 0.0, 120.0)); DropBalls(FVector(-700.0, -700.0, 0.0), 6); }
        Digger->AddMovementInput(FVector(-1.0, FMath::Sin(Time), 0.0), 1.f);
        if (Frame % 4 == 0 && Frame < 240)
        {
            const FVector P = Digger->GetActorLocation() + FVector(-60.0, Random.FRandRange(-150.f, 150.f), -100.0);
            if (Frame % 16 != 0) { Volume->Dig(terra::VolumeBrush::MakeSphere(TerraUnits::ToCore(P), 0.6f), 5e6f, 0.f); ++Digs; }
            else
            {
                terra::SoilLoad L;
                L.volume[int32(terra::ESoil::Sand)] = 0.6f;
                L.moisture = 0.1f;
                Volume->Dump(P + FVector(-300.0, 0.0, 250.0), L); // aimed outside
                ++Pours;
            }
        }
        if (Frame < 300) { break; }
        Check(WalkerDeep == 0 && BallDeep == 0 && Holes == 0, FString::Printf(TEXT("the same at the outer edge; player at %s"), *Digger->GetActorLocation().ToCompactString()));
        Digger->SetActorLocation(Volume->SurfaceAt(-300.0, 300.0) + FVector(0.0, 0.0, 120.0));
        Next(EPhase::Pour);
        break;

    case EPhase::Pour:
        Walk();
        if (Digger->GetActorLocation().X > 100.0) { Digger->AddMovementInput(FVector(-1.0, 0.0, 0.0), 3.f); }
        if (Frame == 1)
        {
            // Two tidy heaps for the pictures.
            terra::SoilLoad L;
            L.moisture = 0.1f;
            L.volume[int32(terra::ESoil::Gravel)] = 5.f;
            Volume->Dump(FVector(150.0, -650.0, 300.0), L);
            L = terra::SoilLoad();
            L.moisture = 0.1f;
            L.volume[int32(terra::ESoil::Sand)] = 6.f;
            Volume->Dump(FVector(600.0, -700.0, 300.0), L);
            Pours += 2;
        }
        if (Frame % 5 == 0 && Frame < 250)
        {
            terra::SoilLoad L;
            L.volume[Random.RandHelper(4)] = Random.FRandRange(0.2f, 1.2f);
            L.moisture = 0.2f;
            const FVector P = Frame % 10 == 0 ? Digger->GetActorLocation() : Balls[Random.RandHelper(Balls.Num())]->GetComponentLocation();
            Volume->Dump(P + FVector(0.0, 0.0, 60.0), L); // on their heads
            ++Pours;
        }
        if (Frame % 7 == 0 && Frame < 250) { Volume->Press(Digger->GetActorLocation(), 0.5f, 4e5f); ++Presses; }
        if (Frame < 320 || Volume->IsBusy()) { break; }
        Check(WalkerDeep == 0 && BallDeep == 0, FString::Printf(TEXT("%d loads poured on player and balls, %d presses: nobody stays buried (lowest %.0f and %.0f mm), %d rescues"), Pours, Presses, WalkerLowest * 1000.0, BallLowest * 1000.0, Volume->Stats().Rescues));
        Next(EPhase::Save);
        break;

    case EPhase::Save:
    {
        if (Frame > 1) { break; }
        const FString File = Folder / TEXT("teste.tvol");
        const double Kept = Volume->Ground().TotalMass();
        std::vector<uint8_t> Before, After;
        Volume->Ground().Save(Before);
        double T0 = FPlatformTime::Seconds();
        const bool bSaved = Volume->SaveTo(File);
        const double SaveMs = (FPlatformTime::Seconds() - T0) * 1000.0;
        for (int32 I = 0; I < 12; ++I) { Volume->Dig(terra::VolumeBrush::MakeSphere(terra::Vec3(-6.f + I, 8.f, 0.f), 1.f), kAny, 0.f); }
        const double Changed = Volume->Ground().TotalMass();
        FString Why;
        T0 = FPlatformTime::Seconds();
        const bool bLoaded = Volume->LoadFrom(File, Why);
        const double LoadMs = (FPlatformTime::Seconds() - T0) * 1000.0;
        Volume->Ground().Save(After);
        Check(bSaved && bLoaded && Before == After && Changed < Kept - 1000.0 && Volume->Ground().TotalMass() == Kept,
            FString::Printf(TEXT("saved, dug on, loaded: the same ground again (%d KB, save %.1f ms, load with all meshes and shapes %.1f ms) %s"), int32(Before.size() / 1024), SaveMs, LoadMs, *Why));
        const int32 HolesBefore = Holes;
        Compare(300);
        Check(Holes == HolesBefore, TEXT("loaded ground is solid"));
        FString Bad;
        After[After.size() / 2] ^= 0x10; // one bit
        const FString Broken = Folder / TEXT("estragado.tvol");
        FFileHelper::SaveArrayToFile(TArrayView64<const uint8>(After.data(), int64(After.size())), *Broken);
        const bool bRefused = !Volume->LoadFrom(Broken, Bad);
        Check(bRefused && Volume->Ground().TotalMass() == Kept, FString::Printf(TEXT("a save with one wrong bit is refused: %s"), *Bad));
        Next(EPhase::Views);
        break;
    }

    case EPhase::Views:
        if (Shot == 0 && ShotStep == 0)
        {
            // Out of the picture.
            Digger->SetActorLocation(Volume->SurfaceAt(-300.0, 900.0) + FVector(0.0, 0.0, 120.0));
        }
        if (!TickViews()) { break; }
        Check(WalkerDeep == 0 && BallDeep == 0 && Holes == 0, TEXT("still solid at the end"));
        Next(EPhase::Leave);
        break;

    case EPhase::Leave:
        // The volume goes away while its tasks run; two frames later the program ends.
        if (Frame == 1) { Volume->Dig(terra::VolumeBrush::MakeSphere(terra::Vec3(0.f, 0.f, -1.f), 3.f), kAny, 0.f); }
        if (Frame == 2) { const bool bBusy = Volume->IsBusy(); Volume->Destroy(); GEngine->ForceGarbageCollection(true); Check(true, FString::Printf(TEXT("volume destroyed with a batch %s"), bBusy ? TEXT("under way") : TEXT("just finished"))); }
        if (Frame < 6) { break; }
        UE_LOG(LogTerra, Display, TEXT("TERRA_VOLUME %s, %d failures"), Failures == 0 ? TEXT("ALL PASS") : TEXT("FAILED"), Failures);
        Phase = EPhase::Done;
        FPlatformMisc::RequestExitWithStatus(false, uint8(Failures == 0 ? 0 : 1));
        break;

    default:
        break;
    }
}