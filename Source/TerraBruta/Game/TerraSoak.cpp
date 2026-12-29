#include "Game/TerraSoak.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/World.h"
#include "Game/TerraGameSubsystem.h"
#include "TerraWorldSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMemory.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "UnrealClient.h"
#include "Vehicles/TerraVehicleActor.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif

bool UTerraSoak::ShouldCreateSubsystem(UObject* Outer) const
{
    float Unused = 0.f;
    return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraSoak="), Unused);
}

TStatId UTerraSoak::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraSoak, STATGROUP_Tickables); }

void UTerraSoak::Report()
{
    double Sum = 0.0, GpuSum = 0.0;
    for (const float X : Frame) { Sum += X; }
    for (const float X : Gpu) { GpuSum += X; }
    Frame.Sort();
    const int32 N = FMath::Max(1, Frame.Num());
    const float P95 = Frame.Num() ? Frame[FMath::Min(N - 1, int32(N * 0.95f))] : 0.f, Max = Frame.Num() ? Frame.Last() : 0.f;
    const FPlatformMemoryStats M = FPlatformMemory::GetStats();
    uint32 User = 0, Gdi = 0;
#if PLATFORM_WINDOWS
    User = ::GetGuiResources(::GetCurrentProcess(), GR_USEROBJECTS);
    Gdi = ::GetGuiResources(::GetCurrentProcess(), GR_GDIOBJECTS);
#endif
    UE_LOG(LogTerra, Display, TEXT("TERRA_SOAK %4.0f s: frame %.1f p95 %.1f max %.1f ms, GPU %.1f ms, memory %llu MB, committed %llu MB, free in the PC %llu MB, windows %u, drawing objects %u"),
        Time, Sum / N, P95, Max, GpuSum / FMath::Max(1, Gpu.Num()), M.UsedPhysical >> 20, M.UsedVirtual >> 20, M.AvailableVirtual >> 20, User, Gdi);
    Frame.Reset();
    Gpu.Reset();
}

void UTerraSoak::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    UTerraWorldSubsystem* Terra = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    UTerraGameSubsystem* Rules = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!Terra || !Terra->IsRunning() || !Rules || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Settle += DeltaTime;
    if (Settle < 5.f) { return; }
    if (!Dozer)
    {
        FParse::Value(FCommandLine::Get(), TEXT("TerraSoak="), Minutes);
        Home = PC->GetPawn()->GetActorLocation() + FVector(4000.0, 0.0, 0.0);
        Home.Z = Terra->Terrain().HeightAt(float(Home.X * 0.01), float(Home.Y * 0.01)) * 100.0 + 20.0;
        Dozer = Terra->SpawnVehicle(ETerraVehicle::Dozer, Home, 0.f);
        Camera = GetWorld()->SpawnActor<ACameraActor>();
        if (!Dozer || !Dozer->Core() || !Camera) { UE_LOG(LogTerra, Error, TEXT("TERRA_SOAK could not start")); FPlatformMisc::RequestExitWithStatus(false, 1); return; }
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
        PC->SetViewTarget(Camera);
        return;
    }
    Time += DeltaTime;
    Frame.Add(DeltaTime * 1000.f);
    Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));

    // Sixteen seconds of cutting, eight of backing up, a little to one side each time. Dry and wet by turns.
    terra::IVehicle& V = *Dozer->Core();
    const float Cycle = FMath::Fmod(Time, 24.f);
    const terra::Transform At = V.ModelTransform();
    const terra::Vec3 Ahead = At.rot.Rotate({ 1.f, 0.f, 0.f });
    terra::VehicleInput In;
    In.throttle = Cycle < 16.f ? 0.8f : -0.8f;
    In.steer = Cycle < 16.f ? 0.12f : -0.2f;
    In.autoGrade = Cycle < 16.f;
    In.gradePoint = At.pos + Ahead * 3.f - terra::Vec3(0.f, 0.f, 0.12f);
    In.gradeNormal = terra::Vec3(0.f, 0.f, 1.f);
    if (Cycle >= 16.f) { In.hydraulic[0] = 1.f; }
    V.SetInput(In);
    V.SetFuel(1.f);
    Rules->SetWeather(FMath::Fmod(Time, 240.f) < 150.f ? 15.f : 0.f);
    if (FVector::Dist2D(Dozer->GetActorLocation(), Home) > 9000.0)
    {
        terra::Transform Back;
        Back.pos = TerraUnits::ToCore(Home);
        V.Teleport(Back);
    }

    // The view circles, so that new parts of the scene keep coming in.
    const float Angle = Time * 0.12f;
    const FVector Target = Dozer->GetActorLocation() + FVector(0.0, 0.0, 120.0);
    const FVector Eye = Target + FVector(FMath::Cos(Angle) * 1100.0, FMath::Sin(Angle) * 1100.0, 450.0);
    Camera->SetActorLocationAndRotation(Eye, (Target - Eye).Rotation());

    // One picture and the cost of every pass on the graphics card, always at the same moment, to compare two versions.
    if (!bProfiled && Time >= 100.f)
    {
        bProfiled = true;
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("Screenshots/soak_100s.png"), false, false);
        PC->ConsoleCommand(TEXT("ProfileGPU"));
    }
    if (Time >= NextReport) { NextReport += 30.f; Report(); }
    if (Time >= Minutes * 60.f)
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_SOAK done"));
        Dozer = nullptr;
        FPlatformMisc::RequestExitWithStatus(false, 0);
    }
}