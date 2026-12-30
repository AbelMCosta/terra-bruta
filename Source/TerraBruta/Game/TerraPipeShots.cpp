#include "Game/TerraPipeShots.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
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
struct FShot { const TCHAR* Name; V3 Eye, To; float Fov, Wait; };
// 0..2 the bare pipe, 3.. with the fill over it and water on one side.
const FShot Shots[] = {
    {TEXT("1_side"), V3(5.f, -8.5f, 3.4f), V3(5.f, 0.f, 0.5f), 65.f, 7.f},
    {TEXT("2_mouth"), V3(-2.6f, -1.7f, 1.4f), V3(0.6f, 0.f, 0.6f), 55.f, 3.f},
    {TEXT("3_inside"), V3(-0.8f, 0.f, 0.75f), V3(6.f, 0.f, 0.6f), 70.f, 3.f},
    {TEXT("4_covered"), V3(14.5f, -8.f, 4.6f), V3(6.f, 0.f, 0.8f), 65.f, 5.f},
    {TEXT("5_outlet"), V3(14.2f, -2.6f, 1.7f), V3(9.8f, 0.f, 0.5f), 60.f, 3.f},
    {TEXT("6_later"), V3(-5.f, -9.f, 5.2f), V3(5.f, 0.f, 0.6f), 70.f, 45.f},
};
constexpr int32 BareShots = 3, Pieces = 4;
constexpr float HalfX = 14.f, HalfY = 9.f, Depth = 2.6f; // m, the pond
}

bool UTerraPipeShots::ShouldCreateSubsystem(UObject* Outer) const { FString S; return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraPipeShots="), S); }
TStatId UTerraPipeShots::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraPipeShots, STATGROUP_Tickables); }
FVector UTerraPipeShots::At(const V3& L) const { return Pipe->GetActorTransform().TransformPosition(FVector(L) * 100.0); }

float UTerraPipeShots::Level(float Along) const
{
    const FVector P = At(V3(Along, 0.f, 0.f));
    const terra::TerrainSample S = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain().Sample(float(P.X * 0.01), float(P.Y * 0.01));
    return S.height + S.waterDepth - Bed;
}

void UTerraPipeShots::Dig()
{
    FParse::Value(FCommandLine::Get(), TEXT("TerraPipeShots="), Folder);
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    G->SetTimeOfDay(9.f);
    G->SetWeather(0.f);
    terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    const FVector Me = GetWorld()->GetFirstPlayerController()->GetPawn()->GetActorLocation() * 0.01;
    // The flattest dry place near the player, away from the machines.
    float Best = 1.e9f;
    for (int32 I = 0; I < 400; ++I)
    {
        const float A = I * 2.39996f, R = 30.f + 5.f * FMath::Sqrt(float(I));
        const float X = float(Me.X) + R * FMath::Cos(A), Y = float(Me.Y) + R * FMath::Sin(A);
        float Lo = 1.e9f, Hi = -1.e9f;
        for (int32 K = -2; K <= 2; ++K) for (int32 J = -2; J <= 2; ++J)
        {
            const terra::TerrainSample S = T.Sample(X + K * 0.6f * HalfX, Y + J * 0.6f * HalfY);
            Lo = FMath::Min(Lo, S.height); Hi = FMath::Max(Hi, S.height + 20.f * S.waterDepth);
        }
        if (Hi - Lo < Best) { Best = Hi - Lo; Middle = FVector2f(X, Y); Bed = Lo - Depth; }
    }
    const terra::Vec3 O = T.Origin();
    const float Cell = T.CellSize();
    for (int32 Y = FMath::CeilToInt32((Middle.Y - HalfY - O.y) / Cell); O.y + Y * Cell < Middle.Y + HalfY; ++Y)
        for (int32 X = FMath::CeilToInt32((Middle.X - HalfX - O.x) / Cell); O.x + X * Cell < Middle.X + HalfX; ++X)
        {
            const float Edge = FMath::Min(HalfX - FMath::Abs(O.x + X * Cell - Middle.X), HalfY - FMath::Abs(O.y + Y * Cell - Middle.Y));
            T.SetHeight(X, Y, FMath::Min(T.HeightAt(O.x + X * Cell, O.y + Y * Cell), Bed + FMath::Max(0.f, 3.4f - Edge)));
        }
    const float Long = Pieces * TerraYard::PipeSection;
    Pipe = GetWorld()->SpawnActor<ATerraPlaceable>(FVector(Middle.X - 0.5f * Long, Middle.Y, Bed + 0.05f) * 100.0, FRotator::ZeroRotator);
    Pipe->Build(ETerraPlaceable::Culvert, false);
    Pipe->SetPipe(Pieces);
    TArray<uint8> Bytes;
    FMemoryWriter Out(Bytes);
    Pipe->SerializeContents(Out);
    Pipe->SetPipe(1);
    FMemoryReader In(Bytes);
    Pipe->SerializeContents(In);
    UE_LOG(LogTerra, Display, TEXT("TERRA_PIPE ground differs %.1f m; %d sections after saving and loading, %.2f m long"), Best, Pipe->PipeSections(), float(FVector::Dist(Pipe->IntakePoint(), Pipe->OutputPoint()) * 0.01));
    Camera = GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    GetWorld()->GetFirstPlayerController()->SetViewTarget(Camera);
}

