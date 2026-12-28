#include "Game/TerraPlaceableShots.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/TerraGameSubsystem.h"
#include "Game/TerraPlaceables.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "TerraWorldSubsystem.h"
#include "UnrealClient.h"
#include "Vehicles/TerraVehicleActor.h"

namespace
{
using V3 = FVector3f;
struct FShot { const TCHAR* Name; V3 Eye, To; float Fov; };
const FShot Shots[] = {
    {TEXT("1_three_quarter"), V3(7.6f, -6.4f, 3.1f), V3(0.2f, 0.f, 1.05f), 55.f},
    {TEXT("2_close"), V3(1.9f, -4.1f, 1.75f), V3(0.3f, -0.4f, 1.35f), 62.f},
    {TEXT("3_dozer"), V3(11.2f, 3.6f, 2.9f), V3(0.f, 3.1f, 1.15f), 55.f},
    {TEXT("4_feed"), V3(-6.8f, -3.2f, 3.0f), V3(-1.9f, 0.f, 1.1f), 55.f},
    {TEXT("5_drive"), V3(3.4f, 4.0f, 2.5f), V3(0.6f, 0.6f, 1.4f), 60.f},
    {TEXT("6_mouth"), V3(-2.3f, -1.9f, 3.5f), V3(-0.4f, 0.f, 1.8f), 60.f},
    {TEXT("7_outlet"), V3(6.3f, -2.6f, 1.7f), V3(3.6f, 0.f, 0.9f), 55.f},
    {TEXT("8_rear"), V3(-8.0f, 6.0f, 2.6f), V3(-0.2f, 0.f, 1.1f), 55.f},
};
constexpr float First = 8.f, Each = 3.f, Rounds = 40.f;
}

bool UTerraPlaceableShots::ShouldCreateSubsystem(UObject* Outer) const { FString S; return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraPlaceableShots="), S); }
TStatId UTerraPlaceableShots::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraPlaceableShots, STATGROUP_Tickables); }
FVector UTerraPlaceableShots::At(const V3& L) const { return Crusher->GetActorTransform().TransformPosition(FVector(L) * 100.0); }

void UTerraPlaceableShots::Prepare()
{
    FParse::Value(FCommandLine::Get(), TEXT("TerraPlaceableShots="), Folder);
    FParse::Value(FCommandLine::Get(), TEXT("TerraOnly="), Only, false);
    for (TActorIterator<ATerraPlaceable> It(GetWorld()); It; ++It) { if (It->Type == ETerraPlaceable::Crusher) { Crusher = *It; } }
    if (!Crusher) { return; }
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    float Hour = 9.f;
    FParse::Value(FCommandLine::Get(), TEXT("TerraHour="), Hour);
    G->SetTimeOfDay(Hour);
    G->SetWeather(0.f);
    UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const auto Ground = [&](const V3& L) { FVector P = At(L); P.Z = (W->Terrain().HeightAt(float(P.X * 0.01), float(P.Y * 0.01)) + 0.1f) * 100.0; return P; };
    W->SpawnVehicle(ETerraVehicle::Dozer, Ground(V3(0.6f, 6.0f, 0.f)), float(Crusher->GetActorRotation().Yaw));
    Camera = GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    GetWorld()->GetFirstPlayerController()->SetViewTarget(Camera);
    Solid();
}

// A heap in front of the intake, as a loader leaves it, topped up while the machine eats it.
void UTerraPlaceableShots::Feed(float Dt)
{
    terra::SoilLoad L;
    const float V = 0.05f * Dt; // little, so that the heap does not hide the outlet
    L.volume[int32(terra::ESoil::Bedrock)] = 0.45f * V;
    L.volume[int32(terra::ESoil::Rubble)] = 0.25f * V;
    L.volume[int32(terra::ESoil::GoldOre)] = 0.12f * V;
    L.volume[int32(terra::ESoil::Topsoil)] = 0.18f * V;
    L.moisture = 0.18f;
    Crusher->Accept(L);
}

void UTerraPlaceableShots::Solid()
{
    const terra::IPhysics& P = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Sim();
    int32 Pushed = 0;
    const V3 Spots[] = {V3(0.5f, -0.9f, 1.0f), V3(0.6f, 1.2f, 1.0f), V3(-2.6f, -0.8f, 1.0f), V3(3.6f, 0.f, 0.9f)};
    for (const V3& S : Spots)
    {
        terra::Vec3 N; terra::BodyId B = 0; bool bGround = false;
        const FVector A = At(S - V3(0.f, 0.f, 0.4f)), C = At(S + V3(0.f, 0.f, 0.4f));
        const terra::Vec3 Out = P.ResolveCapsule(TerraUnits::ToCore(A), TerraUnits::ToCore(C), 0.3f, N, B, bGround);
        Pushed += Out.x * Out.x + Out.y * Out.y + Out.z * Out.z > 1.e-4f;
    }
    const FVector In = Crusher->IntakePoint(), Exit = Crusher->OutputPoint(), O = Crusher->GetActorLocation();
    UE_LOG(LogTerra, Display, TEXT("TERRA_PLACE solid at %d of %d spots; intake %s, outlet %s, radius %.1f"), Pushed, int32(UE_ARRAY_COUNT(Spots)), *(In - O).ToString(), *(Exit - O).ToString(), Crusher->FootprintRadius());
}

