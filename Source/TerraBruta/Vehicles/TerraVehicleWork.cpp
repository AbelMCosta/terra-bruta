#include "Vehicles/TerraVehicleWork.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/World.h"
#include "Game/TerraGameSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "EngineUtils.h"
#include "Physics/TerraPropsActor.h"
#include "RenderTimer.h"
#include "TerraWorldSubsystem.h"
#include "Terrain/TerraGrains.h"
#include "UnrealClient.h"
#include "Vehicle/VehicleLoad.h"
#include "Vehicles/TerraVehicleActor.h"

namespace TerraVehWork
{
constexpr float kHeading = 20.f;
const TCHAR* const kName[] = { TEXT("push"), TEXT("load"), TEXT("dig"), TEXT("tip") };
constexpr float kLimit[] = { 11.f, 32.f, 40.f, 20.f };

terra::Transform Tool(const terra::IVehicle& V) { return terra::Compose(V.ModelTransform(), V.Parts().back().local); }
}
using namespace TerraVehWork;

bool UTerraVehicleWork::ShouldCreateSubsystem(UObject* Outer) const
{
    FString Unused;
    return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraVehWork="), Unused);
}

TStatId UTerraVehicleWork::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraVehicleWork, STATGROUP_Tickables); }

FVector UTerraVehicleWork::At(float X, float Y, float Z) const
{
    const FVector P = Site + FRotator(0.f, kHeading, 0.f).RotateVector(FVector(X, Y, 0.0) * 100.0);
    return FVector(P.X, P.Y, (GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain().HeightAt(float(P.X * 0.01), float(P.Y * 0.01)) + Z) * 100.0);
}

ATerraVehicleActor* UTerraVehicleWork::Add(ETerraVehicle Type, float X, float Y, float InYaw)
{
    ATerraVehicleActor* V = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->SpawnVehicle(Type, At(X, Y, 0.1f), kHeading + InYaw);
    if (!V) { UE_LOG(LogTerra, Error, TEXT("TERRA_VEHWORK could not spawn %d"), int32(Type)); FPlatformMisc::RequestExitWithStatus(false, 1); return nullptr; }
        if (FParse::Param(FCommandLine::Get(), TEXT("TerraVehHide"))) { V->SetActorHiddenInGame(true); } // for timing the rest of the scene
    Party.Add(V);
    return V;
}

// Every part has its own ground near the depot: level, dry, no trees.
void UTerraVehicleWork::FindSite()
{
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const terra::ITerrain& T = Terra->Terrain();
    FVector Depot = FVector::ZeroVector;
    for (const terra::MapPoi& P : Terra->Pois()) { if (P.type == terra::MapPoi::Depot) { Depot = TerraUnits::ToUE(P.pos); break; } }
    float Least = 1.e9f;
    FVector Found = Depot;
    for (int32 Ix = -40; Ix <= 40; ++Ix)
    {
        for (int32 Iy = -40; Iy <= 40; ++Iy)
        {
            Site = Depot + FVector(Ix * 500.0, Iy * 500.0, 0.0);
            bool bFree = FVector2D(Site - Depot).Size() > 2500.0;
            for (const FVector& U : Used) { bFree = bFree && FVector::Dist2D(U, Site) > 2600.0; }
            if (!bFree) { continue; }
            float Low = 1.e9f, High = -1.e9f;
            for (float X = -12.f; X <= 14.f && High - Low < Least; X += 2.f)
            {
                for (float Y = -8.f; Y <= 10.f; Y += 2.f)
                {
                    const terra::Vec3 P = TerraUnits::ToCore(At(X, Y, 0.f));
                    const terra::TerrainSample S = T.Sample(P.x, P.y);
                    Low = FMath::Min(Low, P.z);
                    High = FMath::Max(High, P.z + (S.waterDepth > 0.01f ? 5.f : 0.f));
                }
            }
            if (High - Low >= Least) { continue; }
            for (TActorIterator<ATerraPropsActor> It(GetWorld()); It && bFree; ++It) { bFree = It->StandingTrees(At(0.f, 0.f, 0.f), 1700.f) == 0; }
            if (!bFree) { continue; }
            Least = High - Low;
            Found = Site;
        }
    }
    Site = Found;
    Used.Add(Site);
    // Ground is built around the player.
    if (APawn* Player = GetWorld()->GetFirstPlayerController()->GetPawn()) { Player->SetActorLocation(At(-4.f, -9.f, 1.5f), false, nullptr, ETeleportType::TeleportPhysics); }
    UE_LOG(LogTerra, Display, TEXT("TERRA_VEHWORK %s: ground level within %.2f m, %.0f m from the depot"), kName[Part], Least, FVector::Dist2D(Site, Depot) * 0.01);
}