// Earth over the middle of the pipe from bank to bank, and water behind it.
void UTerraPipeShots::Fill()
{
    terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    const terra::Vec3 O = T.Origin();
    const float Cell = T.CellSize();
    for (int32 Y = FMath::CeilToInt32((Middle.Y - HalfY - O.y) / Cell); O.y + Y * Cell < Middle.Y + HalfY; ++Y)
        for (int32 X = FMath::CeilToInt32((Middle.X - 5.f - O.x) / Cell); O.x + X * Cell < Middle.X + 5.f; ++X)
        {
            const float Side = FMath::Abs(O.x + X * Cell - Middle.X), Now = T.HeightAt(O.x + X * Cell, O.y + Y * Cell);
            T.SetHeight(X, Y, FMath::Max(Now, Bed + FMath::Min(2.1f, (4.3f - Side) * 0.95f)));
        }
    for (int32 K = 0; K < 12; ++K) { T.AddWater(terra::Vec3(Middle.X - 9.f, Middle.Y - 5.5f + K, Bed), 2.f, 9.f); }
}

void UTerraPipeShots::Tick(float Dt)
{
    Super::Tick(Dt);
    const UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (bDone || !W || !W->IsRunning() || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Settle += Dt;
    if (!Camera) { if (Settle > 5.f) { Dig(); } return; }
    Time += FMath::Min(Dt, 0.1f);
    if (!Muddy.IsValid()) { Pipe->Operate(Dt); } // it is not in the game's own list; the washer is
    if (Muddy.IsValid()) { WasherTour(Dt); return; }
    if (View < int32(UE_ARRAY_COUNT(Shots)))
    {
        const FShot& S = Shots[View];
        Camera->SetActorLocationAndRotation(At(S.Eye), (At(S.To) - At(S.Eye)).Rotation());
        Camera->GetCameraComponent()->SetFieldOfView(S.Fov);
        if (Time > S.Wait && !bShot) { FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(S.Name) + TEXT(".png")), false, false); bShot = true; }
        if (Time > S.Wait + 0.4f)
        {
            ++View; Time = 0.f; bShot = false;
            if (View == BareShots) { Fill(); }
            if (View == BareShots + 1) { StartA = Level(-3.f); StartB = Level(13.f); }
        }
        return;
    }
    const float A = Level(-3.f), B = Level(13.f);
    const bool bGood = Pipe->PipeSections() == Pieces && B > StartB + 0.1f && FMath::Abs(A - B) < 0.25f;
    UE_LOG(LogTerra, Display, TEXT("TERRA_PIPE water %.2f / %.2f m, later %.2f / %.2f m: %s"), StartA, StartB, A, B, bGood ? TEXT("PASS") : TEXT("FAILED"));
    bPipeGood = bGood;
    for (TActorIterator<ATerraPlaceable> It(GetWorld()); It; ++It)
    {
        if (It->Type != ETerraPlaceable::Washer) { continue; }
        Pipe = *It; // At() now measures from the washer
        Muddy = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->SpawnVehicle(ETerraVehicle::Dozer, At(V3(0.f, 0.f, 0.15f)), float(It->GetActorRotation().Yaw));
        if (Muddy.IsValid()) { Muddy->Stain(0.95f, 0.2f); }
    }
    View = 0; Time = 0.f; bShot = false;
    if (!Muddy.IsValid()) { UE_LOG(LogTerra, Error, TEXT("TERRA_WASH no washer")); bDone = true; FPlatformMisc::RequestExitWithStatus(false, 1); }
}

void UTerraPipeShots::WasherTour(float Dt)
{
    static const FShot Tour[] = {
        {TEXT("w1_start"), V3(9.f, -7.5f, 3.6f), V3(0.f, 0.f, 1.4f), 60.f, 1.5f},
        {TEXT("w2_front"), V3(9.5f, 0.6f, 2.2f), V3(0.f, 0.f, 1.5f), 60.f, 2.0f},
        {TEXT("w3_clean"), V3(9.f, -7.5f, 3.6f), V3(0.f, 0.f, 1.4f), 60.f, 9.f},
        {TEXT("w4_tank"), V3(5.5f, 9.f, 2.8f), V3(0.f, 3.6f, 1.2f), 55.f, 2.f},
    };
    if (View == 0 && Time < 0.5f) { Muddy->Stain(0.95f, 0.2f); }
    const FShot& S = Tour[View];
    Camera->SetActorLocationAndRotation(At(S.Eye), (At(S.To) - At(S.Eye)).Rotation());
    Camera->GetCameraComponent()->SetFieldOfView(S.Fov);
    if (Time > S.Wait && !bShot) { FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(S.Name) + TEXT(".png")), false, false); bShot = true; }
    if (Time < S.Wait + 0.4f) { return; }
    Time = 0.f; bShot = false;
    if (++View < int32(UE_ARRAY_COUNT(Tour))) { return; }
    const bool bClean = Muddy->Grime() < 0.1f;
    UE_LOG(LogTerra, Display, TEXT("TERRA_WASH dirt 0.95 -> %.2f: %s"), Muddy->Grime(), bClean ? TEXT("PASS") : TEXT("FAILED"));
    bDone = true;
    Muddy.Reset();
    FPlatformMisc::RequestExitWithStatus(false, bPipeGood && bClean ? 0 : 1);
}
