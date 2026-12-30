#include "Game/TerraShots.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/TerraGameSubsystem.h"
#include "DynamicRHI.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Physics/TerraPropsActor.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "ShaderCompiler.h"
#include "TerraWorldSubsystem.h"
#include "UnrealClient.h"
#include "Vehicles/TerraVehicleActor.h"

namespace
{
constexpr float kSettle = 6.f;    // s before the first view: streaming, shaders, exposure
constexpr float kDigTime = 8.f;   // s of trenching
}

bool UTerraShots::ShouldCreateSubsystem(UObject* Outer) const
{
    FString Unused;
    return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraShots="), Unused);
}

TStatId UTerraShots::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraShots, STATGROUP_Tickables); }

void UTerraShots::Prepare()
{
    FParse::Value(FCommandLine::Get(), TEXT("TerraShots="), Folder);
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    float Hour = 9.5f;   // -TerraHour=23 for pictures at night
    FParse::Value(FCommandLine::Get(), TEXT("TerraHour="), Hour);
    Game->SetTimeOfDay(Hour);
    Game->SetWeather(0.f);

    const auto Ground = [Game](const FVector& P, float Lift) { return Game->GroundAt(P, Lift); };
    const FVector Depot = Game->PoiLocation(terra::MapPoi::Depot);
    const FVector Cliff = Game->PoiLocation(terra::MapPoi::Cliff);
    const FVector Bog = Game->PoiLocation(terra::MapPoi::Bog);
    Site = Ground(Depot + FVector(4000.f, 4000.f, 0.f), 0.f);

    // The nearest open strip of thick meadow, 32 m long and free of trees, for the truck.
    FVector Strip = Site + FVector(-400.f, -1100.f, 0.f);
    const terra::ITerrain& T = Game->World()->Terrain();
    const ATerraPropsActor* Props = nullptr;
    for (TActorIterator<ATerraPropsActor> It(GetWorld()); It; ++It) { Props = *It; }
    double Nearest = TNumericLimits<double>::Max(), NearestStony = Nearest;
    int32 StonyCount = 0;
    for (float X = -14000.f; X <= 14000.f; X += 400.f)
    {
        for (float Y = -14000.f; Y <= 14000.f; Y += 400.f)
        {
            const FVector P = Depot + FVector(X, Y, 0.f);
            const double Away = FVector::DistSquared2D(P, Depot);
            if (Away >= Nearest) { continue; }
            bool bOpen = true;
            for (float A = -600.f; bOpen && A <= 2600.f; A += 200.f)
            {
                for (float S = -200.f; bOpen && S <= 200.f; S += 200.f)
                {
                    const terra::TerrainSample Q = T.Sample(float((P.X + A) * 0.01), float((P.Y + S) * 0.01));
                    bOpen = Q.grass > 0.5f && Q.waterDepth < 0.01f && Q.normal.z > 0.965f;
                }
                if (bOpen && Props && int32(A) % 400 == 0) { bOpen = Props->StandingTrees(P + FVector(A, 0.f, 0.f), 450.f) == 0; }
            }
            if (!bOpen) { continue; }
            int32 Stones = 0;
            for (float A = -600.f; Props && A <= 2600.f; A += 200.f) { Stones += Props->LooseRocks(P + FVector(A, 0.f, 0.f), 250.f); }
            if (Stones == 0) { Nearest = Away; Strip = P; }
            else if (Away < NearestStony) { NearestStony = Away; StonyCount = Props->LooseRocks(P, 500.f); }
        }
    }
    const auto Metres = [](double Squared) { return Squared < TNumericLimits<double>::Max() ? FString::Printf(TEXT("%.0f m"), FMath::Sqrt(Squared) * 0.01) : FString(TEXT("none")); };
    UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT meadow strip: %s from the depot; nearest stony one: %s, %d rocks under the truck"), *Metres(Nearest), *Metres(NearestStony), StonyCount);

    const FVector Pawn = GetWorld()->GetFirstPlayerController()->GetPawn()->GetActorLocation();
    const FVector Ahead = GetWorld()->GetFirstPlayerController()->GetPawn()->GetActorForwardVector();
    const FVector Wet = Game->PoiLocation(terra::MapPoi::WetGround), WetMid = 0.5 * (Wet + Depot), WetSide = FVector(Wet.Y - Depot.Y, Depot.X - Wet.X, 0.0).GetSafeNormal2D();
    Views = {
        {TEXT("01_player"), FVector::ZeroVector, FVector::ZeroVector, 3.f},   // the player's own camera and HUD
        {TEXT("02_dig_action"), Ground(Site + FVector(300.f, -650.f, 0.f), 2.2f), Site + FVector(250.f, 0.f, 0.f), 4.f},
        {TEXT("03_dig_close"), Ground(Site + FVector(150.f, -260.f, 0.f), 1.1f), Site + FVector(250.f, 0.f, -20.f), 5.f},
        {TEXT("04_dig_wide"), Ground(Site + FVector(-900.f, -1300.f, 0.f), 5.f), Site + FVector(300.f, 0.f, 0.f), 3.f},
        {TEXT("05_character"), Pawn + Ahead * 230.f + FVector(0.f, 0.f, 50.f), Pawn + FVector(0.f, 0.f, 10.f), 3.f},
        {TEXT("06_valley"), Ground(Depot + FVector(-6000.f, -6000.f, 0.f), 35.f), Depot, 3.f},
        {TEXT("07_cliff"), Ground(Cliff + (Depot - Cliff).GetSafeNormal2D() * 4000.f, 3.f), Cliff, 3.f},
        {TEXT("07b_cliff_close"), Ground(Cliff + FVector(2600.f, 1300.f, 0.f), 1.8f), Ground(Cliff + FVector(2000.f, 1000.f, 0.f), 4.5f), 3.f},
        {TEXT("07c_mountain"), Ground(Depot + FVector(1000.f, 7600.f, 0.f), 2.f), Ground(Depot + FVector(1800.f, 10000.f, 0.f), 4.f), 3.f},
        {TEXT("08_bog"), Ground(Bog + (Depot - Bog).GetSafeNormal2D() * 1800.f, 2.f), Bog, 3.f},
        {TEXT("08b_tracks"), Ground(Strip + FVector(-700.f, -250.f, 0.f), 2.4f), Ground(Strip + FVector(600.f, 0.f, 0.f), 0.f), 10.f},
        {TEXT("08c_tracks_close"), Ground(Strip + FVector(100.f, -330.f, 0.f), 1.3f), Ground(Strip + FVector(420.f, -60.f, 0.f), 0.f), 3.f},
        {TEXT("10_hills"), Ground(Strip + FVector(-1500.f, -1500.f, 0.f), 3.f), Ground(Strip + FVector(2500.f, 1500.f, 0.f), 0.f), 3.f},
        {TEXT("11_hills_wide"), Ground(Depot + FVector(2500.f, 5500.f, 0.f), 14.f), Ground(Depot + FVector(-3500.f, 2500.f, 0.f), 0.f), 3.f},
        {TEXT("12_hills_back"), Ground(Depot + FVector(-3500.f, 4500.f, 0.f), 6.f), Ground(Depot + FVector(1500.f, 5500.f, 0.f), 0.f), 3.f},
        {TEXT("13_new_game"), Ground(WetMid + WetSide * 2600.f, 14.f), WetMid, 1.f},    // the wet ground beside the depot: its water stays there
        {TEXT("14_new_game_later"), Ground(WetMid + WetSide * 2600.f, 14.f), WetMid, 15.f},
        {TEXT("09_rain"), Ground(Site + FVector(300.f, -650.f, 0.f), 2.2f), Site + FVector(250.f, 0.f, 0.f), 10.f},
    };
    // -TerraOnly=08b,08c: just these views, after the first one.
    FString Only;
    if (FParse::Value(FCommandLine::Get(), TEXT("TerraOnly="), Only, false))
    {
        TArray<FString> Names;
        Only.ParseIntoArray(Names, TEXT(","));
        for (int32 I = Views.Num() - 1; I > 0; --I)
        {
            if (!Names.ContainsByPredicate([&](const FString& N) { return FString(Views[I].Name).StartsWith(N + TEXT("_")); })) { Views.RemoveAt(I); }
        }
    }
    const double Spawn0 = FPlatformTime::Seconds();
    Truck = Game->World()->SpawnVehicle(ETerraVehicle::ArticulatedTruck, Ground(Strip, 0.1f), 0.f);
    UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT spawning the truck took %.1f ms"), (FPlatformTime::Seconds() - Spawn0) * 1000.0);
    Camera = GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->SetFieldOfView(75.f);
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
}