float UTerraVehicleWork::Loads() const
{
    float Sum = 0.f;
    for (const ATerraVehicleActor* V : Party) { if (V && V->Core() && V->VehicleType != ETerraVehicle::Dozer) { Sum += V->Core()->Telemetry().loadMass; } }
    return Sum;
}

void UTerraVehicleWork::Begin()
{
    for (ATerraVehicleActor* V : Party) { if (V) { V->Destroy(); } }
    Party.Reset();
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    FindSite();
    terra::SoilLoad Soil;
    Soil.moisture = 0.25f;
    switch (Part)
    {
    case Push: Add(ETerraVehicle::Dozer, 0.f, 0.f, 0.f); break;
    case Load:
        Soil.volume[int32(terra::ESoil::Topsoil)] = 3.f; Soil.volume[int32(terra::ESoil::Clay)] = 2.f;
        for (int32 I = 0; I < 3; ++I) { Terra->Terrain().Deposit(TerraUnits::ToCore(At(9.f + 0.6f * I, 0.f, 0.f)), 2.f, Soil); }
        Add(ETerraVehicle::WheelLoader, 0.f, 0.f, 0.f);
        Add(ETerraVehicle::ArticulatedTruck, -14.f, 9.f, 0.f);
        break;
    case Dig:
        for (float X : { 5.f, 6.5f, 8.f })
        {
            const terra::Vec3 P = TerraUnits::ToCore(At(X, 0.f, 0.f));
            const terra::TerrainSample S = Terra->Terrain().Sample(P.x, P.y);
            UE_LOG(LogTerra, Display, TEXT("TERRA_VEHWORK ground %.1f m ahead: soil %d, moisture %.2f, compaction %.2f, loose %.2f m, hardness %.2f, cohesion %.0f kPa"), X, int32(S.soil), S.moisture, S.compaction, S.looseDepth, terra::GetSoilProps(S.soil, S.moisture).hardness, terra::GetSoilProps(S.soil, S.moisture).cohesion * 0.001f);
        }
        Add(ETerraVehicle::Excavator, 0.f, 0.f, 0.f);
        Add(ETerraVehicle::ArticulatedTruck, 2.4f, 6.6f, 0.f);
        break;
    default:
        if (ATerraVehicleActor* V = Add(ETerraVehicle::ArticulatedTruck, 0.f, 0.f, 0.f))
        {
            Soil.volume[int32(terra::ESoil::Topsoil)] = 8.f; Soil.volume[int32(terra::ESoil::Gravel)] = 4.f;
            terra::AddLoad(*V->Core(), Soil);
        }
        break;
    }
    Stage = 0;
    Time = -7.f; // everything comes to rest
    StageTime = NextShot = Best = 0.f;
}

