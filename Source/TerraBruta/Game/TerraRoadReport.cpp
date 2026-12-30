#include "Game/TerraRoadReport.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/TerraGameSubsystem.h"
#include "Game/TerraGrade.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Soil/SoilModel.h"
#include "TerraWorldSubsystem.h"
#include "Terrain/TerraGrains.h"
#include "Vehicles/TerraVehicleActor.h"

namespace { constexpr float Lanes[] = {-1.7f, -0.6f, 0.6f, 1.7f}; constexpr int32 Passes = 4; }

bool UTerraRoadReport::ShouldCreateSubsystem(UObject* Outer) const { int32 S = 0; return Super::ShouldCreateSubsystem(Outer) && FParse::Value(FCommandLine::Get(), TEXT("TerraRoadReport="), S); }
TStatId UTerraRoadReport::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraRoadReport, STATGROUP_Tickables); }

void UTerraRoadReport::Table(const TCHAR* When)
{
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    const terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    for (const FTerraMission& M : G->Missions())
    {
        if (M.State == ETerraMissionState::Active) { UE_LOG(LogTerra, Display, TEXT("TERRA_ROAD %s mission %s %.0f%%: %s"), When, *M.Id.ToString(), 100.f * M.Progress, *M.Objective.ToString().Replace(TEXT("\n"), TEXT(" | "))); }
    }
    FTerraRoadCheck C;
    float Metres = 0.f;
    const float Part = G->MeasureRoad(G->PoiLocation(terra::MapPoi::OreDeposit), G->PoiLocation(terra::MapPoi::Crusher), false, Metres, &C);
    UE_LOG(LogTerra, Display, TEXT("TERRA_ROAD %s: part %.3f, good %.0f m, loose %.0f soaked %.0f steep %.0f uneven %.0f water %.0f, mean compaction %.2f, ends %.0f / %.0f m"), When, Part, Metres, C.Loose, C.Soaked, C.Steep, C.Uneven, C.Wet, C.Compaction, C.FromStart, C.FromEnd);
    const TArray<FTerraGradePoint>& L = G->Grade->Line;
    for (int32 I = 0; I + 4 < L.Num(); I += 8)
    {
        const FVector3f P = L[I].Pos, Q = L[I + 4].Pos;
        const FVector2f D = FVector2f(Q.X - P.X, Q.Y - P.Y).GetSafeNormal();
        FString Row;
        float Lo = 1.e9f, Hi = -1.e9f;
        for (float S = -2.5f; S <= 2.5f; S += 1.25f)
        {
            const terra::TerrainSample K = T.Sample(P.X - D.Y * S, P.Y + D.X * S);
            Row += FString::Printf(TEXT(" s%d m%.2f c%.2f/%.2f;"), int32(K.soil), K.moisture, K.compaction, terra::PackedCompaction(K.soil, K.moisture, 4.e5f));
            Lo = FMath::Min(Lo, K.height + S * FMath::Tan(L[I].Bank)); Hi = FMath::Max(Hi, K.height + S * FMath::Tan(L[I].Bank));
        }
        const float Slope = (T.HeightAt(Q.X, Q.Y) - T.HeightAt(P.X, P.Y)) / FMath::Max(0.1f, FVector2f(Q.X - P.X, Q.Y - P.Y).Size());
        UE_LOG(LogTerra, Display, TEXT("TERRA_ROAD   %3d %s%s across %.2f slope %.2f off %.2f"), I, C.Bad.IsValidIndex(I / 4) && C.Bad[I / 4] ? TEXT("BAD ") : TEXT("ok  "), *Row, Hi - Lo, Slope, T.HeightAt(P.X, P.Y) - P.Z);
    }
}

