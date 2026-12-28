#include "Terrain/TerraPushScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Physics/TerraPropsActor.h"
#include "RenderTimer.h"
#include "TerraWorldSubsystem.h"
#include "Terrain/TerraGrains.h"
#include "UnrealClient.h"
#include "Vehicles/TerraVehicleActor.h"

namespace
{
constexpr float kYaw = 20.f;
constexpr float kBedFrom = 6.f, kBedLong = 18.f, kBedWide = 6.f, kHeapAt = 13.f; // m
constexpr float kDrive = 12.f; // s
constexpr int32 kSlices = 60;
const TCHAR* const kSoilName[] = {TEXT("sand"), TEXT("earth"), TEXT("clay")};
const struct { terra::ESoil Soil; float Moisture; } kSoils[] = {{terra::ESoil::Sand, 0.05f}, {terra::ESoil::Topsoil, 0.22f}, {terra::ESoil::Clay, 0.25f}};
}

bool UTerraPushScene::ShouldCreateSubsystem(UObject* Outer) const { FString S; return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraPush="), S); }
TStatId UTerraPushScene::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraPushScene, STATGROUP_Tickables); }

FVector UTerraPushScene::At(float X, float Y, float Z) const
{
    const FVector P = Site + FRotator(0.f, kYaw, 0.f).RotateVector(FVector(X, Y, 0.0) * 100.0);
    return FVector(P.X, P.Y, (GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain().HeightAt(float(P.X * 0.01), float(P.Y * 0.01)) + Z) * 100.0);
}
// Level ground without water or trees near the depot, a new place for every part.
void UTerraPushScene::FindSite()
{
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    FVector Depot = FVector::ZeroVector;
    for (const terra::MapPoi& P : Terra->Pois()) { if (P.type == terra::MapPoi::Depot) { Depot = TerraUnits::ToUE(P.pos); break; } }
    float Least = 1.e9f;
    FVector Found = Depot;
    for (int32 I = 0; I < 81 * 81; ++I)
    {
        Site = Depot + FVector((I % 81 - 40) * 500.0, (I / 81 - 40) * 500.0, 0.0);
        bool bFree = FVector::Dist2D(Site, Depot) > 2500.0;
        for (const FVector& U : Used) { bFree = bFree && FVector::Dist2D(U, Site) > 5000.0; }
        // Well inside the map: beyond its edge the height is only that of the edge.
        const terra::Vec3 Here = TerraUnits::ToCore(Site), Corner = Terra->Terrain().Origin();
        const float Edge = 40.f, SizeX = Terra->Terrain().CellsX() * Terra->Terrain().CellSize(), SizeY = Terra->Terrain().CellsY() * Terra->Terrain().CellSize();
        bFree = bFree && Here.x > Corner.x + Edge && Here.y > Corner.y + Edge && Here.x < Corner.x + SizeX - Edge && Here.y < Corner.y + SizeY - Edge;
        float Low = 1.e9f, High = -1.e9f;
        for (int32 K = 0; bFree && K < 20 * 6 && High - Low < Least; ++K)
        {
            const terra::Vec3 P = TerraUnits::ToCore(At(-12.f + 2.f * (K % 20), -5.f + 2.f * (K / 20), 0.f));
            Low = FMath::Min(Low, P.z);
            High = FMath::Max(High, P.z + (Terra->Terrain().Sample(P.x, P.y).waterDepth > 0.01f ? 5.f : 0.f));
        }
        if (!bFree || High - Low >= Least) { continue; }
        for (TActorIterator<ATerraPropsActor> It(GetWorld()); It && bFree; ++It) { bFree = It->StandingTrees(At(8.f, 0.f, 0.f), 2200.f) == 0; }
        // No buildings or plants either, whether they have collision or not. What spans the map is no building.
        const FBox Room = FBox::BuildAABB(At(8.f, 0.f, 2.f), FVector(2100.0, 2100.0, 800.0));
        for (TActorIterator<AActor> It(GetWorld()); It && bFree; ++It)
        {
            const FBox Box = It->GetComponentsBoundingBox(true);
            bFree = !Box.IsValid || Box.GetExtent().GetMax() > 6000.0 || !Box.Intersect(Room) || It->IsA<APawn>() || It->IsA<ACameraActor>();
        }
        if (bFree) { Least = High - Low; Found = Site; }
    }
    Site = Found;
    Used.Add(Site);
    const terra::Vec3 O = Terra->Terrain().Origin(), P = TerraUnits::ToCore(Site);
    UE_LOG(LogTerra, Display, TEXT("TERRA_PUSH %s: ground level within %.2f m, %.0f and %.0f m from the corner of the map"), kSoilName[Part], Least, P.x - O.x, P.y - O.y);
}