// A 2 m wide edge making repeated 4 m passes, each deeper, with the spoil dumped beside the trench.
void UTerraShots::Dig(float Dt)
{
    if (DigTime >= kDigTime) { return; }
    terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    constexpr float kPass = 1.f, kLength = 4.f, kStep = 1.f / 120.f;
    const terra::Vec3 O = TerraUnits::ToCore(Site);
    const auto Edge = [O](float Time) { const float P = Time / kPass; const int32 N = int32(P); return terra::Vec3(O.x + kLength * (P - float(N)), O.y, O.z - 0.18f * float(N + 1)); };
    for (float Left = FMath::Min(Dt, 0.1f); Left > 0.f && DigTime < kDigTime; Left -= kStep)
    {
        const terra::Vec3 A = Edge(DigTime);
        DigTime += kStep;
        const terra::Vec3 B = Edge(DigTime);
        if (B.x < A.x) { continue; }   // back to the start for the next pass
        terra::EdgeStroke E;
        E.prevA = terra::Vec3(A.x, A.y - 1.f, A.z);
        E.prevB = terra::Vec3(A.x, A.y + 1.f, A.z);
        E.currA = terra::Vec3(B.x, B.y - 1.f, B.z);
        E.currB = terra::Vec3(B.x, B.y + 1.f, B.z);
        E.facing = terra::Vec3(1.f, 0.f, 0.f);
        E.capacity = 1.5f;
        const terra::EdgeResult R = T.CutEdge(E);
        if (R.picked.Total() > 0.f) { T.Deposit(terra::Vec3(O.x + 2.f, O.y + 3.2f, T.HeightAt(O.x + 2.f, O.y + 3.2f) + 1.8f), 0.5f, R.picked); }
    }
}