void UTerraRoadReport::Spikes(const TCHAR* When)
{
    // What rose since the first look, and by how much it stands over the ground 1.25 m around it.
    const terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    const terra::Vec3 O = T.Origin();
    const float Cell = T.CellSize();
    const int32 Nx = T.CellsX(), Ny = T.CellsY();
    const bool bFirst = Before.Num() == 0;
    if (bFirst) { Before.SetNumUninitialized(Nx * Ny); }
    float Rose = 0.f, Stands = 0.f, X1 = 0.f, Y1 = 0.f;
    int32 Raised = 0;
    for (int32 Y = 6; Y < Ny - 6; ++Y) for (int32 X = 6; X < Nx - 6; ++X)
    {
        const float Px = O.x + X * Cell, Py = O.y + Y * Cell, H = T.HeightAt(Px, Py);
        if (bFirst) { Before[Y * Nx + X] = H; continue; }
        const float Up = H - Before[Y * Nx + X];
        if (Up < 0.25f) { continue; }
        ++Raised;
        if (Up <= Rose) { continue; }
        float Ring = 0.f;
        for (int32 K = 0; K < 8; ++K) { Ring += 0.125f * T.HeightAt(Px + 1.25f * FMath::Cos(K * UE_PI / 4.f), Py + 1.25f * FMath::Sin(K * UE_PI / 4.f)); }
        Rose = Up; Stands = H - Ring; X1 = Px; Y1 = Py;
    }
    if (const UTerraGrains* Loose = GetWorld()->GetSubsystem<UTerraGrains>(); !bFirst && Loose && Loose->Core())
    {
        float Up = 0.f, Gx = 0.f, Gy = 0.f, Volume = 0.f;
        int32 High = 0;
        const std::vector<terra::Grain>& All = Loose->Core()->Grains();
        for (const terra::Grain& Q : All)
        {
            Volume += 4.19f * Q.radius * Q.radius * Q.radius;
            const int32 X = FMath::Clamp(FMath::RoundToInt((Q.pos.x - O.x) / Cell), 0, Nx - 1), Y = FMath::Clamp(FMath::RoundToInt((Q.pos.y - O.y) / Cell), 0, Ny - 1);
            const float Over = Q.pos.z - Before[Y * Nx + X];
            High += Over > 0.4f && terra::LengthSq(Q.vel) < 0.25f;
            if (Over > Up && terra::LengthSq(Q.vel) < 0.25f) { Up = Over; Gx = Q.pos.x; Gy = Q.pos.y; }
        }
        UE_LOG(LogTerra, Display, TEXT("TERRA_SPIKE   grains %d, %.2f m3, %d lie over 0.4 m, highest %.2f m at %.1f %.1f"), int32(All.size()), Volume, High, Up, Gx, Gy);
    }
    if (Rose > 0.f)
    {
        FString Row;
        for (float S = -3.f; S <= 3.01f; S += 0.25f) { const terra::TerrainSample K = T.Sample(X1 + S, Y1); Row += FString::Printf(TEXT(" %.2f/%d/%.2f"), K.height, int32(K.soil), K.looseDepth); }
        UE_LOG(LogTerra, Display, TEXT("TERRA_SPIKE   across (height/soil/loose):%s"), *Row);
    }
    const terra::TerrainSample At = T.Sample(X1, Y1);
    UE_LOG(LogTerra, Display, TEXT("TERRA_SPIKE %s: highest rise %.2f m at %.1f %.1f, %.2f m over its surroundings, soil %d moisture %.2f water %.2f; %.1f m2 rose over 0.25 m"), When, Rose, X1, Y1, Stands, int32(At.soil), At.moisture, At.waterDepth, Raised * Cell * Cell);
}