void UTerraPlaceableShots::Tick(float Dt)
{
    Super::Tick(Dt);
    const UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (bDone || !W || !W->IsRunning() || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Settle += Dt;
    if (!Camera) { if (Settle > 5.f) { Prepare(); if (!Crusher) { UE_LOG(LogTerra, Error, TEXT("TERRA_PLACE no crusher")); bDone = true; FPlatformMisc::RequestExitWithStatus(false, 1); } } return; }
    Time += FMath::Min(Dt, 0.1f);
    Feed(Dt);
    const auto Aim = [&](const FShot& S)
    {
        Camera->SetActorLocationAndRotation(At(S.Eye), (At(S.To) - At(S.Eye)).Rotation());
        Camera->GetCameraComponent()->SetFieldOfView(S.Fov);
    };
    constexpr int32 Num = UE_ARRAY_COUNT(Shots);
    if (View < Num)
    {
        if (!Only.IsEmpty() && !Only.Contains(FString(Shots[View].Name).Left(1))) { ++View; return; }
        Aim(Shots[View]);
        const float Wait = View == 0 || Settle < 6.f ? First : Each;
        if (Time > Wait && !bShot) { FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(Shots[View].Name) + TEXT(".png")), false, false); bShot = true; }
        if (Time > Wait + 0.4f) { ++View; Time = 0.f; bShot = false; Settle = 10.f; }
        return;
    }
    if (!bGhostDone)
    {
        // The ghost for placing, and the contents through a save and back.
        bGhostDone = true;
        TArray<uint8> One, Two;
        FMemoryWriter Out(One);
        Crusher->SerializeContents(Out);
        ATerraPlaceable* Ghost = GetWorld()->SpawnActor<ATerraPlaceable>(At(V3(0.f, -7.f, 0.f)), Crusher->GetActorRotation());
        Ghost->Build(ETerraPlaceable::Crusher, true);
        Ghost->SetGhostValid(true);
        FMemoryReader In(One);
        Ghost->SerializeContents(In);
        FMemoryWriter Again(Two);
        Ghost->SerializeContents(Again);
        UE_LOG(LogTerra, Display, TEXT("TERRA_PLACE saved contents %d bytes, %s after loading"), One.Num(), One == Two ? TEXT("the same") : TEXT("DIFFERENT"));
        Camera->SetActorLocationAndRotation(At(V3(7.f, -14.f, 4.f)), (At(V3(0.f, -4.f, 1.f)) - At(V3(7.f, -14.f, 4.f))).Rotation());
        GhostActor = Ghost;
        Time = 0.f;
        return;
    }
    if (GhostActor)
    {
        if (Time > 2.f && !bShot) { FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, TEXT("9_ghost.png")), false, false); bShot = true; }
        if (Time > 2.5f) { GhostActor->Destroy(); GhostActor = nullptr; Time = 0.f; }
        return;
    }
    // Shown and hidden in turns of two seconds, the first half second of each left out.
    Aim(Shots[0]);
    const int32 Turn = int32(Time / 2.f), Hidden = Turn & 1;
    if (Crusher->IsHidden() != (Hidden == 1)) { Crusher->SetActorHiddenInGame(Hidden == 1); }
    if (FMath::Fmod(Time, 2.f) > 0.5f) { Gpu[Hidden].Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())); Game[Hidden].Add(Dt * 1000.0); }
    if (Time < Rounds) { return; }
    const auto Middle = [](TArray<double>& V) { V.Sort(); return V.Num() ? V[V.Num() / 2] : 0.0; };
    const double A = Middle(Gpu[0]), B = Middle(Gpu[1]), C = Middle(Game[0]), D = Middle(Game[1]);
    UE_LOG(LogTerra, Display, TEXT("TERRA_PLACE median GPU %.2f ms with, %.2f ms without: %+.2f ms; frame %.2f / %.2f ms; %d and %d frames"), A, B, A - B, C, D, Gpu[0].Num(), Gpu[1].Num());
    UE_LOG(LogTerra, Display, TEXT("TERRA_PLACE done"));
    bDone = true;
    FPlatformMisc::RequestExitWithStatus(false, 0);
}