void UTerraVehicleWork::Work(float DeltaTime)
{
    terra::IVehicle& V = *Party[0]->Core();
    terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    terra::VehicleInput In;
    const auto Next = [this]
    {
        ++Stage; StageTime = 0.f;
        const UTerraGrains* G = GetWorld()->GetSubsystem<UTerraGrains>();
        if (Party.Num() > 1) { UE_LOG(LogTerra, Display, TEXT("TERRA_VEHWORK %s stage %d: loose grains %.0f kg, tool %.0f kg (%.2f m3), truck %.0f kg (%.2f m3)"), kName[Part], Stage, G && G->IsActive() ? G->Core()->Mass() : 0.0, Party[0]->Core()->Telemetry().loadMass, Party[0]->Core()->Load().Total(), Party[1]->Core()->Telemetry().loadMass, Party[1]->Core()->Load().Total()); }
    };
    const terra::Transform K = Tool(V);
    if (Part == Push)
    {
        // Cuts to a plane a little below the ground ahead.
        const terra::Vec3 A = TerraUnits::ToCore(At(3.f, 0.f, 0.f)), B = TerraUnits::ToCore(At(18.f, 0.f, 0.f)), Side = TerraUnits::ToCore(At(10.f, 3.f, 0.f)) - TerraUnits::ToCore(At(10.f, -3.f, 0.f));
        In.autoGrade = true;
        In.gradePoint = A - terra::Vec3(0.f, 0.f, 0.14f);
        In.gradeNormal = terra::Normalize(terra::Cross(B - A, Side));
        In.throttle = Time > 0.8f && Time < 9.f ? 0.7f : 0.f;
        In.brake = Time > 9.f ? 1.f : 0.f;
    }
    else if (Part == Load)
    {
        const float Held = V.Load().Total();
        switch (Stage)
        {
        case 0: In.hydraulic[0] = -1.f; In.hydraulic[1] = -0.65f; if (StageTime > 0.9f) { Next(); } break;
        case 1: In.throttle = 0.7f; if (StageTime > 5.f || Held > 1.9f) { Next(); } break;
        case 2: In.throttle = 0.6f; In.hydraulic[0] = 0.25f; In.hydraulic[1] = 0.8f; if (StageTime > 2.5f) { Next(); } break;
        case 3: In.throttle = -0.6f; In.hydraulic[0] = 1.f; if (StageTime > 3.2f) { Next(); } break;
        case 4: In.brake = 1.f; In.hydraulic[0] = 1.f;
            if (StageTime > 2.5f)
            {
                // The truck comes alongside, its body under the bucket.
                const terra::Transform M = V.ModelTransform();
                const terra::Vec3 F = M.rot.Rotate({ 1.f, 0.f, 0.f });
                const terra::Vec3 Bed = M.pos + F * 4.35f, Along(-F.y, F.x, 0.f);
                terra::Transform To;
                To.pos = Bed + Along * 2.2f;
                To.pos.z = T.HeightAt(To.pos.x, To.pos.y);
                To.rot = terra::Quat::FromAxisAngle({ 0.f, 0.f, 1.f }, FMath::Atan2(Along.y, Along.x));
                Party[1]->Core()->Teleport(To);
                Next();
            }
            break;
        case 5: In.brake = 1.f; if (StageTime > 1.5f) { Next(); } break;
        case 6: In.brake = 1.f; In.hydraulic[1] = StageTime < 2.2f ? -0.6f : 0.f; if (StageTime > 6.f) { Next(); } break;
        default: In.brake = 1.f; break;
        }
    }
    else if (Part == Dig)
    {
        // Dig, lift just over the side of the truck, swing, stop over the middle of the bed, lower and curl open with the lip over the middle.
        constexpr float kBedYaw = 1.51f, kBedReach = 6.61f; // middle of the bed as Begin() parks the truck
        const terra::Vec3 Base = V.ModelTransform().pos, Tip = K.ToWorld({ 1.45f, 0.f, 0.f });
        const float Low = Tip.z - Base.z, Open = K.rot.Rotate({ 0.f, 0.f, -1.f }).z, Lip = K.rot.Rotate({ 1.f, 0.f, 0.f }).z, Pin = K.pos.z - Base.z;
        const float Level = Open > 0.f ? FMath::Clamp(4.f * (0.05f - Lip), -1.f, 1.f) : 1.f, Held = V.Load().Total(), Reach = FVector2f(K.pos.x - Base.x, K.pos.y - Base.y).Size();
        float House = 0.f;
        for (const terra::PartPose& P : V.Parts()) { if (P.part == terra::EPart::Cab) { const terra::Vec3 F = P.local.rot.Rotate({ 1.f, 0.f, 0.f }); House = FMath::Atan2(F.y, F.x); } }
        if (DeltaTime > 1.e-4f) { Turn = (House - Yaw) / DeltaTime; }
        Yaw = House;
        const float Halt = House + Turn * FMath::Abs(Turn) / 1.4f;
        const auto Put = [&In](float A, float B, float C, float D) { In.hydraulic[0] = A; In.hydraulic[1] = B; In.hydraulic[2] = C; In.hydraulic[3] = D; };
        const float LipReach = FVector2f(Tip.x - Base.x, Tip.y - Base.y).Size(), Over = FMath::Clamp(1.5f * (Reach - kBedReach - 0.5f), -1.f, 1.f), Swing = FMath::Clamp(3.f * (kBedYaw - Halt), -1.f, 1.f);
        const auto Lift = [Pin](float To) { return FMath::Clamp(2.f * (To - Pin), -1.f, 1.f); };
        switch (Stage)
        {
        // Bucket open and stick out first, so that the teeth meet the ground before the back of the bucket.
        // -TerraVehCurled: straight down with the bucket curled up, so that its back meets the ground.
        case 0:
            if (FParse::Param(FCommandLine::Get(), TEXT("TerraVehCurled"))) { Put(Low > -0.5f ? -1.f : 0.f, 0.f, 0.f, 0.f); if (Low <= -0.5f || StageTime > 5.f) { Next(); } break; }
            if (StageTime < 2.4f) { Put(-0.2f, -1.f, -1.f, 0.f); break; }
            Put(-1.f, 0.f, 0.f, 0.f); if (Low <= -0.35f || StageTime > 6.f) { Next(); } break;
        case 1:
        {
            const bool bFull = Held > 0.95f;
            Put(V.Telemetry().hydraulicPressure > 0.9f ? 0.5f : (Low < -0.45f ? 0.35f : (Low > -0.25f && !bFull ? -0.3f : 0.f)), bFull ? 0.f : 0.8f, bFull || Open < -0.2f ? 1.f : 0.3f, 0.f);
            if ((Open >= 0.f && Lip >= -0.1f) || StageTime > 8.f) { Next(); }
            break;
        }
        case 2: Put(Lift(4.4f), Over, Level, 0.f); if (Pin > 4.2f || StageTime > 14.f) { Next(); } break;
        case 3: Put(Lift(4.4f), Over, Level, Swing); if ((FMath::Abs(House - kBedYaw) < 0.08f && FMath::Abs(Turn) < 0.05f) || StageTime > 8.f) { Next(); } break;
        case 4: Put(Lift(4.1f), FMath::Clamp(1.5f * (LipReach - kBedReach), -1.f, 1.f), Open > -0.9f ? -0.7f : 0.f, Swing); if (StageTime > 7.f) { Next(); } break;
        case 5: Put(1.f, 0.f, 0.f, StageTime > 0.8f ? -1.f : 0.f); if (StageTime > 4.f) { Next(); } break; // clear of the truck, for a look into its bed
        default: break;
        }
    }
    else { In.hydraulic[0] = Time < 14.f ? 1.f : 0.f; In.brake = 1.f; }
    StageTime += DeltaTime;
    Best = FMath::Max(Best, V.Load().Total());
    V.SetInput(In);
    if (Party.Num() > 1) { terra::VehicleInput Stand; Stand.brake = 1.f; Stand.handbrake = true; Party[1]->Core()->SetInput(Stand); }
}