void UTerraShots::Drive(float Dt)
{
    if (!Truck || !Truck->Core()) { return; }
    DriveTime += Dt;
    terra::VehicleInput In;
    if (DriveTime > 1.f && DriveTime < 6.f) { In.throttle = 0.8f; } else { In.brake = 1.f; }
    if (int32(DriveTime) != int32(DriveTime - Dt) && DriveTime < 9.f)
    {
        const terra::VehicleTelemetry M = Truck->Core()->Telemetry();
        const terra::Vec3 P = Truck->Core()->ModelTransform().pos;
        UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT truck %.0f s: x %.1f, %.1f km/h, gear %d, engine %d, slip %.2f"), DriveTime, P.x, M.speed * 3.6f, M.gear, M.engineRunning ? 1 : 0, M.slip);
    }
    Truck->Core()->SetInput(In);
}

// Each command holds for 1 s to settle and 1.5 s of measuring, then is undone; "base" is measured again between them.
void UTerraShots::TickCompare(APlayerController* PC, float Dt)
{
    if (Step < 0) { Step = 0; Time = 0.f; Frames = 0; GpuSum = 0.0; }
    Time += Dt;
    if (Time > 1.f) { ++Frames; GpuSum += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()); }
    if (Time < 2.5f) { return; }
    const float Mean = float(GpuSum / FMath::Max(Frames, 1));
    FString On, Off;
    if (Step % 2 == 0) { Base = Mean; }
    else
    {
        Commands[Step / 2].Split(TEXT("~"), &On, &Off);
        UE_LOG(LogTerra, Display, TEXT("TERRA_COMPARE %5.1f ms -> %5.1f ms (%+.1f)  %s"), Base, Mean, Mean - Base, *On);
        PC->ConsoleCommand(Off);
    }
    ++Step;
    Time = 0.f;
    Frames = 0;
    GpuSum = 0.0;
    if (Step / 2 >= Commands.Num()) { UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT done")); FPlatformMisc::RequestExitWithStatus(false, 0); Commands.Reset(); return; }
    if (Step % 2 == 1) { Commands[Step / 2].Split(TEXT("~"), &On, &Off); PC->ConsoleCommand(On); }
}

