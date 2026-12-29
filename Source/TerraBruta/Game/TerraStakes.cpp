// Grade stakes that already stand: which one the player looks at, and moving it without taking it out.
#include "Game/TerraGameSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

#include "Engine/World.h"
#include "Game/TerraGrade.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputKeyEventArgs.h"
#include "TerraWorldSubsystem.h"

int32 UTerraGameSubsystem::StakeAt(const FVector& ViewOrigin, const FVector& ViewDir) const
{
    if (!Running()) { return INDEX_NONE; }
    int32 Best = INDEX_NONE;
    float BestRatio = 1.f;
    for (int32 I = 0; I < Stakes.Num(); ++I)
    {
        const FVector Base = Stakes[I].GetLocation();
        const float Away = FVector::Dist(Base, ViewOrigin);
        if (Away > 3000.f) { continue; }
        // From the ground to the top of the post: a stake below the ground can still be found.
        const float Ground = World()->Terrain().HeightAt(Base.X * 0.01f, Base.Y * 0.01f) * 100.f;
        const FVector Low(Base.X, Base.Y, FMath::Min(Ground, float(Base.Z))), High(Base.X, Base.Y, FMath::Max(Ground, float(Base.Z) + 120.f));
        FVector OnRay, OnPost;
        FMath::SegmentDistToSegmentSafe(ViewOrigin, ViewOrigin + ViewDir * 3200.f, Low, High, OnRay, OnPost);
        const float Ratio = FVector::Dist(OnRay, OnPost) / (30.f + 0.03f * Away);
        if (Ratio < BestRatio) { BestRatio = Ratio; Best = I; }
    }
    return Best;
}

float UTerraGameSubsystem::StakeAboveGround(int32 Index) const
{
    if (!Running() || !Stakes.IsValidIndex(Index)) { return 0.f; }
    const FVector P = Stakes[Index].GetLocation() * 0.01;
    return float(P.Z) - World()->Terrain().HeightAt(P.X, P.Y);
}

void UTerraGameSubsystem::MoveStake(int32 Index, float Metres, float BankDegrees, bool bAll)
{
    if (!Running() || !Stakes.IsValidIndex(Index)) { return; }
    for (int32 I = 0; I < Stakes.Num(); ++I)
    {
        if (!bAll && I != Index) { continue; }
        FTransform& S = Stakes[I];
        S.AddToTranslation(FVector(0.f, 0.f, Metres * 100.f));
        FRotator R = S.Rotator();
        R.Roll = FMath::Clamp(R.Roll + BankDegrees, -30.f, 30.f);
        S.SetRotation(R.Quaternion());
    }
    if (Grade) { Grade->SetStakes(Stakes); Grade->Redraw(World()->Terrain()); }
}

#if !UE_BUILD_SHIPPING
// "terra.StakeTest": three stakes ahead of the player. "terra.StakeTest PageDown 1": presses (1) or releases (0) that key.
static FAutoConsoleCommandWithWorldAndArgs StakeTest(TEXT("terra.StakeTest"), TEXT("Places stakes or presses a key, for tests."), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
{
    UTerraGameSubsystem* G = W ? W->GetSubsystem<UTerraGameSubsystem>() : nullptr;
    UTerraWorldSubsystem* Terra = W ? W->GetSubsystem<UTerraWorldSubsystem>() : nullptr;
    APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
    if (!G || !Terra || !Terra->IsRunning() || !PC) { return; }
    if (Args.Num() == 2)
    {
        const bool bDown = Args[1] == TEXT("1");
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(FKey(*Args[0]), bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f));
        return;
    }
    if (Args.Num() == 0 || Args[0] == TEXT("area"))
    {
        FVector Eye;
        FRotator Look;
        PC->GetPlayerViewPoint(Eye, Look);
        const FVector Ahead = FRotator(0.f, Look.Yaw, 0.f).Vector(), Side(-Ahead.Y, Ahead.X, 0.f);
        const terra::TerrainHit Hit = Terra->Terrain().Raycast(TerraUnits::ToCore(Eye), TerraUnits::DirToCore(Look.Vector()), 25.f);
        const FVector Middle = Hit.hit ? TerraUnits::ToUE(Hit.point) : Eye + Ahead * 1000.f;
        // "area": five stakes round a level place, in no order.
        for (int32 K : { 0, 2, 4, 1, 3 })
        {
            if (Args.Num() == 0) { break; }
            const FVector Corner[5] = { Side * -700.f, Side * 700.f, Side * 800.f + Ahead * 1100.f, Side * -600.f + Ahead * 1300.f, Ahead * 600.f };
            FVector P = Middle + Corner[K];
            P.Z = Terra->Terrain().HeightAt(Middle.X * 0.01f, Middle.Y * 0.01f) * 100.f + 20.f;
            G->AddGradeStake(FTransform(P));
        }
        for (int32 I = -1; I <= 1 && Args.Num() == 0; ++I)
        {
            FVector P = Middle + Side * (500.f * I);
            P.Z = Terra->Terrain().HeightAt(P.X * 0.01f, P.Y * 0.01f) * 100.f + 30.f;
            G->AddGradeStake(FTransform(P));
        }
    }
    for (int32 I = 0; I < G->GradeStakes().Num(); ++I)
    {
        FString Near;
        for (const terra::MapPoi& P : Terra->Pois()) { if (P.type == terra::MapPoi::OreDeposit || P.type == terra::MapPoi::Crusher) { Near += FString::Printf(TEXT(" %s %.0f m"), P.type == terra::MapPoi::Crusher ? TEXT("crusher") : TEXT("deposit"), FVector::Dist2D(TerraUnits::ToUE(P.pos), G->GradeStakes()[I].GetLocation()) * 0.01); } }
        UE_LOG(LogTerra, Display, TEXT("TERRA_STAKE_AT %d:%s"), I, *Near);
 UE_LOG(LogTerra, Display, TEXT("TERRA_STAKE %d: %.2f m above ground, bank %.1f, aimed %d"), I, G->StakeAboveGround(I), G->GradeStakes()[I].Rotator().Roll, G->AimedStake == I); }
}));