void UTerraPushScene::Begin()
{
    if (Machine) { Machine->Destroy(); Machine = nullptr; }
    Part = Parts[Index];
    FindSite();
    Floor = float(At(kHeapAt, 0.f, 0.f).Z);
    // The ground is built around the player, who stands behind the camera.
    if (APawn* Player = GetWorld()->GetFirstPlayerController()->GetPawn()) { Player->SetActorLocation(At(8.f, 16.f, 1.5f), false, nullptr, ETeleportType::TeleportPhysics); }
    Laid = 0;
    bDriving = false;
    Time = NextShot = Fastest = Highest = Force = 0.f;
}

void UTerraPushScene::Work(float DeltaTime)
{
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    // First the soil, a slice at a time and then time to settle: a bed and a heap.
    if (Laid < kSlices)
    {
        if (Time < 0.1f * Laid) { return; }
        terra::SoilLoad L;
        L.moisture = kSoils[Part].Moisture;
        const float Wide = 1.5f;
        const int32 Rows = FMath::RoundToInt(kBedWide / Wide), Columns = FMath::RoundToInt(kBedLong / Wide);
        if (Laid < Rows * Columns)
        {
            L.volume[int32(kSoils[Part].Soil)] = 0.6f * Wide * Wide;
            Terra->Terrain().Deposit(TerraUnits::ToCore(At(kBedFrom + Wide * (Laid / Rows), Wide * (Laid % Rows - 0.5f * (Rows - 1)), 0.f)), 1.1f, L);
        }
        else
        {
            const int32 K = Laid - Rows * Columns;
            L.volume[int32(kSoils[Part].Soil)] = 1.2f;
            const float A = 2.4f * K, D = 1.5f * FMath::Sqrt(K / 12.f);
            Terra->Terrain().Deposit(TerraUnits::ToCore(At(kHeapAt + D * FMath::Cos(A), D * FMath::Sin(A), 0.f)), 0.9f, L);
        }
        ++Laid;
        if (Laid == kSlices) { Time = -8.f; }
        return;
    }
    const FVector Eye = At(9.f, 12.f, 0.f) + FVector(0.f, 0.f, 380.f), Aim = At(9.f, 0.f, 0.f);
    Camera->SetActorLocationAndRotation(FVector(Eye.X, Eye.Y, Floor + 380.f), (FVector(Aim.X, Aim.Y, Floor + 60.f) - FVector(Eye.X, Eye.Y, Floor + 380.f)).Rotation());
    if (Time < 0.f) { return; }
    if (!Machine)
    {
        if (Time > 0.5f) { return; }
        Machine = Terra->SpawnVehicle(ETerraVehicle::Dozer, At(-9.f, 0.f, 0.1f), kYaw);
        if (!Machine) { UE_LOG(LogTerra, Error, TEXT("TERRA_PUSH no machine")); FPlatformMisc::RequestExitWithStatus(false, 1); return; }
        Time = -3.f; // comes to rest
        return;
    }
    if (!bDriving) { bDriving = true; Before = Terra->Terrain().TotalMass(); }
    // Up to speed with the blade raised, then down into the soil and full throttle all the way.
    terra::IVehicle& V = *Machine->Core();
    terra::VehicleInput In;
    In.throttle = 1.f;
    const double X = FRotator(0.f, -kYaw, 0.f).RotateVector(TerraUnits::ToUE(V.ModelTransform().pos) - Site).X * 0.01;
    In.hydraulic[0] = Time < 0.7f ? 1.f : X < kBedFrom - 4.f ? 0.f : X < kBedFrom + 1.f ? -1.f : 0.f;
    V.SetInput(In);
    Force = FMath::Max(Force, V.Telemetry().bladeForce);
}

