// Missions: every objective is measured from the simulation state.
#include "Game/TerraGameSubsystem.h"

#include "Engine/World.h"
#include "Game/TerraGrade.h"
#include "GameFramework/PlayerController.h"
#include "Physics/TerraPropsActor.h"
#include "Soil/SoilModel.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraKeys.h"
#include "Vehicles/TerraVehicleActor.h"

#define LOCTEXT_NAMESPACE "TerraMissions"

namespace TerraMissionDefs
{
enum : int32 { Clear, Haul, Ore, Drain, Crush, Bike, Jump, Rescue, Num };

// Asks the props, which also know the distant trees that have no physics body.
bool TreeStanding(const ATerraPropsActor* Props, const FVector& Base) { return Props && Props->StandingTrees(Base, 60.f) > 0; }

double WaterVolume(const terra::ITerrain& T, const FVector& Centre, float Radius)
{
    const terra::Vec3 C = TerraUnits::ToCore(Centre);
    double V = 0.0;
    for (float Y = -Radius; Y <= Radius; Y += 1.f)
    {
        for (float X = -Radius; X <= Radius; X += 1.f)
        {
            if (X * X + Y * Y <= Radius * Radius) { V += T.Sample(C.x + X, C.y + Y).waterDepth; }
        }
    }
    return V;   // one square metre per sample
}
}

void UTerraGameSubsystem::BuildMissions()
{
    using namespace TerraMissionDefs;
    MissionList.Reset();
    MissionData.Reset();
    auto Add = [this](const TCHAR* Id, const FText& Title, const FText& Desc, int32 Reward)
    {
        FTerraMission M;
        M.Id = Id; M.Title = Title; M.Description = Desc; M.Objective = Desc; M.Reward = Reward;
        MissionList.Add(M);
        MissionData.AddDefaulted();
    };
    Add(TEXT("Clear"), LOCTEXT("ClearT", "Abrir caminho"), LOCTEXT("ClearD", "Derruba as árvores marcadas no traçado da futura estrada."), 6000);
    Add(TEXT("Haul"), LOCTEXT("HaulT", "Estrada de transporte"), LOCTEXT("HaulD", "Com estacas, constrói uma estrada do jazigo à britadeira: 5 m de largura, subidas até 12 % e piso calcado a 60 %. O cilindro é emprestado."), 18000);
    Add(TEXT("Ore"), LOCTEXT("OreT", "Primeiro minério"), LOCTEXT("OreD", "Entrega 10 toneladas de minério no ponto de venda."), 8000);
    Add(TEXT("Drain"), LOCTEXT("DrainT", "Drenar o pântano"), LOCTEXT("DrainD", "Retira a água do pântano com bombas ou valas."), 12000);
    Add(TEXT("Crush"), LOCTEXT("CrushT", "Brita para a estrada"), LOCTEXT("CrushD", "Passa 8 m³ de rocha pela britadeira e cobre com brita 30 m de um traçado de estacas."), 14000);
    Add(TEXT("Bike"), LOCTEXT("BikeT", "Pista de motocross"), LOCTEXT("BikeD", "Molda uma pista na zona assinalada, marca-a com 5 ou mais estacas e faz uma volta de mota."), 9000);
    Add(TEXT("Jump"), LOCTEXT("JumpT", "Salto do precipício"), LOCTEXT("JumpD", "Salta do precipício com o camião articulado: 8 m e 0,7 s no ar. O camião é emprestado."), 7000);
    Add(TEXT("Rescue"), LOCTEXT("RescueT", "Resgate no lodo"), LOCTEXT("RescueD", "Há uma pá carregadora atolada e sem combustível. Prende a corrente e reboca-a para terra firme."), 10000);
    check(MissionList.Num() == Num);
}