void UTerraVehicleWork::Look()
{
    const FTransform M(FRotator(0.f, Party[0]->GetActorRotation().Yaw, 0.f), Party[0]->GetActorLocation());
    const auto P = [&M](float X, float Y, float Z) { return M.TransformPosition(FVector(X, Y, Z) * 100.0); };
    FVector Eye, Target;
    if (Part == Push) { Eye = P(7.6f, -4.4f, 2.3f); Target = P(3.2f, 0.3f, 0.5f); }
    else if (Part == Load && Stage < 4) { Eye = P(6.4f, -5.2f, 2.4f); Target = P(4.2f, 0.f, 0.9f); }
    else if (Part == Load) { Eye = P(6.2f, -7.4f, 4.3f); Target = P(4.0f, 0.f, 2.4f); }
    else if (Part == Dig && Stage < 3) { Eye = P(8.6f, -5.2f, 2.6f); Target = P(5.4f, 0.2f, 0.6f); }
    else if (Part == Dig && Stage == 5) { Eye = P(-4.6f, 6.6f, 6.0f); Target = P(-0.2f, 6.6f, 1.9f); }
    else if (Part == Dig) { Eye = P(6.8f, 1.2f, 5.4f); Target = P(0.2f, 6.8f, 2.4f); }
    else { Eye = P(-10.5f, -5.6f, 3.6f); Target = P(-5.4f, 0.f, 1.5f); }
    Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());
}

