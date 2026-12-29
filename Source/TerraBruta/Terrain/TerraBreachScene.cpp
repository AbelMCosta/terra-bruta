#include "Terrain/TerraBreachScene.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "DynamicRHI.h"
#include "Engine/GameViewportClient.h"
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
#include "TerraWorldSubsystem.h"
#include "Terrain/TerraTerrainActor.h"
#include "UnrealClient.h"
#include "Vehicles/TerraVehicleActor.h"

namespace
{
using terra::Vec3;
constexpr int32 kShots[] = {20, 60, 120, 240}; // s after the notch
constexpr float kView = 4.f;                    // s for each view of the untouched map
constexpr int32 kWarm = 150, kBetween = 60;     // frames drawn before the first picture and between the two cameras
double Mean(const TArray<float>& V) { double S = 0.0; for (const float X : V) { S += X; } return S / FMath::Max(V.Num(), 1); }
}

bool UTerraBreachScene::ShouldCreateSubsystem(UObject* Outer) const { FString S; return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraBreach="), S); }
TStatId UTerraBreachScene::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraBreachScene, STATGROUP_Tickables); }

void UTerraBreachScene::Aim(const Vec3& Eye, const Vec3& Target)
{
    const FVector From = TerraUnits::ToUE(Eye);
    Camera->SetActorLocationAndRotation(From, (TerraUnits::ToUE(Target) - From).Rotation());
}

void UTerraBreachScene::Shoot(const FString& Name) const { FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, Name + TEXT(".png")), false, false); }
void UTerraBreachScene::Draw(bool bOn) const { if (UGameViewportClient* V = GetWorld()->GetGameViewport()) { V->bDisableWorldRendering = !bOn; } }

Vec3 UTerraBreachScene::At(float U, float V) const
{
    const float Dx = Plan.dir == 0 ? 1.f : Plan.dir == 2 ? -1.f : 0.f, Dy = Plan.dir == 1 ? 1.f : Plan.dir == 3 ? -1.f : 0.f;
    const float X = Plan.at.x + U * Dx - V * Dy, Y = Plan.at.y + U * Dy + V * Dx;
    return Vec3(X, Y, GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain().HeightAt(X, Y));
}