// -ExecCmds="terra.StakeShots <folder>": pictures of the level squares, staked area then staked road, near to far, dry and in rain; then exits.
static FAutoConsoleCommandWithWorldAndArgs StakeShots(TEXT("terra.StakeShots"), TEXT("Saves pictures of the level squares, for tests."), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
{
    if (!W || Args.Num() != 1) { return; }
    FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([World = TWeakObjectPtr<UWorld>(W), Folder = Args[0], Camera = TWeakObjectPtr<ACameraActor>(), Middle = FVector::ZeroVector, Time = 0.f, View = -1, bShot = false](float Dt) mutable
    {
        UWorld* In = World.Get();
        if (!In) { return false; }
        UTerraGameSubsystem* G = In->GetSubsystem<UTerraGameSubsystem>();
        UTerraWorldSubsystem* Terra = In->GetSubsystem<UTerraWorldSubsystem>();
        APlayerController* PC = In->GetFirstPlayerController();
        if (!G || !Terra || !Terra->IsRunning() || !PC || !PC->GetPawn()) { return true; }
        const auto Ground = [Terra](const FVector& P, float Lift) { return FVector(P.X, P.Y, Terra->Terrain().HeightAt(P.X * 0.01f, P.Y * 0.01f) * 100.f + Lift); };
        const auto Stake = [G, &Ground](const FVector& P, float Z) { G->AddGradeStake(FTransform(FVector(P.X, P.Y, Z))); };
        // Views 0..4: the area; 5..9: the road. In each: near, 10 m, 30 m, then 10 and 30 m in rain.
        const auto Show = [&](int32 V)
        {
            const float Away[5] = { 300.f, 1000.f, 3000.f, 1000.f, 3000.f }, Height[5] = { 170.f, 170.f, 340.f, 170.f, 340.f };
            const FVector Eye = Ground(Middle + FVector(-Away[V % 5], -Away[V % 5] * 0.25f, 0.f), Height[V % 5]);
            Camera->SetActorLocationAndRotation(Eye, (Ground(Middle, 0.f) - Eye).Rotation());
            PC->SetViewTarget(Camera.Get());
            G->SetWeather(V % 5 >= 3 ? 20.f : 0.f);
        };
        Time += Dt;
        PC->SetPause(false); // the title screen pauses the game
        if (Camera.IsValid()) { PC->SetViewTarget(Camera.Get()); }
        if (View < 0)
        {
            if (Time < 8.f) { return true; }
            for (const terra::MapPoi& P : Terra->Pois()) { if (P.type == terra::MapPoi::Depot) { Middle = TerraUnits::ToUE(P.pos) + FVector(4000.f, 4000.f, 0.f); } }
            G->SetTimeOfDay(10.f);
            G->ClearGradeStakes();
            const float Level = Ground(Middle, 15.f).Z;
            for (const FVector2D& C : { FVector2D(-700, -700), FVector2D(700, -600), FVector2D(800, 600), FVector2D(-600, 700), FVector2D(0, 0) }) { Stake(Middle + FVector(C.X, C.Y, 0.f), Level); }
            Camera = In->SpawnActor<ACameraActor>();
            Camera->GetCameraComponent()->SetFieldOfView(75.f);
            Camera->GetCameraComponent()->bConstrainAspectRatio = false;
            View = 0;
            Show(View);
            Time = 0.f;
            return true;
        }
        if (!bShot)
        {
            if (Time < (View % 5 == 3 ? 10.f : 3.f)) { return true; }
            const TCHAR* Names[5] = { TEXT("near"), TEXT("10m"), TEXT("30m"), TEXT("10m_rain"), TEXT("30m_rain") };
            FVector Eye; FRotator Look; PC->GetPlayerViewPoint(Eye, Look);
            UE_LOG(LogTerra, Display, TEXT("TERRA_STAKE_SHOT %d: view %s, eye %s, middle %s"), View, *GetNameSafe(PC->GetViewTarget()), *Eye.ToString(), *Middle.ToString());
            FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(View < 5 ? TEXT("area_") : TEXT("road_")) + Names[View % 5] + TEXT(".png")), false, false);
            bShot = true;
            Time = 0.f;
            return true;
        }
        if (Time < 1.f) { return true; }
        bShot = false;
        Time = 0.f;
        if (++View == 10) { UE_LOG(LogTerra, Display, TEXT("TERRA_STAKE_SHOTS done")); FPlatformMisc::RequestExit(false); return false; }
        if (View == 5)
        {
            G->ClearGradeStakes();
            for (int32 I = -1; I <= 1; ++I) { const FVector P = Middle + FVector(1400.f * I, 0.f, 0.f); Stake(P, Ground(P, 10.f).Z); }
        }
        Show(View);
        return true;
    }));
}));
#endif