void UTerraVehicleWork::Report()
{
    const auto Mean = [](const TArray<float>& V) { double S = 0.0; for (const float X : V) { S += X; } return V.Num() ? S / V.Num() : 0.0; };
    const auto High = [](TArray<float>& V, float Q) { if (!V.Num()) { return 0.f; } V.Sort(); return V[FMath::Min(V.Num() - 1, int32(V.Num() * Q))]; };
    const double After = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain().TotalMass() + Loads();
    UE_LOG(LogTerra, Display, TEXT("TERRA_VEHWORK %-5s frame mean %.1f p95 %.1f max %.1f | game %.1f render %.1f GPU %.1f p95 %.1f | grains up to %d, solve %.2f p95 %.2f ms | tool held %.2f m3, truck %.2f m3, soil balance %+.1f kg"),
        kName[Part], Mean(Frame), High(Frame, 0.95f), High(Frame, 1.f), Mean(Game), Mean(Render), Mean(Gpu), High(Gpu, 0.95f), Most, Mean(Solve), High(Solve, 0.95f), Best, Party.Last()->Core()->Load().Total(), After - Before);
    for (TArray<float>* V : { &Frame, &Game, &Render, &Gpu, &Solve }) { V->Reset(); }
    Most = 0;
}

void UTerraVehicleWork::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    UTerraGameSubsystem* Rules = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Terra || !Terra->IsRunning() || !Rules || !PC || !PC->GetPawn() || Part >= kParts) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Settle += DeltaTime;
    if (!Camera)
    {
        if (Settle < 5.f) { return; }
        FParse::Value(FCommandLine::Get(), TEXT("TerraVehWork="), Folder);
        FParse::Value(FCommandLine::Get(), TEXT("TerraVehEvery="), Every);
        bTimes = FParse::Param(FCommandLine::Get(), TEXT("TerraVehTimes"));
        if (FParse::Value(FCommandLine::Get(), TEXT("TerraVehOnly="), Only)) { Part = FMath::Clamp(Only, 0, kParts - 1); }
        if (!bTimes) { FApp::SetFixedDeltaTime(1.0 / 60.0); FApp::SetUseFixedTimeStep(true); }
        Rules->SetTimeOfDay(9.5f);
        Rules->SetWeather(0.f);
        Camera = GetWorld()->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->SetFieldOfView(62.f);
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
        PC->SetViewTarget(Camera);
        Begin();
        return;
    }
    const bool bWaiting = Time < 0.f;
    Time += FMath::Min(DeltaTime, 0.1f);
    if (bWaiting)
    {
        Look();
        if (Time >= 0.f) { Time = 0.f; Before = Terra->Terrain().TotalMass() + Loads(); }
        return;
    }
    Work(DeltaTime);
    Look();
    Frame.Add(DeltaTime * 1000.f);
    Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
    Render.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
    Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
    const UTerraGrains* G = GetWorld()->GetSubsystem<UTerraGrains>();
    if (G && G->IsActive()) { Solve.Add(G->Core()->Stats().solveMs); Most = FMath::Max(Most, G->Core()->Stats().active + G->Core()->Stats().asleep); }
    if (!bTimes && Time >= NextShot)
    {
        NextShot += Every;
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString::Printf(TEXT("%s_%05.2f.png"), kName[Part], Time)), false, false);
    }
    const bool bDone = (Part == Load && Stage > 6) || (Part == Dig && Stage > 5) || Time > kLimit[Part];
    if (!bDone) { return; }
    Report();
    ++Part;
    if (Only < 0 && Part < kParts) { Begin(); return; }
    Part = kParts;
    UE_LOG(LogTerra, Display, TEXT("TERRA_VEHWORK done"));
    FPlatformMisc::RequestExitWithStatus(false, 0);
}