// The place near the depot where the valley fits best into the ground and where no tree, rock or building stands.
bool UTerraBreachScene::FindPlace()
{
    const UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const terra::ITerrain& T = World->Terrain();
    const Vec3 Low = T.Origin(), High(Low.x + T.CellsX() * T.CellSize(), Low.y + T.CellsY() * T.CellSize(), 0.f);
    Vec3 Depot;
    for (const terra::MapPoi& P : World->Pois()) { if (P.type == terra::MapPoi::Depot) { Depot = P.pos; } }
    float Best = 1e9f;
    const terra::DamPlan Wanted = Plan;
    terra::DamPlan Found = Plan;
    for (float Y = -170.f; Y <= 170.f; Y += 10.f)
    {
        for (float X = -170.f; X <= 170.f; X += 10.f)
        {
            for (int32 Dir = 0; Dir < 4; ++Dir)
            {
                Plan.at = Vec3(Depot.x + X, Depot.y + Y, 0.f);
                Plan.dir = Dir;
                bool bInside = true;
                for (const float U : {-76.f, 66.f}) { for (const float V : {-40.f, 40.f}) { const Vec3 P = At(U, V); bInside &= P.x > Low.x && P.y > Low.y && P.x < High.x && P.y < High.y; } }
                if (!bInside) { continue; }
                float Sum = 0.f, Lake = 0.f; int32 N = 0;
                for (float U = -52.f; U <= -4.f; U += 8.f) { for (float V = -18.f; V <= 18.f; V += 6.f) { Lake += At(U, V).z; ++N; } }
                const float Level = Lake / N - 0.4f;
                for (float U = -56.f; U <= -4.f; U += 8.f) { for (float V = -20.f; V <= 20.f; V += 8.f) { Sum += FMath::Abs(At(U, V).z - Level - 0.4f) / 42.f; } }
                // Low ground beside the lake would need a high bank.
                for (float U = -62.f; U <= 0.f; U += 6.f) { for (const float V : {-28.f, 28.f}) { Sum += 0.12f * FMath::Max(0.f, Level - At(U, V).z); } }
                for (const float V : {-14.f, 0.f, 14.f}) { Sum += 0.3f * FMath::Max(0.f, Level - At(-66.f, V).z); }
                for (float V = -9.f; V <= 9.f; V += 6.f) { Sum += FMath::Max(0.f, At(40.f, V).z - Level + 2.2f) + 0.5f * FMath::Max(0.f, At(55.f, V).z - At(40.f, V).z); }
                float Bad = Sum + 0.004f * FMath::Sqrt(X * X + Y * Y);
                const auto Within = [&](const Vec3& Q, float Grow)
                {
                    const Vec3 O = At(0.f, 0.f), Ahead = At(1.f, 0.f), Side = At(0.f, 1.f);
                    const float U = (Q.x - O.x) * (Ahead.x - O.x) + (Q.y - O.y) * (Ahead.y - O.y), V = (Q.x - O.x) * (Side.x - O.x) + (Q.y - O.y) * (Side.y - O.y);
                    return U > -66.f - Grow && U < 50.f + Grow && FMath::Abs(V) < 30.f + Grow;
                };
                for (const terra::MapScatter& M : World->Scatter()) { if (Within(M.pos, 0.f)) { Bad += M.type == terra::MapScatter::Bush ? 0.05f : 0.25f; } }
                for (const terra::MapPoi& M : World->Pois()) { if (Within(M.pos, 0.6f * M.radius)) { Bad += 20.f; } }
                if (Bad < Best) { Best = Bad; Found = Plan; Found.at.z = Level; }
            }
        }
    }
    Plan = Best < 1e8f ? Found : Wanted;
    UE_LOG(LogTerra, Display, TEXT("TERRA_BREACH place %.0f, %.0f (%.0f m from the depot) level %.1f direction %d, score %.2f"), Plan.at.x, Plan.at.y, FMath::Sqrt(FMath::Square(Plan.at.x - Depot.x) + FMath::Square(Plan.at.y - Depot.y)), Plan.at.z, Plan.dir, Best);
    return Best < 1e8f;
}

void UTerraBreachScene::Prepare()
{
    const TCHAR* Line = FCommandLine::Get();
    FParse::Value(Line, TEXT("TerraBreach="), Folder);
    FParse::Value(Line, TEXT("TerraBreachUntil="), Until);
    bViews = FParse::Param(Line, TEXT("TerraBreachView"));
    bBurst = FParse::Param(Line, TEXT("TerraBreachBurst"));
    bTracks = FParse::Param(Line, TEXT("TerraBreachTracks"));
    int32 Soil = int32(terra::ESoil::Topsoil);
    FParse::Value(Line, TEXT("TerraBreachSoil="), Soil);
    Plan.soil = static_cast<terra::ESoil>(FMath::Clamp(Soil, 0, terra::kSoilCount - 1));
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    G->SetTimeOfDay(9.5f);
    G->SetWeather(0.f);
    FApp::SetFixedDeltaTime(1.0 / 60.0);
    FApp::SetUseFixedTimeStep(true);
    Camera = GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->SetFieldOfView(75.f);
    Camera->GetCameraComponent()->bConstrainAspectRatio = false;
    GetWorld()->GetFirstPlayerController()->SetViewTarget(Camera);
}