void UTerraRoadReport::Mire(float Dt)
{
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    const terra::ITerrain& T = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->Terrain();
    if (!Roller.IsValid())
    {
        int32 Kind = 0;
        FParse::Value(FCommandLine::Get(), TEXT("TerraMire="), Kind);
        FParse::Value(FCommandLine::Get(), TEXT("TerraMireWay="), MireWay);
        for (TActorIterator<ATerraVehicleActor> It(GetWorld()); It; ++It)
        {
            const terra::Vec3 P = It->Core()->ModelTransform().pos;
            const terra::TerrainSample K = T.Sample(P.x, P.y);
            UE_LOG(LogTerra, Display, TEXT("TERRA_SPIKE saved machine %d at %.1f %.1f %.2f, ground %.2f soil %d moisture %.2f water %.2f%s"), int32(It->VehicleType), P.x, P.y, P.z, K.height, int32(K.soil), K.moisture, K.waterDepth, It->IsPlayerControlled() ? TEXT(", driven") : TEXT(""));
        }
        Spikes(TEXT("before"));
        // -TerraMire=9: the machine he sat in when the game was saved, where it stands.
        if (Kind == 9) { Roller = Cast<ATerraVehicleActor>(GetWorld()->GetFirstPlayerController()->GetPawn()); bDone = !Roller.IsValid(); if (Roller.IsValid()) { Roller->SetActorTickEnabled(false); } return; }
        const FVector Bog = G->PoiLocation(terra::MapPoi::Bog);
        Roller = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->SpawnVehicle(ETerraVehicle(Kind), G->GroundAt(Bog, 0.1f), 0.f);
        // The player sits next to it: loose grains are only simulated near the player.
        if (APawn* P = GetWorld()->GetFirstPlayerController()->GetPawn()) { P->SetActorLocation(G->GroundAt(Bog + FVector(0.0, 900.0, 0.0), 1.f)); }
        return;
    }
    MireTime += Dt;
    // Ways to struggle: 0 tool resting, 1 tool pressed down going forward and lifted going back, 2 the other way round, 3 levelling on.
    const bool bAhead = (int32(MireTime / 4.f) & 1) == 0;
    terra::VehicleInput In;
    In.throttle = bAhead ? 1.f : -1.f;
    In.steer = int32(MireTime / 4.f) % 6 == 5 ? 0.5f : 0.f;
    if (MireWay == 1 || MireWay == 2) { In.hydraulic[0] = bAhead == (MireWay == 1) ? -1.f : 1.f; In.hydraulic[1] = bAhead ? 0.4f : -0.4f; }
    const terra::Vec3 P = Roller->Core()->ModelTransform().pos;
    if (MireWay == 3)
    {
        if (MireTime <= Dt) { HeldAt = P.z; }
        In.autoGrade = true;
        In.gradePoint = terra::Vec3(P.x, P.y, HeldAt);
        In.gradeNormal = terra::Vec3(0.f, 0.f, 1.f);
    }
    Roller->Core()->SetFuel(1.f);
    Roller->Core()->SetInput(MireWay == 4 ? terra::VehicleInput() : In); // 4: nobody touches the levers
    if (MireTime < 12.f * (MireStep + 1)) { return; }
    ++MireStep;
    Spikes(*FString::Printf(TEXT("after %.0f s, machine at %.1f %.1f %.2f slip %.2f"), MireTime, P.x, P.y, P.z, Roller->Core()->Telemetry().slip));
    if (MireStep >= 6) { bDone = true; FPlatformMisc::RequestExitWithStatus(false, 0); }
}

void UTerraRoadReport::Place()
{
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    const TArray<FTerraGradePoint>& L = G->Grade->Line;
    const FVector P = FVector(L[First].Pos) * 100.0, Q = FVector(L[FMath::Min(First + 8, Last)].Pos) * 100.0;
    const FVector D = (Q - P).GetSafeNormal2D();
    Lane = Lanes[Pass % UE_ARRAY_COUNT(Lanes)];
    const FVector At = G->GroundAt(P + FVector(-D.Y, D.X, 0.0) * (Lane * 100.0), 0.15f);
    if (!Roller.IsValid()) { Roller = GetWorld()->GetSubsystem<UTerraWorldSubsystem>()->SpawnVehicle(ETerraVehicle::Compactor, At, float(D.Rotation().Yaw)); }
    else { Roller->Core()->Teleport(TerraUnits::ToCore(FTransform(D.Rotation(), At))); }
    Next = First;
    Stuck = 0.f;
}

