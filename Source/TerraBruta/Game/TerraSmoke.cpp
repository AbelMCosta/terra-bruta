// -TerraSmoke: scripted session that exercises every machine, the soil, selling and saving, then exits.
#include "Game/TerraGameSubsystem.h"

#include "Engine/World.h"
#include "Game/TerraGrade.h"
#include "Game/TerraSoil.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleActor.h"

struct FTerraSmoke : public terra::ISubstepListener
{
    int32 Phase = 0;
    int32 Type = 0;
    float Time = 0.f;
    terra::Vec3 Start;
    TWeakObjectPtr<ATerraVehicleActor> Vehicle;
    terra::VehicleInput Input;
    bool bDriving = false;

    // Re-applies the scripted input every substep, whatever the actor wrote in between.
    virtual void PreSubstep(float) override
    {
        ATerraVehicleActor* V = Vehicle.Get();
        if (bDriving && V && V->Core()) { V->Core()->SetInput(Input); }
    }
};

// Stakes join by where they stand, not by when they were placed, and a short stretch beside long ones neither loops nor dips.
static FString CheckStakes()
{
    TArray<FTransform> Stakes;
    const auto Add = [&Stakes](float X, float Y, float Z) { const FVector P = FVector(X, Y, Z) * 100.0; const int32 At = TerraGradeLine::Place(Stakes, P); Stakes.Insert(FTransform(P), At); return At; };
    for (float X : { 0.f, 30.f, 60.f, 90.f }) { Add(X, 0.f, 2.f); }
    if (Add(5.f, 1.f, 2.f) != 1) { return TEXT("a stake near the beginning does not join there"); }
    if (Add(-6.f, 2.f, 2.f) != 0) { return TEXT("a stake before the beginning does not extend it"); }
    if (Add(97.f, 0.f, 2.f) != 6) { return TEXT("a stake after the end does not extend it"); }
    if (Add(62.f, -2.f, 1.f) != 5) { return TEXT("a stake near the middle does not join there"); }
    TArray<FTerraGradePoint> Line;
    TerraGradeLine::Build(Stakes, Line);
    for (int32 I = 0; I < Line.Num(); ++I)
    {
        if (Line[I].Pos.Z < 0.99f || Line[I].Pos.Z > 2.01f) { return FString::Printf(TEXT("the staked surface leaves the stakes: %.2f m at %.1f"), Line[I].Pos.Z, Line[I].Pos.X); }
        if (I > 0 && Line[I].Pos.X < Line[I - 1].Pos.X - 0.02f) { return FString::Printf(TEXT("the staked line turns back at %.1f"), Line[I].Pos.X); }
    }
    // The road above marks no area; six stakes close together do, and in any order the same one.
    TArray<FTerraGradeTriangle> Area;
    TArray<FTransform> Row;
    for (float X : { 0.f, 20.f, 40.f, 60.f }) { Row.Add(FTransform(FVector(X, X * 0.05f, 2.f) * 100.0)); }
    TerraGradeLine::Build(Row, Line);
    TerraGradeLine::BuildArea(Row, Line, Area);
    if (Area.Num() != 0) { return TEXT("stakes in a row mark an area"); }
    const FVector Pad[6] = { { 0, 0, 1 }, { 20, 0, 1 }, { 20, 16, 2.6 }, { 0, 16, 2.6 }, { 11, 7, 1.7 }, { 60, 0, 1 } }; // 1 in 10 up towards Y; the last leads away as a road
    for (int32 Turn = 0; Turn < 24; ++Turn)
    {
        Stakes.Reset();
        TArray<int32> Left = { 0, 1, 2, 3, 4, 5 };
        for (int32 Seed = Turn * 31 + 7; Left.Num() > 0; Seed /= 2) { const int32 K = Seed % Left.Num(); const FVector P = Pad[Left[K]] * 100.0; Left.RemoveAt(K); Stakes.Insert(FTransform(P), TerraGradeLine::Place(Stakes, P)); }
        TerraGradeLine::Build(Stakes, Line);
        TerraGradeLine::BuildArea(Stakes, Line, Area);
        terra::Vec3 At, Up;
        for (float X = 0.5f; X < 20.f; X += 1.f)
        {
            for (float Y = 0.5f; Y < 16.f; Y += 1.f)
            {
                if (!TerraGradeLine::SampleArea(Area, terra::Vec3(X, Y, 0.f), At, Up) || FMath::Abs(At.z - 1.f - 0.1f * Y) > 0.01f || FMath::Abs(Up.y + 0.0995f) > 0.001f) { return FString::Printf(TEXT("the staked area is wrong at %.1f, %.1f in order %d"), X, Y, Turn); }
            }
        }
        if (TerraGradeLine::SampleArea(Area, terra::Vec3(10.f, 20.f, 0.f), At, Up) || TerraGradeLine::SampleArea(Area, terra::Vec3(40.f, 0.f, 0.f), At, Up)) { return TEXT("the staked area reaches too far"); }
    }
    return FString();
}