void UTerraGameSubsystem::SetObjective(int32 Index, const FText& Text, float Progress)
{
    FTerraMission& M = MissionList[Index];
    Progress = FMath::Clamp(Progress, 0.f, 1.f);
    if (M.Objective.ToString() == Text.ToString() && FMath::IsNearlyEqual(M.Progress, Progress, 0.005f)) { return; }
    M.Objective = Text;
    M.Progress = Progress;
    OnMissionsChanged.Broadcast();
}

bool UTerraGameSubsystem::StartMission(FName Id)
{
    using namespace TerraMissionDefs;
    const int32 I = MissionList.IndexOfByPredicate([Id](const FTerraMission& M) { return M.Id == Id; });
    if (I == INDEX_NONE || !Running()) { return false; }
    FTerraMission& M = MissionList[I];
    // The race can be repeated for a better time.
    if (M.State == ETerraMissionState::Active || (M.State == ETerraMissionState::Completed && I != Bike)) { return false; }
    FTerraMissionData& D = MissionData[I];
    D = FTerraMissionData();
    const terra::ITerrain& T = World()->Terrain();
    float Radius = 10.f;

    if (I == Clear)
    {
        const FVector A = PoiLocation(terra::MapPoi::Depot);
        const FVector B = PoiLocation(terra::MapPoi::OreDeposit);
        TArray<TPair<double, FVector>> Trees;
        for (const terra::MapScatter& S : World()->Scatter())
        {
            if (S.type != terra::MapScatter::Pine && S.type != terra::MapScatter::Birch) { continue; }
            const FVector P = TerraUnits::ToUE(S.pos);
            if (FVector::Dist2D(P, A) < 1500.0 || !TreeStanding(Props(), P)) { continue; }
            const double Dist = FMath::PointDistToSegment(FVector(P.X, P.Y, 0), FVector(A.X, A.Y, 0), FVector(B.X, B.Y, 0));
            Trees.Emplace(Dist, P);
        }
        Trees.Sort([](const TPair<double, FVector>& L, const TPair<double, FVector>& R) { return L.Key < R.Key; });
        for (int32 K = 0; K < FMath::Min(15, Trees.Num()); ++K) { D.Points.Add(Trees[K].Value); }
        if (D.Points.Num() == 0) { Notify(LOCTEXT("NoTrees", "Não há árvores para derrubar."), true); return false; }
        M.Location = D.Points[0];
    }
    else if (I == Haul) { M.Location = GroundAt(PoiLocation(terra::MapPoi::OreDeposit)); }
    else if (I == Ore)
    {
        D.Baseline = OreSoldKg;
        M.Location = PoiLocation(terra::MapPoi::SellPoint);
    }
    else if (I == Drain)
    {
        M.Location = PoiLocation(terra::MapPoi::Bog, &Radius);
        D.Baseline = WaterVolume(T, M.Location, Radius);
        if (D.Baseline < 30.0)
        {
            World()->Terrain().AddWater(TerraUnits::ToCore(M.Location), Radius * 0.6f, float(60.0 - D.Baseline));
            D.Baseline = FMath::Max(1.0, WaterVolume(T, M.Location, Radius));
        }
    }
    else if (I == Crush)
    {
        D.Baseline = CrushedM3;
        M.Location = PoiLocation(terra::MapPoi::Crusher);
    }
    else if (I == Bike)
    {
        const FVector Site = PoiLocation(terra::MapPoi::TrackSite, &Radius);
        M.Location = Site;
        for (float Y = -Radius; Y <= Radius; Y += 2.f)
        {
            for (float X = -Radius; X <= Radius; X += 2.f)
            {
                D.Points.Add(Site + FVector(X * 100.f, Y * 100.f, 0.f));
                D.Values.Add(T.HeightAt(float(Site.X * 0.01) + X, float(Site.Y * 0.01) + Y));
            }
        }
    }
    else if (I == Jump) { M.Location = PoiLocation(terra::MapPoi::Cliff); }
    else if (I == Rescue)
    {
        const FVector Bog = PoiLocation(terra::MapPoi::Bog);
        ATerraVehicleActor* V = World()->SpawnVehicle(ETerraVehicle::WheelLoader, GroundAt(Bog, 0.1f), 0.f);
        if (!V || !V->Core()) { return false; }
        V->Core()->SetFuel(0.f);
        MissionVehicles.Add(V);
        D.Points.Add(Bog);
        M.Location = Bog;
    }
    M.State = ETerraMissionState::Active;
    M.Progress = 0.f;
    OnMissionsChanged.Broadcast();
    Notify(FText::Format(LOCTEXT("Started", "Missão iniciada: {0}"), M.Title));
    return true;
}