void UTerraShots::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    const UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Terra || !Terra->IsRunning() || !PC || !PC->GetPawn()) { return; }
    Time += DeltaTime;
    if (Index < 0)
    {
        if (Time < kSettle) { return; }
        Prepare();
        FString List;
        if (FParse::Value(FCommandLine::Get(), TEXT("TerraCompare="), List, false)) { List.ParseIntoArray(Commands, TEXT("|")); }
        Index = 0;
        Time = 0.f;
        // -TerraCompareAt=12: compare in that view instead of the player's.
        FString At;
        if (FParse::Value(FCommandLine::Get(), TEXT("TerraCompareAt="), At))
        {
            if (const FView* V = Views.FindByPredicate([&](const FView& Q) { return FString(Q.Name).StartsWith(At + TEXT("_")); }))
            {
                Camera->SetActorLocationAndRotation(V->Eye, (V->Target - V->Eye).Rotation());
                PC->SetViewTarget(Camera);
            }
        }
        return;
    }
    if (Commands.Num() > 0) { TickCompare(PC, DeltaTime); return; }
    // The first frame carries the cost of preparing the views, reported on its own.
    if (Index == 0 && Frames == 0 && !bPrepared) { bPrepared = true; Time = 0.f; UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT preparing the views: %.1f ms frame"), DeltaTime * 1000.f); return; }
    if (Index > 0) { Dig(DeltaTime); }
    if (FCString::Strncmp(Views[Index].Name, TEXT("08"), 2) == 0) { Drive(DeltaTime); }
    ++Frames;
    Worst = FMath::Max(Worst, DeltaTime);
    GpuSum += FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
    if (DeltaTime > 0.035f && !bShot)   // saving the picture takes long and is not part of the game
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT slow frame in %s after %.2f s: %.1f ms; game %.1f, render %.1f, RHI %.1f, GPU %.1f ms, %d shaders waiting"), Views[Index].Name, Time, DeltaTime * 1000.f,
            FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), FPlatformTime::ToMilliseconds(GRHIThreadTime), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()),
            GShaderCompilingManager ? GShaderCompilingManager->GetNumRemainingJobs() : 0);
    }

    const FView& V = Views[Index];
    if (!bShot && Time >= V.Hold)
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT %s: %.1f ms mean, %.1f ms worst, %d clods; game %.1f, render %.1f, GPU %.1f ms"), V.Name, 1000.f * Time / float(Frames), Worst * 1000.f,
            int32(Terra->Terrain().Clods().size()), FPlatformTime::ToMilliseconds(GGameThreadTime), FPlatformTime::ToMilliseconds(GRenderThreadTime), GpuSum / Frames);
        FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(V.Name) + TEXT(".png")), Index == 0, false);
        // GPU cost per pass, written to the log.
        FString Profile;
        if (FParse::Value(FCommandLine::Get(), TEXT("TerraProfile="), Profile, false))   // -TerraProfile=11,12
        {
            TArray<FString> Names;
            Profile.ParseIntoArray(Names, TEXT(","));
            if (Names.ContainsByPredicate([&](const FString& N) { return FString(V.Name).StartsWith(N + TEXT("_")); })) { PC->ConsoleCommand(TEXT("ProfileGPU")); PC->ConsoleCommand(TEXT("stat dumpframe -ms=0.2")); }
        }
        bShot = true;
    }
    if (!bShot || Time < V.Hold + 0.5f) { return; }

    bShot = false;
    Time = Worst = 0.f;
    Frames = 0;
    GpuSum = 0.0;
    if (++Index >= Views.Num())
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_SHOT done"));
        FPlatformMisc::RequestExitWithStatus(false, 0);
        Index = Views.Num() - 1;
        Time = -1000.f;
        return;
    }
    if (FCString::Strncmp(Views[Index].Name, TEXT("09"), 2) == 0) { GetWorld()->GetSubsystem<UTerraGameSubsystem>()->SetWeather(20.f); }
    Camera->SetActorLocationAndRotation(Views[Index].Eye, (Views[Index].Target - Views[Index].Eye).Rotation());
    PC->SetViewTarget(Camera);
}