void UTerraRoadReport::Tick(float Dt)
{
    Super::Tick(Dt);
    UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (bDone || !W || !W->IsRunning() || !PC || !PC->GetPawn()) { return; }
    if (GetWorld()->IsPaused()) { UGameplayStatics::SetGamePaused(this, false); return; }
    UTerraGameSubsystem* G = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    Settle += Dt;
    if (Settle < 3.f) { return; }
    const auto End = [this](int32 Code) { UE_LOG(LogTerra, Display, TEXT("TERRA_ROAD done")); bDone = true; FPlatformMisc::RequestExitWithStatus(false, uint8(Code)); };
    if (!bLoaded)
    {
        int32 Slot = 0;
        FParse::Value(FCommandLine::Get(), TEXT("TerraRoadReport="), Slot);
        bLoaded = true;
        if (!G->LoadGame(Slot)) { UE_LOG(LogTerra, Error, TEXT("TERRA_ROAD could not load")); End(1); }
        return;
    }
    if (Settle < 6.f) { return; }
    if (FCString::Stristr(FCommandLine::Get(), TEXT("TerraMire="))) { Mire(Dt); return; }
    const TArray<FTerraGradePoint>& L = G->Grade->Line;
    if (Pass == 0 && !Roller.IsValid())
    {
        UE_LOG(LogTerra, Display, TEXT("TERRA_ROAD %d stakes, %d points, rain %.1f"), G->GradeStakes().Num(), L.Num(), W->Terrain().Rain());
        if (L.Num() < 12) { End(1); return; }
        Table(TEXT("as saved"));
        Last = L.Num() - 1;
        Place();
        return;
    }
    if (!Roller.IsValid() || !Roller->Core()) { End(1); return; }
    terra::IVehicle& V = *Roller->Core();
    const terra::Transform X = V.ModelTransform();
    const FVector2f At(X.pos.x, X.pos.y);
    const auto On = [&](int32 I) { const FVector3f P = L[I].Pos, Q = L[FMath::Min(I + 1, Last)].Pos, O = L[FMath::Max(I - 1, 0)].Pos; const FVector2f D = FVector2f(Q.X - O.X, Q.Y - O.Y).GetSafeNormal(); return FVector2f(P.X - D.Y * Lane, P.Y + D.X * Lane); };
    while (Next < Last && FVector2f::Distance(On(Next), At) < 5.f) { ++Next; Stuck = 0.f; }
    const terra::Vec3 F = X.rot.Rotate({1.f, 0.f, 0.f});
    const FVector2f To = On(Next) - At;
    const float Off = FMath::Atan2(F.x * To.Y - F.y * To.X, F.x * To.X + F.y * To.Y);
    terra::VehicleInput In;
    In.throttle = FMath::Clamp((1.8f - V.Telemetry().speed) * 1.5f, 0.f, 1.f);
    In.steer = FMath::Clamp(Off * 2.f, -1.f, 1.f);
    In.toolAction = true;
    V.SetFuel(1.f);
    V.SetInput(In);
    Stuck += Dt;
    if (Next < Last && Stuck < 12.f) { return; }
    FTerraRoadCheck C;
    float Metres = 0.f;
    const float Part = G->MeasureRoad(G->PoiLocation(terra::MapPoi::OreDeposit), G->PoiLocation(terra::MapPoi::Crusher), false, Metres, &C);
    UE_LOG(LogTerra, Display, TEXT("TERRA_ROAD pass %d lane %+.1f %s at point %d of %d: part %.3f, loose %.0f soaked %.0f steep %.0f uneven %.0f water %.0f, mean compaction %.2f"), Pass + 1, Lane, Next < Last ? TEXT("STUCK") : TEXT("through"), Next, Last, Part, C.Loose, C.Soaked, C.Steep, C.Uneven, C.Wet, C.Compaction);
    if (Next < Last && Next + 8 < Last && Stuck >= 12.f) { First = Next + 4; Place(); First = 0; return; } // over the obstacle and on
    if (++Pass >= Passes) { Table(TEXT("rolled")); End(0); return; }
    Place();
}