// A machine that a mission needs and the player does not own: on loan while the mission runs.
void UTerraGameSubsystem::Lend(ETerraVehicle Type, bool bActive, const FText& Arrived, const FText& Returned)
{
    ATerraVehicleActor* Lent = nullptr;
    bool bOwns = false;
    for (const TWeakObjectPtr<ATerraVehicleActor>& V : World()->Vehicles())
    {
        if (!V.IsValid() || V->VehicleType != Type) { continue; }
        if (MissionVehicles.Contains(V)) { Lent = V.Get(); } else { bOwns = true; }
    }
    if (bActive && !Lent && !bOwns)
    {
        ATerraVehicleActor* V = DeliverVehicle(Type);
        if (!V || !V->Core()) { return; }
        V->Core()->SetFuel(1.f);
        MissionVehicles.Add(V);
        Delivered = V;
        Notify(Arrived);
    }
    else if (!bActive && Lent && !Lent->Driver())
    {
        DestroyVehicle(Lent);
        Notify(Returned);
    }
}
void UTerraGameSubsystem::CompleteMission(int32 Index)
{
    FTerraMission& M = MissionList[Index];
    M.State = ETerraMissionState::Completed;
    M.Progress = 1.f;
    M.Objective = LOCTEXT("Done", "Concluída.");
    M.Location = FVector::ZeroVector;
    Notify(FText::Format(LOCTEXT("Completed", "Missão concluída: {0}"), M.Title));
    Earn(M.Reward, M.Title);
    M.Reward = 0;   // paid once
    OnMissionsChanged.Broadcast();
}

