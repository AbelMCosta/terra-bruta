#include "Game/TerraPumpShots.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/TerraGameSubsystem.h"
#include "Game/TerraPlaceables.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraHUD.h"
#include "UnrealClient.h"

bool UTerraPumpShots::ShouldCreateSubsystem(UObject* Outer) const { FString S; return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraPumpShots="), S); }

void UTerraPumpShots::Expect(bool bOk, const FString& What)
{
    Bad += bOk ? 0 : 1;
    UE_LOG(LogTerra, Display, TEXT("TERRA_PUMP %s: %s"), bOk ? TEXT("ok") : TEXT("WRONG"), *What);
}

double UTerraPumpShots::Water(const FVector& At, float Radius) const
{
    const terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    const float Cell = T.CellSize(), X0 = float(At.X * 0.01), Y0 = float(At.Y * 0.01);
    double Sum = 0.0;
    for (float Y = -Radius; Y <= Radius; Y += Cell) { for (float X = -Radius; X <= Radius; X += Cell) { Sum += T.Sample(X0 + X, Y0 + Y).waterDepth * Cell * Cell; } }
    return Sum;
}

void UTerraPumpShots::Look(const FVector& Eye, const FVector& To, float Fov)
{
    const terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    FVector E = Eye;
    const terra::TerrainSample S = T.Sample(float(E.X * 0.01), float(E.Y * 0.01));
    E.Z = FMath::Max(E.Z, 100.0 * (S.height + S.waterDepth) + 45.0);
    Camera->SetActorLocationAndRotation(E, (To - E).Rotation());
    Camera->GetCameraComponent()->SetFieldOfView(Fov);
}

void UTerraPumpShots::Tick(float Dt)
{
    Super::Tick(Dt);
    UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!W || !W->IsRunning() || !G || !PC || !PC->GetPawn() || Step > 20) { return; }
    if (ATerraHUD* Hud = Cast<ATerraHUD>(PC->GetHUD())) { if (Hud->IsMenuOpen()) { Hud->CloseAll(); return; } }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    if ((Settle += Dt) < 5.f) { return; }
    Time += FMath::Min(Dt, 0.1f);
    const terra::ITerrain& T = W->Terrain();
    const auto Aim = [&](float A, float B, float Up) { return Pump.IsValid() ? Pump->GetActorTransform().TransformPosition(FVector(A, B, Up) * 100.0) : Spot + FRotator(0.f, Yaw, 0.f).RotateVector(FVector(A, B, Up) * 100.0); };
    const auto Shoot = [&](const TCHAR* Name, float Wait)
    {
        if (Time > Wait && !bShot) { FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(Name) + TEXT(".png")), false, false); bShot = true; }
        if (Time > Wait + 0.4f) { ++Step; Time = 0.f; bShot = false; return true; }
        return false;
    };
    switch (Step)
    {
    case -1:
    {
        FParse::Value(FCommandLine::Get(), TEXT("TerraPumpShots="), Folder);
        G->SetTimeOfDay(9.f);
        G->SetWeather(0.f);
        G->Earn(10000, FText::GetEmpty());
        // The nearest still water that carries it, and the way to the driest outlet round it.
        const terra::Vec3 O = T.Origin();
        const FVector Me = PC->GetPawn()->GetActorLocation() * 0.01;
        double Best = 1.e18;
        for (int32 Y = 120; Y < T.CellsY() - 120; Y += 4) for (int32 X = 120; X < T.CellsX() - 120; X += 4)
        {
            const float Wx = O.x + X * T.CellSize(), Wy = O.y + Y * T.CellSize();
            const double D = FMath::Square(Wx - Me.X) + FMath::Square(Wy - Me.Y);
            if (D >= Best) { continue; }
            const terra::TerrainSample S = T.Sample(Wx, Wy);
            if (S.waterDepth < 0.45f || S.waterDepth > 1.f || S.normal.z < 0.95f) { continue; }
            for (int32 A = 0; A < 360; A += 15)
            {
                const terra::TerrainSample E = T.Sample(Wx + 25.f * FMath::Cos(FMath::DegreesToRadians(float(A))), Wy + 25.f * FMath::Sin(FMath::DegreesToRadians(float(A))));
                if (E.waterDepth < 0.01f && E.height > S.height && E.height < S.height + S.waterDepth + 1.5f) { Best = D; Spot = FVector(Wx, Wy, S.height) * 100.0; Yaw = float(A); break; }
            }
        }
        if (Spot.IsZero()) { UE_LOG(LogTerra, Error, TEXT("TERRA_PUMP no pond found")); FPlatformMisc::RequestExitWithStatus(false, 1); Step = 99; return; }
        Camera = GetWorld()->SpawnActor<ACameraActor>();
        Camera->GetCameraComponent()->bConstrainAspectRatio = false;
        PC->SetViewTarget(Camera);
        Expect(G->Buy(TEXT("Pump")) && G->IsPlacing(), TEXT("bought, and waits for a place"));
        G->RotatePlacement(Yaw);
        Look(Aim(-6.f, -7.f, 5.f), Spot, 75.f); // the controller puts the ghost where this camera looks
        Step = 0;
        break;
    }
    case 0: if (Shoot(TEXT("1_ghost"), 2.f))
        {
            Before = Water(Spot, 8.f);
            There = Water(Aim(25.f, 0.f, 0.f), 4.f);
            const FVector Eye = Camera->GetActorLocation();
            G->UpdatePlacement(Eye, (Spot - Eye).GetSafeNormal());
            G->ConfirmPlacement();
            for (TActorIterator<ATerraPlaceable> It(GetWorld()); It; ++It) { if (It->Type == ETerraPlaceable::Pump && !It->IsActorBeingDestroyed()) { Pump = *It; } }
            Expect(Pump.IsValid() && !G->IsPlacing(), TEXT("set down"));
            if (!Pump.IsValid()) { Step = 9; }
        }
        break;
    case 1: Look(Aim(3.0f, -3.4f, 2.3f), Aim(0.05f, 0.f, 1.05f), 45.f); Shoot(TEXT("2_front"), 5.f); break;
    case 2: Look(Aim(-3.0f, 2.8f, 2.0f), Aim(-0.1f, 0.f, 1.05f), 45.f); Shoot(TEXT("3_back"), 2.f); break;
    case 3: Look(Aim(2.2f, 1.9f, 1.75f), Aim(0.45f, 0.05f, 1.2f), 45.f); Shoot(TEXT("4_pump"), 2.f); break;
    case 4: Look(Aim(-5.f, -9.f, 5.f), Aim(11.f, 0.f, 0.3f), 70.f); Shoot(TEXT("5_hose"), 2.f); break;
    case 5: Look(Pump->OutputPoint() + Pump->GetActorTransform().TransformVectorNoScale(FVector(260.0, -330.0, 190.0)), Pump->OutputPoint() + Pump->GetActorTransform().TransformVectorNoScale(FVector(0.0, 0.0, 40.0)), 55.f); Shoot(TEXT("6_outlet"), 2.f); break;
    case 6:
    {
        const double Now = Water(Spot, 8.f), Out = Water(Pump->OutputPoint(), 4.f);
        Expect(Now < Before - 1.0 && Out > There + 0.5, FString::Printf(TEXT("water went from %.1f to %.1f m3 in the pond, from %.1f to %.1f at the outlet"), Before, Now, There, Out));
        const FVector Eye = Aim(-4.f, 0.f, 1.7f);
        const float Was = float(Pump->GetActorRotation().Yaw);
        Expect(G->TurnPlaceableAt(Eye, (Aim(0.f, 0.f, 0.8f) - Eye).GetSafeNormal(), 30.f) && FMath::IsNearlyEqual(FMath::FindDeltaAngleDegrees(Was, float(Pump->GetActorRotation().Yaw)), 30.0, 0.1), TEXT("turned where it stands"));
        Expect(!G->TurnPlaceableAt(Eye, (Eye - Aim(0.f, 0.f, 0.8f)).GetSafeNormal(), 30.f), TEXT("not while looking away"));
        ++Step; Time = 0.f;
        break;
    }
    case 7: Look(Aim(-5.f, -9.f, 5.f), Aim(11.f, 0.f, 0.3f), 70.f); Shoot(TEXT("7_turned"), 2.f); break;
    case 8:
    {
        const FVector Eye = Aim(-4.f, 0.f, 3.f);
        const int32 Money = G->Money();
        Expect(G->RemovePlaceableAt(Eye, (Pump->GetActorLocation() - Eye).GetSafeNormal()) && G->Money() > Money, TEXT("taken up again, part of the price back"));
        ++Step;
        break;
    }
    default:
        UE_LOG(LogTerra, Display, TEXT("TERRA_PUMP %s"), Bad == 0 ? TEXT("PASS") : TEXT("FAIL"));
        Step = 99;
        FPlatformMisc::RequestExitWithStatus(false, Bad == 0 ? 0 : 1);
        break;
    }
}