void UTerraPushScene::Report()
{
    const auto Mean = [](const TArray<float>& V) { double S = 0.0; for (const float X : V) { S += X; } return V.Num() ? S / V.Num() : 0.0; };
    const auto High = [](TArray<float>& V, float Q) { if (!V.Num()) { return 0.f; } V.Sort(); return V[FMath::Min(V.Num() - 1, int32(V.Num() * Q))]; };
    int32 Late = 0;
    for (const float F : Frame) { Late += F > 33.3f; }
    UE_LOG(LogTerra, Display, TEXT("TERRA_PUSH %-6s: frame mean %.1f p95 %.1f max %.1f, %d of %d over 33 ms | game %.1f render %.1f GPU %.1f | up to %d grains, solve %.1f ms mean %.1f max | fastest grain %.1f m/s, highest %.1f m, blade force up to %.0f kN, soil balance %+.2f kg"),
        kSoilName[Part], Mean(Frame), High(Frame, 0.95f), High(Frame, 1.f), Late, Frame.Num(), Mean(Game), Mean(Render), Mean(Gpu), Most, Mean(Solve), High(Solve, 1.f), Fastest, Highest, Force * 0.001f,
        GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain().TotalMass() - Before);
    for (TArray<float>* V : {&Frame, &Game, &Render, &Gpu, &Solve}) { V->Reset(); }
    Most = 0;
}

void UTerraPushScene::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    UTerraGameSubsystem* Rules = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Terra || !Terra->IsRunning() || !Rules || !PC || !PC->GetPawn() || (Camera && Index >= Parts.Num())) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Settle += DeltaTime;
    if (!Camera)
    {
        if (Settle < 5.f) { return; }
        const TCHAR* Line = FCommandLine::Get();
        FString Only;
        FParse::Value(Line, TEXT("TerraPush="), Folder);
        FParse::Value(Line, TEXT("TerraPushEvery="), Every);
        FParse::Value(Line, TEXT("TerraPushOnly="), Only, false);
        bTimes = FParse::Param(Line, TEXT("TerraPushTimes"));
        TArray<FString> Names;
        Only.ParseIntoArray(Names, TEXT(","));
        for (const FString& N : Names) { Parts.Add(FMath::Clamp(FCString::Atoi(*N), 0, 2)); }
        if (Parts.Num() == 0) { Parts = {0, 1, 2}; }
        if (!bTimes) { FApp::SetFixedDeltaTime(1.0 / 60.0); FApp::SetUseFixedTimeStep(true); }
        Rules->SetTimeOfDay(9.5f);
        Rules->SetWeather(0.f);
        Camera = GetWorld()->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->SetFieldOfView(70.f);
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
        PC->SetViewTarget(Camera);
        Begin();
        return;
    }
    Time += FMath::Min(DeltaTime, 0.1f);
    Work(DeltaTime);
    if (!bDriving) { return; }
    Frame.Add(DeltaTime * 1000.f);
    Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
    Render.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
    Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
    const UTerraGrains* G = GetWorld()->GetSubsystem<UTerraGrains>();
    if (G && G->IsActive())
    {
        Solve.Add(G->Core()->Stats().solveMs);
        Most = FMath::Max(Most, G->Core()->Stats().active + G->Core()->Stats().asleep);
        for (const terra::Grain& Q : G->Core()->Grains())
        {
            Fastest = FMath::Max(Fastest, terra::Length(Q.vel));
            Highest = FMath::Max(Highest, Q.pos.z - Floor * 0.01f);
        }
    }
    if (!bTimes && Time >= NextShot)
    {
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString::Printf(TEXT("%s_%05.2f.png"), kSoilName[Part], NextShot)), false, false);
        NextShot += Every;
    }
    if (Time < kDrive) { return; }
    Report();
    if (++Index < Parts.Num()) { Begin(); return; }
    UE_LOG(LogTerra, Display, TEXT("TERRA_PUSH done"));
    FPlatformMisc::RequestExitWithStatus(false, 0);
}