// How far the staked road is done, 0..1; -1 when there is no usable trace. Every pass of the roller counts: each of the five
// points across a stretch gives its share, from half the compaction asked for up to all of it. Slope, bumps and water halve it.
float UTerraGameSubsystem::MeasureRoad(const FVector& From, const FVector& To, bool bNeedGravel, float& OutGoodMetres, FTerraRoadCheck* Check) const
{
    OutGoodMetres = 0.f;
    if (!Grade || Grade->Line.Num() < 5) { return -1.f; }
    const TArray<FTerraGradePoint>& Line = Grade->Line;
    int32 First = 0, Last = Line.Num() - 1;
    if (!bNeedGravel)
    {
        // The road is the part of the line between its nearest points to the two sites: stakes beyond them do no harm.
        double NearFrom = UE_BIG_NUMBER, NearTo = UE_BIG_NUMBER;
        for (int32 I = 0; I < Line.Num(); ++I)
        {
            const FVector P = FVector(Line[I].Pos) * 100.0;
            const double F = FVector::Dist2D(P, From), E = FVector::Dist2D(P, To);
            if (F < NearFrom) { NearFrom = F; First = I; }
            if (E < NearTo) { NearTo = E; Last = I; }
        }
        if (Check) { Check->FromStart = float(NearFrom) * 0.01f; Check->FromEnd = float(NearTo) * 0.01f; }
        if (NearFrom >= 2500.0 || NearTo >= 2500.0) { return -1.f; }
        if (First > Last) { Swap(First, Last); }
    }
    if (Check) { Check->Bad.Init(false, Line.Num() / 4 + 1); }
    const terra::ITerrain& T = World()->Terrain();
    int32 Total = 0;
    float Done = 0.f;
    for (int32 I = First - First % 4; I + 4 <= Last; I += 4)
    {
        const FVector3f P = Line[I].Pos, Q = Line[I + 4].Pos;
        const FVector2f Dir = FVector2f(Q.X - P.X, Q.Y - P.Y);
        const float Length = Dir.Size();
        if (Length < 0.1f) { continue; }
        const FVector2f Right(-Dir.Y / Length, Dir.X / Length);
        float Lo = UE_BIG_NUMBER, Hi = -UE_BIG_NUMBER;
        int32 Gravel = 0;
        bool bPacked = true, bDry = true, bSoaked = false;
        float Packed = 0.f, Share = 0.f;
        for (float S = -2.5f; S <= 2.5f; S += 1.25f)
        {
            const terra::TerrainSample Sample = T.Sample(P.X + Right.X * S, P.Y + Right.Y * S);
            const float Residual = Sample.height + S * FMath::Tan(Line[I].Bank);
            Lo = FMath::Min(Lo, Residual);
            Hi = FMath::Max(Hi, Residual);
            const float Need = bNeedGravel ? 0.4f : 0.6f;
            bPacked &= Sample.compaction >= Need;
            Share += 0.2f * FMath::Clamp(2.f * Sample.compaction / Need - 1.f, 0.f, 1.f);
            bSoaked |= Sample.compaction < Need && terra::PackedCompaction(Sample.soil, Sample.moisture, 4.e5f) < Need;
            bDry &= Sample.waterDepth < 0.05f;
            Packed += 0.2f * Sample.compaction;
            Gravel += Sample.soil == terra::ESoil::Gravel ? 1 : 0;
        }
        const float Slope = FMath::Abs(T.HeightAt(Q.X, Q.Y) - T.HeightAt(P.X, P.Y)) / Length;
        bool bOk = bPacked && bDry && Slope <= 0.12f && Hi - Lo <= 0.25f;
        if (Check)
        {
            Check->Loose += bPacked ? 0.f : Length;
            Check->Soaked += bSoaked ? Length : 0.f;
            Check->Wet += bDry ? 0.f : Length;
            Check->Steep += Slope <= 0.12f ? 0.f : Length;
            Check->Uneven += Hi - Lo <= 0.25f ? 0.f : Length;
            Check->Compaction += Packed;
            Check->Bad[I / 4] = !bOk;
        }
        if (bNeedGravel && Gravel < 3) { bOk = false; Share = 0.f; }
        ++Total;
        Done += bDry && Slope <= 0.12f && Hi - Lo <= 0.25f ? Share : 0.5f * Share;
        if (bOk) { OutGoodMetres += Length; }
    }
    if (Check) { Check->Compaction /= FMath::Max(1, Total); }
    return Total > 0 ? Done / Total : -1.f;
}