void UTerraBreachScene::Look(int32 View)
{
    const Vec3 Gap = At(0.f, 0.f);
    if (View == 0) // from below, up to the gap
    {
        Vec3 Eye = At(12.5f, 7.5f);
        Eye.z = FMath::Max(Eye.z + 1.8f, Plan.at.z + 1.9f);
        Aim(Eye, Vec3(Gap.x, Gap.y, Plan.at.z - 0.9f));
    }
    else if (View == 2) // close to the foot of the fall
    {
        Vec3 Eye = At(8.f, 4.5f);
        Eye.z = Plan.at.z - 0.1f; // fixed: the pictures are compared
        const Vec3 To = At(2.5f, 0.f);
        Aim(Eye, Vec3(To.x, To.y, Plan.at.z - 1.5f));
    }
    else // over the crest, down the flood
    {
        Vec3 Eye = At(-6.f, -8.5f);
        Eye.z = Plan.at.z + 3.6f;
        const Vec3 To = At(5.f, 1.f);
        Aim(Eye, Vec3(To.x, To.y, Plan.at.z - 1.4f));
    }
}

// A dozer drives over the yard, turns on the spot and drives on: scuffed and pressed ground with a rim.
void UTerraBreachScene::Tracks(float Dt)
{
    UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!Dozer)
    {
        for (const terra::MapPoi& P : World->Pois())
        {
            if (P.type != terra::MapPoi::Depot) { continue; }
            const float X = P.pos.x - 0.5f * P.radius, Y = P.pos.y - 0.45f * P.radius;
            Dozer = World->SpawnVehicle(ETerraVehicle::Dozer, TerraUnits::ToUE(Vec3(X, Y, World->Terrain().HeightAt(X, Y) + 0.1f)), 30.f);
        }
        if (!Dozer) { bDone = true; FPlatformMisc::RequestExitWithStatus(false, 1); return; }
    }
    const float Old = Driven;
    Driven += Dt;
    const auto Past = [Old, this](float T) { return Old < T && Driven >= T; };
    terra::VehicleInput In;
    if (Driven > 1.f && Driven < 4.f) { In.throttle = 0.7f; }
    else if (Driven < 8.f) { In.throttle = 0.5f; In.steer = 1.f; }
    else if (Driven < 11.f) { In.throttle = 0.7f; }
    else { In.brake = 1.f; }
    In.hydraulic[0] = Driven < 1.f ? 1.f : 0.f; // blade off the ground
    Dozer->Core()->SetInput(In);
    const terra::Transform M = Dozer->Core()->ModelTransform();
    const auto Eye = [&](float X, float Y, float Z) { const Vec3 Q = M.ToWorld(Vec3(X, Y, 0.f)); return Vec3(Q.x, Q.y, World->Terrain().HeightAt(Q.x, Q.y) + Z); };
    if (Driven < 12.f) { Aim(Eye(-9.f, 5.f, 3.2f), Eye(-2.f, 0.f, 0.f)); }
    if (Past(12.f)) { Shoot(TEXT("tracks_outside")); }
    if (Past(12.2f)) { Aim(Eye(-6.5f, 1.8f, 1.7f), Eye(-3.f, 0.5f, 0.f)); }
    if (Past(13.f)) { Shoot(TEXT("tracks_close")); }
    if (Past(13.2f)) { Aim(Eye(-0.4f, 0.f, 2.4f), Eye(3.f, 3.6f, 0.f)); Dozer->SetActorHiddenInGame(true); }
    if (Past(14.f)) { Shoot(TEXT("tracks_cab_height")); }
    if (Past(14.2f)) { Dozer->SetActorHiddenInGame(false); if (APawn* Pawn = Cast<APawn>(Dozer.Get())) { GetWorld()->GetFirstPlayerController()->Possess(Pawn); } GetWorld()->GetFirstPlayerController()->SetViewTarget(Dozer); Dozer->LookInCab(-32.f, 65.f); }
    if (Past(16.f)) { Shoot(TEXT("tracks_cab")); }
    if (Past(16.3f)) { bDone = true; UE_LOG(LogTerra, Display, TEXT("TERRA_BREACH done")); FPlatformMisc::RequestExitWithStatus(false, 0); }
}