void UTerraGameSubsystem::TickSmoke(float Dt)
{
    if (!Smoke)
    {
        Smoke = MakeShared<FTerraSmoke>();
        World()->Sim().AddListener(Smoke.Get());
        return;
    }
    FTerraSmoke& S = *Smoke;
    if (S.Phase < 0) { return; }
    S.Time += Dt;

    auto Finish = [this, &S](const FString& Failure)
    {
        S.Phase = -1;
        World()->Sim().RemoveListener(&S);
        if (Failure.IsEmpty()) { UE_LOG(LogTerra, Display, TEXT("TERRA_SMOKE PASS")); }
        else { UE_LOG(LogTerra, Error, TEXT("TERRA_SMOKE FAIL: %s"), *Failure); }
        FPlatformMisc::RequestExitWithStatus(false, static_cast<uint8>(Failure.IsEmpty() ? 0 : 1));
    };
    auto Next = [&S](int32 Phase) { S.Phase = Phase; S.Time = 0.f; };

    terra::ITerrain& T = World()->Terrain();
    const FVector Test = PoiLocation(terra::MapPoi::Depot) + FVector(4000.f, 4000.f, 0.f);

    if (S.Phase == 0)   // settle
    {
        if (S.Time <= 2.f) { return; }
        const FString Wrong = CheckStakes();
        if (!Wrong.IsEmpty()) { Finish(Wrong); return; }
        Next(1);
    }
    else if (S.Phase == 1)   // spawn the next machine
    {
        ATerraVehicleActor* V = World()->SpawnVehicle(static_cast<ETerraVehicle>(S.Type), GroundAt(Test, 0.1f), 0.f);
        if (!V || !V->Core()) { Finish(FString::Printf(TEXT("could not spawn machine %d"), S.Type)); return; }
        S.Vehicle = V;
        S.Input = terra::VehicleInput();
        S.bDriving = true;
        Next(2);
    }
    else if (S.Phase == 2)   // settle, then drive and work the hydraulics
    {
        ATerraVehicleActor* V = S.Vehicle.Get();
        if (!V || !V->Core()) { Finish(TEXT("machine disappeared")); return; }
        const terra::Vec3 P = V->Core()->ModelTransform().pos;
        if (!FMath::IsFinite(P.x) || !FMath::IsFinite(P.y) || !FMath::IsFinite(P.z)) { Finish(FString::Printf(TEXT("machine %d position not finite"), S.Type)); return; }
        if (S.Time < 1.5f) { S.Start = P; return; }
        S.Input.throttle = 0.8f;
        const float Work = S.Time < 3.f ? 1.f : -1.f;
        S.Input.hydraulic[0] = Work;
        S.Input.hydraulic[1] = Work;
        if (S.Time < 6.f) { return; }
        const float Moved = terra::Length(P - S.Start);
        UE_LOG(LogTerra, Display, TEXT("Smoke: machine %d moved %.2f m"), S.Type, Moved);
        if (S.Type != static_cast<int32>(ETerraVehicle::Trailer) && Moved < 0.3f) { Finish(FString::Printf(TEXT("machine %d did not move"), S.Type)); return; }
        S.bDriving = false;
        DestroyVehicle(V);
        ++S.Type;
        Next(S.Type < static_cast<int32>(ETerraVehicle::Count) ? 1 : 3);
    }
    else if (S.Phase == 3)   // dig and dump, checking mass conservation
    {
        const FVector At = Test + FVector(2000.f, 0.f, 0.f);
        const double Before = T.TotalMass();
        const float Z = T.HeightAt(float(At.X * 0.01), float(At.Y * 0.01)) - 0.3f;
        const float X = float(At.X * 0.01), Y = float(At.Y * 0.01);
        terra::EdgeStroke E;
        E.prevA = terra::Vec3(X, Y - 1.f, Z);
        E.prevB = terra::Vec3(X, Y + 1.f, Z);
        E.currA = terra::Vec3(X + 1.5f, Y - 1.f, Z);
        E.currB = terra::Vec3(X + 1.5f, Y + 1.f, Z);
        E.facing = terra::Vec3(1.f, 0.f, 0.f);
        E.capacity = 3.f;
        const terra::EdgeResult R = T.CutEdge(E);
        if (R.picked.Total() <= 0.f) { Finish(TEXT("digging picked up nothing")); return; }
        const double Dug = Before - T.TotalMass();
        T.Deposit(TerraUnits::ToCore(GroundAt(At + FVector(600.f, 0.f, 0.f))), 1.5f, R.picked);
        const double Drift = FMath::Abs(T.TotalMass() - Before);
        const double Tolerance = 0.05 * R.picked.Mass() + 5.0;
        UE_LOG(LogTerra, Display, TEXT("Smoke: dug %.0f kg, drift after dumping %.1f kg"), Dug, Drift);
        if (Dug <= 0.0 || Drift > Tolerance) { Finish(TEXT("soil mass not conserved")); return; }
        Next(4);
    }
    else if (S.Phase == 4)   // sell
    {
        terra::SoilLoad Ore;
        Ore.volume[static_cast<int32>(terra::ESoil::IronOre)] = 2.f;
        const int32 Had = Balance;
        if (SellLoad(Ore) <= 0 || Balance <= Had) { Finish(TEXT("selling ore paid nothing")); return; }
        Next(5);
    }
    else if (S.Phase == 5)   // save, disturb, load
    {
        constexpr int32 Slot = 9;
        const int32 Money0 = Balance;
        const int32 Fleet0 = NumMachines();
        const double Mass0 = T.TotalMass();
        if (!SaveGame(Slot)) { Finish(TEXT("save failed")); return; }
        Balance += 1234;
        terra::SoilLoad Extra;
        Extra.volume[static_cast<int32>(terra::ESoil::Sand)] = 1.f;
        T.Deposit(TerraUnits::ToCore(GroundAt(Test)), 1.f, Extra);
        if (!LoadGame(Slot)) { Finish(TEXT("load failed")); return; }
        if (Balance != Money0) { Finish(TEXT("money differs after load")); return; }
        if (NumMachines() != Fleet0) { Finish(TEXT("machine count differs after load")); return; }
        if (FMath::Abs(T.TotalMass() - Mass0) > 100.0) { Finish(TEXT("terrain differs after load")); return; }
        // A damaged file opens the copy before it; a file of a later version is refused and changes nothing.
        const FString Path = FPaths::ProjectSavedDir() / TEXT("SaveGames") / FString::Printf(TEXT("terra_%d.tbs"), Slot);
        TArray<uint8> File;
        if (!SaveGame(Slot) || !FFileHelper::LoadFileToArray(File, *Path) || File.Num() < 16) { Finish(TEXT("second save failed")); return; }
        TArray<uint8> Half = File;
        Half.SetNum(File.Num() / 2);
        Balance += 1234;
        if (!FFileHelper::SaveArrayToFile(Half, *Path) || !LoadGame(Slot) || Balance != Money0) { Finish(TEXT("a damaged save did not open its copy")); return; }
        TArray<uint8> Later = File;
        Later[4] = 99;   // the version follows the four bytes of the mark
        Balance += 1234;
        const bool bRefused = FFileHelper::SaveArrayToFile(Later, *Path) && FFileHelper::SaveArrayToFile(Later, *(Path + TEXT(".bak"))) && !LoadGame(Slot) && Balance == Money0 + 1234;
        Balance = Money0;
        if (!bRefused) { Finish(TEXT("a save of a later version was not refused")); return; }
        Finish(FString());
    }
}