void UTerraGameSubsystem::TickMissions(float Dt)
{
    using namespace TerraMissionDefs;
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    ATerraVehicleActor* Driven = PC ? Cast<ATerraVehicleActor>(PC->GetPawn()) : nullptr;
    const terra::ITerrain& T = World()->Terrain();

    const auto Active = [this](int32 I) { return MissionList.IsValidIndex(I) && MissionList[I].State == ETerraMissionState::Active; };
    Lend(ETerraVehicle::Compactor, Active(Haul), LOCTEXT("RollerLent", "Cilindro emprestado para a missão: está no estaleiro, segue a marca."), LOCTEXT("RollerBack", "O cilindro emprestado foi devolvido."));
    Lend(ETerraVehicle::ArticulatedTruck, Active(Jump), LOCTEXT("TruckLent", "Camião emprestado para a missão: está no estaleiro, segue a marca."), LOCTEXT("TruckBack", "O camião emprestado foi devolvido."));
    for (int32 I = 0; I < MissionList.Num(); ++I)
    {
        FTerraMission& M = MissionList[I];
        if (M.State != ETerraMissionState::Active) { continue; }
        FTerraMissionData& D = MissionData[I];

        // Expensive measurements once a second.
        if (I == Clear || I == Haul || I == Drain || I == Crush || (I == Bike && D.Step == 0))
        {
            D.Timer += Dt;
            if (D.Timer < 1.f) { continue; }
            D.Timer = 0.f;
        }

        if (I == Clear)
        {
            int32 Standing = 0;
            for (const FVector& P : D.Points)
            {
                if (TreeStanding(Props(), P)) { if (Standing++ == 0) { M.Location = P; } }
            }
            SetObjective(I, FText::Format(LOCTEXT("ClearO", "Árvores por derrubar: {0}"), FText::AsNumber(Standing)),
                         1.f - float(Standing) / FMath::Max(1, D.Points.Num()));
            if (Standing == 0) { CompleteMission(I); }
        }
        else if (I == Haul)
        {
            float Metres = 0.f;
            FTerraRoadCheck Check;
            const float Part = MeasureRoad(PoiLocation(terra::MapPoi::OreDeposit), PoiLocation(terra::MapPoi::Crusher), false, Metres, &Check);
            const auto Whole = [](float V) { return FText::AsNumber(FMath::CeilToInt32(V)); };
            if (Grade) { Grade->Unfinished = Check.Bad; }
            if (Part < 0.f)
            {
                FText Text = LOCTEXT("HaulNoStakes", "Coloca estacas a começar no jazigo e a acabar na britadeira.");
                if (Check.FromStart + Check.FromEnd > 0.f)
                {
                    Text = FText::Join(FText::FromString(TEXT("\n")), Text, FText::Format(LOCTEXT("HaulEnds", "Mais perto: a {0} m do jazigo e a {1} m da britadeira (máx. 25)"), Whole(Check.FromStart), Whole(Check.FromEnd)));
                }
                // The marker leads to the end that is still missing.
                M.Location = PoiLocation(Check.FromStart > 25.f || Check.FromStart + Check.FromEnd <= 0.f ? terra::MapPoi::OreDeposit : terra::MapPoi::Crusher);
                SetObjective(I, Text, 0.f);
                continue;
            }
            // One line for each limit that is not met: what to do and over how many metres.
            TArray<FText> Lines = { FText::Format(LOCTEXT("HaulO", "Estrada pronta: {0} (aos 95 % está feita)"), FText::AsPercent(Part)) };
            if (Check.Loose > 0.f) { Lines.Add(FText::Format(LOCTEXT("HaulLoose", "Falta calcar: {0} m (média {1}, mínimo 60 %). Passa o rolo nos 5 m de largura toda"), Whole(Check.Loose), FText::AsPercent(Check.Compaction))); }
            if (Check.Soaked > 0.f) { Lines.Add(FText::Format(LOCTEXT("HaulSoaked", "Terra molhada demais para calcar: {0} m (deixa secar, drena ou cobre com brita)"), Whole(Check.Soaked))); }
            if (Check.Steep > 0.f) { Lines.Add(FText::Format(LOCTEXT("HaulSteep", "Subida acima de 12 %: {0} m"), Whole(Check.Steep))); }
            if (Check.Uneven > 0.f) { Lines.Add(FText::Format(LOCTEXT("HaulUneven", "Piso desigual nos 5 m de largura: {0} m"), Whole(Check.Uneven))); }
            if (Check.Wet > 0.f) { Lines.Add(FText::Format(LOCTEXT("HaulWet", "Com água: {0} m"), Whole(Check.Wet))); }
            SetObjective(I, FText::Join(FText::FromString(TEXT("\n")), Lines), Part / 0.95f);
            if (Part >= 0.95f) { if (Grade) { Grade->Unfinished.Reset(); } CompleteMission(I); }
        }
        else if (I == Ore)
        {
            const double Kg = OreSoldKg - D.Baseline;
            SetObjective(I, FText::Format(LOCTEXT("OreO", "Minério entregue: {0} / 10 t"), FText::AsNumber(FMath::RoundToInt(Kg / 100.0) / 10.f)), float(Kg / 10000.0));
            if (Kg >= 10000.0) { CompleteMission(I); }
        }
        else if (I == Drain)
        {
            float Radius = 10.f;
            const FVector Bog = PoiLocation(terra::MapPoi::Bog, &Radius);
            const double Left = WaterVolume(T, Bog, Radius) / FMath::Max(1.0, D.Baseline);
            SetObjective(I, FText::Format(LOCTEXT("DrainO", "Água restante: {0} (objetivo: 15 %)"), FText::AsPercent(float(Left))), float((1.0 - Left) / 0.85));
            if (Left <= 0.15) { CompleteMission(I); }
        }
        else if (I == Crush)
        {
            float Metres = 0.f;
            MeasureRoad(FVector::ZeroVector, FVector::ZeroVector, true, Metres);
            const float Crushed = float(CrushedM3 - D.Baseline);
            SetObjective(I, FText::Format(LOCTEXT("CrushO", "Britado: {0} / 8 m³ · Estrada com brita: {1} / 30 m"),
                             FText::AsNumber(FMath::FloorToInt(Crushed)), FText::AsNumber(FMath::FloorToInt(Metres))),
                         0.5f * FMath::Min(Crushed / 8.f, 1.f) + 0.5f * FMath::Min(Metres / 30.f, 1.f));
            if (Crushed >= 8.f && Metres >= 30.f) { CompleteMission(I); }
        }
        else if (I == Bike && D.Step == 0)
        {
            float Radius = 10.f;
            const FVector Site = PoiLocation(terra::MapPoi::TrackSite, &Radius);
            TArray<FVector> Gates;
            for (const FTransform& S : Stakes)
            {
                if (FVector::Dist2D(S.GetLocation(), Site) < (Radius + 20.f) * 100.f) { Gates.Add(S.GetLocation()); }
            }
            double Moved = 0.0;
            for (int32 K = 0; K < D.Points.Num() && K < D.Values.Num(); ++K)
            {
                Moved += FMath::Abs(T.HeightAt(float(D.Points[K].X * 0.01), float(D.Points[K].Y * 0.01)) - D.Values[K]) * 4.0;
            }
            SetObjective(I, FText::Format(LOCTEXT("BikeBuild", "Terra moldada: {0} / 15 m³ · Estacas: {1} / 5"),
                             FText::AsNumber(FMath::FloorToInt(Moved)), FText::AsNumber(Gates.Num())),
                         0.25f * FMath::Min(float(Moved / 15.0), 1.f) + 0.25f * FMath::Min(Gates.Num() / 5.f, 1.f));
            if (Moved >= 15.0 && Gates.Num() >= 5)
            {
                D.Points = Gates;
                D.Values.Reset();
                D.Step = 1;
                M.Location = Gates[0];
                Notify(LOCTEXT("TrackReady", "Pista pronta! Vai de mota até à partida."));
                OnMissionsChanged.Broadcast();
            }
        }
        else if (I == Bike)
        {
            const bool bOnBike = Driven && Driven->Core() && Driven->VehicleType == ETerraVehicle::DirtBike;
            if (!bOnBike)
            {
                D.Step = 1;
                RaceClock = -1.f;
                M.Location = D.Points[0];
                SetObjective(I, LOCTEXT("GetBike", "Leva a mota à partida."), 0.5f);
                continue;
            }
            if (RaceClock >= 0.f) { RaceClock += Dt; }
            // Step 1 waits at the start; step k+1 looks for gate k, wrapping back to the start.
            const int32 Gate = (D.Step - 1) % D.Points.Num();
            if (FVector::Dist2D(TerraUnits::ToUE(Driven->Core()->ModelTransform().pos), D.Points[Gate]) < 450.0)
            {
                if (D.Step == 1) { RaceClock = 0.f; }
                if (D.Step == D.Points.Num() + 1)
                {
                    if (BestLap <= 0.f || RaceClock < BestLap) { BestLap = RaceClock; }
                    Notify(FText::Format(LOCTEXT("Lap", "Volta: {0} s · Melhor: {1} s"), FText::AsNumber(RaceClock), FText::AsNumber(BestLap)));
                    RaceClock = -1.f;
                    CompleteMission(I);
                    continue;
                }
                ++D.Step;
                M.Location = D.Points[(D.Step - 1) % D.Points.Num()];
                OnMissionsChanged.Broadcast();
            }
            if (RaceClock >= 0.f)
            {
                SetObjective(I, FText::Format(LOCTEXT("Racing", "Porta {0} / {1} · {2} s"), FText::AsNumber(D.Step - 1),
                    FText::AsNumber(D.Points.Num()), FText::AsNumber(FMath::FloorToInt(RaceClock))), 0.5f + 0.5f * (D.Step - 1) / float(D.Points.Num() + 1));
            }
            else { SetObjective(I, LOCTEXT("ToStart", "Passa na primeira estaca para começar."), 0.5f); }
        }
        else if (I == Jump)
        {
            if (!Driven || !Driven->Core() || Driven->VehicleType != ETerraVehicle::ArticulatedTruck)
            {
                D.Step = 0;
                D.Points.Reset();
                continue;
            }
            const terra::Vec3 P = Driven->Core()->ModelTransform().pos;
            const float Above = P.z - T.HeightAt(P.x, P.y);
            const FVector Here = TerraUnits::ToUE(P);
            if (D.Step == 0)
            {
                if (Above < 0.6f) { D.Points.Reset(); D.Points.Add(Here); continue; }
                float Radius = 10.f;
                const FVector Cliff = PoiLocation(terra::MapPoi::Cliff, &Radius);
                if (Above > 1.2f && D.Points.Num() > 0 && FVector::Dist2D(D.Points[0], Cliff) < (Radius + 30.f) * 100.f
                    && FMath::Abs(Driven->Core()->Telemetry().speed) > 3.f) { D.Step = 1; D.Timer = 0.f; }
            }
            else
            {
                D.Timer += Dt;
                if (Above >= 0.6f) { continue; }
                D.Step = 0;
                const float Metres = float(FVector::Dist2D(D.Points[0], Here) * 0.01);
                Notify(FText::Format(LOCTEXT("Jumped", "Salto: {0} m, {1} s no ar."), FText::AsNumber(Metres), FText::AsNumber(D.Timer)));
                if (Metres >= 8.f && D.Timer >= 0.7f) { CompleteMission(I); }
            }
        }
        else if (I == Rescue)
        {
            ATerraVehicleActor* Stuck = nullptr;
            for (const TWeakObjectPtr<ATerraVehicleActor>& V : MissionVehicles) { if (V.IsValid() && V->VehicleType == ETerraVehicle::WheelLoader) { Stuck = V.Get(); break; } }
            if (!Stuck || !Stuck->Core() || D.Points.Num() == 0)
            {
                M.State = ETerraMissionState::Available;
                OnMissionsChanged.Broadcast();
                continue;
            }
            const terra::Vec3 P = Stuck->Core()->ModelTransform().pos;
            M.Location = TerraUnits::ToUE(P);
            const bool bChained = TowRope != 0 && (TowA.Get() == Stuck || TowB.Get() == Stuck);
            const float Metres = float(FVector::Dist2D(M.Location, D.Points[0]) * 0.01);
            const terra::TerrainSample S = T.Sample(P.x, P.y);
            SetObjective(I, bChained ? FText::Format(LOCTEXT("Towing", "Rebocada {0} / 15 m, até terra firme."), FText::AsNumber(FMath::FloorToInt(Metres)))
                                     : FText::Format(LOCTEXT("Hook", "Aproxima-te e prende a corrente [{0}]."), TerraKeys::Label(ETerraKey::Tow)), bChained ? Metres / 15.f : 0.f);
            if (bChained && !Stuck->Driver() && Metres >= 15.f && S.soil != terra::ESoil::Mud && S.waterDepth < 0.05f)
            {
                CompleteMission(I);
            }
        }
    }
}

#undef LOCTEXT_NAMESPACE