void UTerraBreachScene::Tick(float Dt)
{
    Super::Tick(Dt);
    const UTerraWorldSubsystem* World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (bDone || !World || !World->IsRunning() || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    Settle += Dt;
    if (!Camera) { if (Settle > 5.f) { Prepare(); } return; }
    const auto Measure = [&] { Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles())); Game.Add(FPlatformTime::ToMilliseconds(GGameThreadTime)); };
    if (bTracks) { Tracks(Dt); return; }
    if (Frame < 0)
    {
        if (bViews && Before < 2.f * kView)
        {
            const int32 View = Before < kView ? 0 : 1;
            const float In = Before - View * kView;
            for (const terra::MapPoi& P : World->Pois())
            {
                if (P.type != (View == 0 ? terra::MapPoi::Depot : terra::MapPoi::Bog)) { continue; }
                const float X = P.pos.x - P.radius - 12.f, Y = P.pos.y - 8.f;
                Aim(Vec3(X, Y, World->Terrain().HeightAt(X, Y) + 4.f), P.pos);
                break;
            }
            if (In > 0.4f * kView) { Measure(); }
            Before += Dt;
            if (Before >= (View + 1) * kView)
            {
                Shoot(View == 0 ? TEXT("view_depot") : TEXT("view_bog"));
                UE_LOG(LogTerra, Display, TEXT("TERRA_BREACH view %d: GPU %.2f ms, game %.2f ms"), View, Mean(Gpu), Mean(Game));
                Gpu.Reset(); Game.Reset();
            }
            return;
        }
        if (!FindPlace()) { bDone = true; FPlatformMisc::RequestExitWithStatus(false, 1); return; }
        terra::ShapeDam(World->Terrain(), Plan);
        terra::NotchDam(World->Terrain(), Plan);
        Frame = 0;
        return;
    }
    if (Frame % 60 == 0) { GetWorld()->GetSubsystem<UTerraGameSubsystem>()->SetWeather(0.f); } // it would begin to rain
    // Frames, not seconds: every run is the same.
    ++Frame;
    const int32 Target = kShots[Next] * 60, First = Target - kWarm, Second = Target + kBetween;
    Draw(Frame >= First);
    Look(Frame > Target + 2 ? 1 : 0);
    for (TActorIterator<ATerraTerrainActor> It(GetWorld()); It; ++It)
    {
        ATerraTerrainActor::FCost& Cost = It->Cost;
        if (Frame == First + 60) { Cost = ATerraTerrainActor::FCost(); }
        if (Frame == Target)
        {
            const double K = 1000.0 / (Target - First - 60);
            UE_LOG(LogTerra, Display, TEXT("TERRA_BREACH meshes a frame: soil and water %.2f ms, grass %.2f, debris %.2f, dust and spray %.2f; worst %.1f and %.1f; %d drops"), Cost.Soil * K, Cost.Grass * K, Cost.Debris * K, Cost.Fx * K, Cost.WorstSoil * 1000.0, Cost.WorstGrass * 1000.0, Cost.Drops);
        }
    }
    if (Frame > First + 60 && Frame <= Target) { Measure(); }
    if (Frame == Target) { Shoot(FString::Printf(TEXT("breach_%03d_below"), kShots[Next])); }
    if (Frame == Second)
    {
        Shoot(FString::Printf(TEXT("breach_%03d_above"), kShots[Next]));
        UE_LOG(LogTerra, Display, TEXT("TERRA_BREACH %d s: GPU %.2f ms, game %.2f ms, bottom of the gap %.2f m under the lake level"), kShots[Next], Mean(Gpu), Mean(Game), Plan.at.z - At(0.f, 0.f).z);
        Gpu.Reset(); Game.Reset();
    }
    if (Frame < Second + 5) { return; }
    if (Next + 1 < UE_ARRAY_COUNT(kShots) && kShots[Next + 1] <= Until) { ++Next; return; }
    if (bBurst && Frame < Second + 5 + 45 + 8 * 9)
    {
        Look(2);
        if (const int32 Since = Frame - Second - 50; Since >= 0 && Since % 9 == 0) { Shoot(FString::Printf(TEXT("burst_%d"), Since / 9)); }
        return;
    }
    bDone = true;
    UE_LOG(LogTerra, Display, TEXT("TERRA_BREACH done"));
    FPlatformMisc::RequestExitWithStatus(false, 0);
}