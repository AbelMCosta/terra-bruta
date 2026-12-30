#include "Game/TerraGameSubsystem.h"

#include "Game/TerraGameData.h"
#include "Character/TerraCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Physics/TerraPropsActor.h"
#include "Game/TerraEnvironment.h"
#include "Game/TerraGrade.h"
#include "Game/TerraPlaceables.h"
#include "Game/TerraSoil.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraKeys.h"
#include "Terrain/TerraGrains.h"
#include "Vehicles/TerraVehicleActor.h"

#define LOCTEXT_NAMESPACE "TerraGame"

namespace TerraEconomy
{
constexpr float ResaleFactor = 0.6f;

bool Sellable(int32 S) { return FTerraGameData::Get().PricePerTonne[S] > 0.0; }
}

UTerraWorldSubsystem* UTerraGameSubsystem::World() const { return GetWorld()->GetSubsystem<UTerraWorldSubsystem>(); }
bool UTerraGameSubsystem::Running() const { const UTerraWorldSubsystem* W = World(); return W && W->IsRunning(); }

void UTerraGameSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    BuildShop();
    BuildMissions();
    OnLookChanged.AddWeakLambda(this, [this]()
    {
        if (ATerraCharacter* C = Character.Get()) { C->ApplyLook(PlayerLook); }
    });
}

bool UTerraGameSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTerraGameSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraGameSubsystem, STATGROUP_Tickables);
}

void UTerraGameSubsystem::Notify(const FText& Message, bool bWarning)
{
    UE_LOG(LogTerra, Log, TEXT("%s%s"), bWarning ? TEXT("[!] ") : TEXT(""), *Message.ToString());
    OnNotice.Broadcast(Message, bWarning);
}

// ---------------------------------------------------------------- shop and economy

void UTerraGameSubsystem::BuildShop()
{
    ShopItems = FTerraGameData::Get().Shop;
}

bool UTerraGameSubsystem::Spend(int32 Amount)
{
    if (Amount < 0 || Amount > Balance) { return false; }
    Balance -= Amount;
    OnMoney.Broadcast(Balance);
    return true;
}

void UTerraGameSubsystem::Earn(int32 Amount, const FText& Reason)
{
    if (Amount <= 0) { return; }
    Balance = int32(FMath::Min<int64>(int64(Balance) + Amount, MAX_int32));
    OnMoney.Broadcast(Balance);
    Notify(FText::Format(LOCTEXT("Earned", "+{0} € ({1})"), FText::AsNumber(Amount), Reason));
}

int32 UTerraGameSubsystem::NumMachines() const
{
    int32 N = 0;
    if (const UTerraWorldSubsystem* W = World())
    {
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : W->Vehicles())
        {
            if (V.IsValid() && !MissionVehicles.Contains(V)) { ++N; }
        }
    }
    return N;
}

int32 UTerraGameSubsystem::DeliveryFee() const { return 500 + 150 * NumMachines(); }

#if !UE_BUILD_SHIPPING
static FAutoConsoleCommandWithWorldAndArgs BuyCommand(TEXT("terra.Buy"), TEXT("Buys a shop item by id, for tests."), FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* W)
{
    if (UTerraGameSubsystem* G = W ? W->GetSubsystem<UTerraGameSubsystem>() : nullptr; G && Args.Num() > 0) { G->Buy(FName(*Args[0])); }
}));
#endif

bool UTerraGameSubsystem::Buy(FName ItemId)
{
    const FTerraShopItem* Item = ShopItems.FindByPredicate([ItemId](const FTerraShopItem& I) { return I.Id == ItemId; });
    if (!Item || !Running()) { return false; }
    const int32 Total = Item->Price + (Item->bIsVehicle ? DeliveryFee() : 0);
    if (Balance < Total)
    {
        Notify(FText::Format(LOCTEXT("NoMoney", "Dinheiro insuficiente: precisas de {0} €."), FText::AsNumber(Total)), true);
        return false;
    }
    if (!Item->bIsVehicle)
    {
        CancelPlacement();
        PlacingId = ItemId;
        PlaceHeight = 0.f;
        PlaceBank = 0.f;
        const ETerraPlaceable Type = ItemId == TEXT("Conveyor") ? ETerraPlaceable::Conveyor
            : ItemId == TEXT("Crusher") ? ETerraPlaceable::Crusher
            : ItemId == TEXT("Pump") ? ETerraPlaceable::Pump
            : ItemId == TEXT("Culvert") ? ETerraPlaceable::Culvert : ETerraPlaceable::Stake;
        Ghost = SpawnPlaceable(static_cast<uint8>(Type), FTransform(PoiLocation(terra::MapPoi::Depot)), false);
        if (Ghost) { Ghost->Build(Type, true); Ghost->SetActorHiddenInGame(true); }
        Notify(FText::Format(LOCTEXT("PlaceHelp", "Posiciona: clique/{0} confirma, botão direito cancela, {1} {2} roda."), TerraKeys::Label(ETerraKey::Confirm), TerraKeys::Label(ETerraKey::RotateLeft), TerraKeys::Label(ETerraKey::RotateRight)));
        return true;
    }
    if (NumMachines() >= MaxMachines)
    {
        Notify(LOCTEXT("Fleet", "Já tens o número máximo de máquinas (20)."), true);
        return false;
    }
    ATerraVehicleActor* V = DeliverVehicle(Item->Vehicle);
    if (!V) { return false; }
    Delivered = V;
    Balance -= Total;
    OnMoney.Broadcast(Balance);
    Notify(FText::Format(LOCTEXT("Delivered", "{0} entregue no estaleiro: segue a marca no ecrã ou vê o mapa ({1})."), Item->Name, TerraKeys::Label(ETerraKey::Map)));
    return true;
}

ATerraVehicleActor* UTerraGameSubsystem::DeliverVehicle(ETerraVehicle Type)
{
    const FVector Depot = PoiLocation(terra::MapPoi::Depot);
    FVector Where = Depot;
    for (int32 K = 0; K < 40; ++K)
    {
        const float Angle = K * PI / 4.f + (K / 8) * 0.4f;
        const float Radius = 900.f + (K / 8) * 700.f;
        Where = Depot + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.f);
        bool bFree = !Props() || (Props()->LooseRocks(Where, 500.f) == 0 && Props()->StandingTrees(Where, 500.f) == 0);
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : World()->Vehicles())
        {
            if (V.IsValid() && V->Core() && FVector::Dist2D(TerraUnits::ToUE(V->Core()->ModelTransform().pos), Where) < 700.f) { bFree = false; break; }
        }
        for (const ATerraPlaceable* P : Placeables) { if (P && FVector::Dist2D(P->GetActorLocation(), Where) < (P->FootprintRadius() + 3.f) * 100.f) { bFree = false; } }
        if (bFree) { break; }
    }
    return World()->SpawnVehicle(Type, GroundAt(Where, 0.1f), 0.f);
}

void UTerraGameSubsystem::DestroyVehicle(ATerraVehicleActor* Vehicle)
{
    if (!Vehicle) { return; }
    if (Vehicle->Driver()) { Vehicle->Exit(); }
    MissionVehicles.Remove(Vehicle);
    Paints.Remove(Vehicle);
    SellDwell.Remove(Vehicle);
    Vehicle->ReleaseSimulation();
    World()->UnregisterVehicle(Vehicle);
    Vehicle->Destroy();
}

int32 UTerraGameSubsystem::ResaleValue(const ATerraVehicleActor* Vehicle) const
{
    if (!Vehicle) { return 0; }
    for (const FTerraShopItem& I : ShopItems)
    {
        if (I.bIsVehicle && I.Vehicle == Vehicle->VehicleType) { return int32(I.Price * TerraEconomy::ResaleFactor); }
    }
    return 0;
}

bool UTerraGameSubsystem::SellVehicle(ATerraVehicleActor* Vehicle)
{
    if (!Running() || !Vehicle || !Vehicle->Core() || Vehicle->Driver() || MissionVehicles.Contains(Vehicle)) { return false; }
    float Radius = 0.f;
    const FVector Depot = PoiLocation(terra::MapPoi::Depot, &Radius);
    if (FVector::Dist2D(TerraUnits::ToUE(Vehicle->Core()->ModelTransform().pos), Depot) > (Radius + 15.f) * 100.f)
    {
        Notify(LOCTEXT("SellAtDepot", "Só podes vender máquinas no estaleiro."), true);
        return false;
    }
    const int32 Value = ResaleValue(Vehicle);
    DestroyVehicle(Vehicle);
    Earn(Value, LOCTEXT("Resale", "venda de máquina"));
    return true;
}

bool UTerraGameSubsystem::Refuel(ATerraVehicleActor* Vehicle)
{
    if (!Running() || !Vehicle || !Vehicle->Core()) { return false; }
    const FVector At = TerraUnits::ToUE(Vehicle->Core()->ModelTransform().pos);
    float DepotR = 0.f, ShopR = 0.f;
    const FVector Depot = PoiLocation(terra::MapPoi::Depot, &DepotR);
    const FVector Store = PoiLocation(terra::MapPoi::Shop, &ShopR);
    if (FVector::Dist2D(At, Depot) > (DepotR + 15.f) * 100.f && FVector::Dist2D(At, Store) > (ShopR + 15.f) * 100.f)
    {
        Notify(LOCTEXT("FuelWhere", "Só podes abastecer no estaleiro ou na loja."), true);
        return false;
    }
    const float Missing = 1.f - FMath::Clamp(Vehicle->Core()->Telemetry().fuel, 0.f, 1.f);
    const FTerraShopItem* Machine = FTerraGameData::Get().Find(Vehicle->VehicleType);
    const int32 Cost = Machine ? FMath::CeilToInt32(Missing * Machine->TankCost) : 0;
    if (!Spend(Cost))
    {
        Notify(LOCTEXT("FuelMoney", "Dinheiro insuficiente para abastecer."), true);
        return false;
    }
    Vehicle->Core()->SetFuel(1.f);
    Notify(FText::Format(LOCTEXT("Fuelled", "Depósito cheio (-{0} €)."), FText::AsNumber(Cost)));
    return true;
}

void UTerraGameSubsystem::PaintVehicle(ATerraVehicleActor* Vehicle, const FLinearColor& Color)
{
    if (!Vehicle) { return; }
    Vehicle->SetPaint(Color);
    Paints.Add(Vehicle, Color);
}

int32 UTerraGameSubsystem::SellLoad(const terra::SoilLoad& Load)
{
    double Value = SaleCarry;
    for (int32 S = 0; S < terra::kSoilCount; ++S)
    {
        const double Kg = TerraSoil::DryMass(Load, S);
        Value += Kg * 0.001 * FTerraGameData::Get().PricePerTonne[S];
        if (S >= static_cast<int32>(terra::ESoil::CoalOre)) { OreSoldKg += Kg; }
    }
    const int32 Paid = int32(FMath::FloorToDouble(Value));
    SaleCarry = Value - Paid;
    if (Paid > 0) { Earn(Paid, LOCTEXT("OreSale", "venda de material")); }
    return Paid;
}

void UTerraGameSubsystem::TickSelling(float Dt)
{
    float Radius = 0.f;
    const FVector Sell = PoiLocation(terra::MapPoi::SellPoint, &Radius);
    for (const TWeakObjectPtr<ATerraVehicleActor>& Weak : World()->Vehicles())
    {
        ATerraVehicleActor* V = Weak.Get();
        if (!V || !V->Core()) { continue; }
        const terra::SoilLoad& Load = V->Core()->Load();
        float Good = 0.f;
        for (int32 S = 0; S < terra::kSoilCount; ++S) { if (TerraEconomy::Sellable(S)) { Good += Load.volume[S]; } }
        const bool bReady = Load.Total() > 0.05f && Good >= 0.25f * Load.Total()
            && FMath::Abs(V->Core()->Telemetry().speed) < 0.5f
            && FVector::Dist2D(TerraUnits::ToUE(V->Core()->ModelTransform().pos), Sell) < Radius * 100.f;
        float& Dwell = SellDwell.FindOrAdd(Weak);
        Dwell = bReady ? Dwell + Dt : 0.f;
        if (Dwell < 1.5f) { continue; }
        Dwell = 0.f;
        terra::SoilLoad Taken = V->Core()->TakeLoad();
        SellLoad(Taken);
        // Whatever the buyer does not want goes to the spoil heap beside the hopper.
        for (int32 S = 0; S < terra::kSoilCount; ++S) { if (TerraEconomy::Sellable(S)) { Taken.volume[S] = 0.f; } }
        if (Taken.Total() > 0.f)
        {
            World()->Terrain().Deposit(TerraUnits::ToCore(GroundAt(Sell + FVector(0.f, (Radius + 3.f) * 100.f, 0.f))), 2.f, Taken);
        }
    }
}

void UTerraGameSubsystem::RouteDischarge(const FVector& Where, const terra::SoilLoad& Load, const ATerraPlaceable* From)
{
    if (!Running() || Load.Total() <= 0.f) { return; }
    for (ATerraPlaceable* P : Placeables)
    {
        if (P && P != From && FVector::Dist2D(P->IntakePoint(), Where) < 160.f && P->Accept(Load)) { return; }
    }
    float Radius = 0.f;
    const FVector Sell = PoiLocation(terra::MapPoi::SellPoint, &Radius);
    bool bValue = false;
    for (int32 S = 0; S < terra::kSoilCount; ++S) { bValue |= TerraEconomy::Sellable(S) && Load.volume[S] > 0.f; }
    if (bValue && FVector::Dist2D(Where, Sell) < Radius * 100.f)
    {
        SellLoad(Load);
        terra::SoilLoad Rest = Load;
        for (int32 S = 0; S < terra::kSoilCount; ++S) { if (TerraEconomy::Sellable(S)) { Rest.volume[S] = 0.f; } }
        if (Rest.Total() > 0.f)
        {
            World()->Terrain().Deposit(TerraUnits::ToCore(GroundAt(Sell + FVector(0.f, (Radius + 3.f) * 100.f, 0.f))), 2.f, Rest);
        }
        return;
    }
    World()->Terrain().Deposit(TerraUnits::ToCore(Where), 0.7f, Load);
}

// ---------------------------------------------------------------- session, player, helpers

FVector UTerraGameSubsystem::GroundAt(const FVector& P, float LiftMetres) const
{
    if (!Running()) { return P; }
    const float H = World()->Terrain().HeightAt(float(P.X * 0.01), float(P.Y * 0.01));
    return FVector(P.X, P.Y, (H + LiftMetres) * 100.0);
}

FVector UTerraGameSubsystem::PoiLocation(terra::MapPoi::Type Type, float* OutRadius) const
{
    for (const terra::MapPoi& P : World()->Pois())
    {
        if (P.type == Type)
        {
            if (OutRadius) { *OutRadius = P.radius; }
            return TerraUnits::ToUE(P.pos);
        }
    }
    // Flat test maps have no POIs: use the map centre.
    if (OutRadius) { *OutRadius = 10.f; }
    const terra::ITerrain& T = World()->Terrain();
    const terra::Vec3 O = T.Origin();
    return GroundAt(FVector(O.x + T.CellsX() * T.CellSize() * 0.5f, O.y + T.CellsY() * T.CellSize() * 0.5f, 0.f) * 100.0);
}

ATerraCharacter* UTerraGameSubsystem::SpawnCharacter(APlayerController* Player, const FVector& Location, float Yaw)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ATerraCharacter* C = GetWorld()->SpawnActor<ATerraCharacter>(ATerraCharacter::StaticClass(), Location, FRotator(0.f, Yaw, 0.f), Params);
    Character = C;
    if (C)
    {
        if (Player) { Player->Possess(C); Player->SetControlRotation(FRotator(-10.f, Yaw, 0.f)); }
        C->ApplyLook(PlayerLook);
    }
    return C;
}

// The pressure washer belongs to the yard: never saved, set up in every session on the flattest free side.
void UTerraGameSubsystem::AddWasher()
{
    const FVector Depot = PoiLocation(terra::MapPoi::Depot);
    const terra::ITerrain& T = World()->Terrain();
    FTransform Best(Depot);
    float Least = 1.e9f;
    for (int32 I = 0; I < 12; ++I)
    {
        const float Angle = UE_PI * (0.75f + I / 6.f);
        const FVector At = Depot + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0) * 1950.0;
        const FVector Ahead(-FMath::Sin(Angle), FMath::Cos(Angle), 0.0), Side(-Ahead.Y, Ahead.X, 0.0); // driven through along the edge of the yard
        float Lo = 1.e9f, Hi = -1.e9f, Bad = 0.02f * I;
        for (int32 X = -3; X <= 3; ++X) for (int32 Y = -2; Y <= 2; ++Y)
        {
            const FVector P = At + Ahead * (X * 200.0) + Side * (Y * 220.0);
            const terra::TerrainSample S = T.Sample(float(P.X * 0.01), float(P.Y * 0.01));
            Lo = FMath::Min(Lo, S.height); Hi = FMath::Max(Hi, S.height);
            Bad += S.waterDepth;
        }
        Bad += Hi - Lo;
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : World()->Vehicles()) { if (V.IsValid() && FVector::Dist2D(V->GetActorLocation(), At) < 800.0) { Bad += 100.f; } }
        for (const ATerraPlaceable* P : Placeables) { if (P && FVector::Dist2D(P->GetActorLocation(), At) < 900.0) { Bad += 100.f; } }
        if (Props()) { Bad += 10.f * (Props()->LooseRocks(At, 500.f) + Props()->StandingTrees(At, 500.f)); }
        if (Bad < Least) { Least = Bad; Best = FTransform(Ahead.Rotation(), GroundAt(At)); }
    }
    if (ATerraPlaceable* P = SpawnPlaceable(static_cast<uint8>(ETerraPlaceable::Washer), Best, true)) { Placeables.Add(P); }
}

const ATerraPlaceable* UTerraGameSubsystem::RunningWasher() const
{
    for (const ATerraPlaceable* P : Placeables) { if (P && P->IsWashing()) { return P; } }
    return nullptr;
}

void UTerraGameSubsystem::BeginSession(APlayerController* Player)
{
    if (bSessionStarted || !Running()) { return; }
    bSessionStarted = true;
    Environment = GetWorld()->SpawnActor<ATerraEnvironment>();
    Grade = GetWorld()->SpawnActor<ATerraGradeActor>();

    float Radius = 0.f;
    const FVector CrusherAt = PoiLocation(terra::MapPoi::Crusher, &Radius);
    if (ATerraPlaceable* C = SpawnPlaceable(static_cast<uint8>(ETerraPlaceable::Crusher), FTransform(GroundAt(CrusherAt)), true))
    {
        Placeables.Add(C);
    }
    AddWasher();
    const FVector Depot = PoiLocation(terra::MapPoi::Depot);
    DeliverVehicle(ETerraVehicle::Dozer);
    SpawnCharacter(Player, GroundAt(Depot, 1.f), 0.f);
    if (FParse::Param(FCommandLine::Get(), TEXT("TerraSmoke"))) { TickSmoke(0.f); }
    else { StartFirstSteps(); }
    Notify(LOCTEXT("Welcome", "Bem-vindo à Terra Bruta. J abre as missões, B a loja, F entra nas máquinas."));
}

void UTerraGameSubsystem::ToggleEnterVehicle(APlayerController* Player)
{
    if (!Player) { return; }
    if (ATerraVehicleActor* V = Cast<ATerraVehicleActor>(Player->GetPawn()))
    {
        V->Exit();
        if (ATerraCharacter* C = Cast<ATerraCharacter>(Player->GetPawn())) { C->SetSeated(nullptr); }
        return;
    }
    if (ATerraCharacter* C = Cast<ATerraCharacter>(Player->GetPawn()))
    {
        if (ATerraVehicleActor* V = C->NearestVehicle())
        {
            if (V->Enter(C)) { C->SetSeated(V); }
            else { Notify(LOCTEXT("Occupied", "Essa máquina está ocupada."), true); }
        }
    }
}

// ---------------------------------------------------------------- grade and placement

void UTerraGameSubsystem::AddGradeStake(const FTransform& T)
{
    if (Stakes.Num() >= 256) { return; }
    Stakes.Insert(T, TerraGradeLine::Place(Stakes, T.GetLocation()));
    if (Grade) { Grade->SetStakes(Stakes); }
}

void UTerraGameSubsystem::ClearGradeStakes()
{
    Stakes.Reset();
    if (Grade) { Grade->SetStakes(Stakes); if (Running()) { Grade->Redraw(World()->Terrain()); } }
}

bool UTerraGameSubsystem::SampleGrade(const terra::Vec3& Blade, terra::Vec3& OutPoint, terra::Vec3& OutNormal) const
{
    return Grade && (TerraGradeLine::SampleArea(Grade->Area, Blade, OutPoint, OutNormal) || TerraGradeLine::Sample(Grade->Line, Blade, OutPoint, OutNormal));
}

ATerraPlaceable* UTerraGameSubsystem::SpawnPlaceable(uint8 Type, const FTransform& T, bool bFixed)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ATerraPlaceable* P = GetWorld()->SpawnActor<ATerraPlaceable>(ATerraPlaceable::StaticClass(), T, Params);
    if (P)
    {
        P->bFixed = bFixed;
        P->Build(static_cast<ETerraPlaceable>(Type), false);
    }
    return P;
}

void UTerraGameSubsystem::UpdatePlacement(const FVector& ViewOrigin, const FVector& ViewDir)
{
    if (!IsPlacing() || !Ghost || !Running()) { return; }
    const terra::ITerrain& T = World()->Terrain();
    const terra::TerrainHit Hit = T.Raycast(TerraUnits::ToCore(ViewOrigin), TerraUnits::DirToCore(ViewDir), 80.f);
    Ghost->SetActorHiddenInGame(!Hit.hit);
    bPlaceValid = false;
    if (!Hit.hit) { return; }

    if (Ghost->Type == ETerraPlaceable::Culvert) { UpdatePipe(TerraUnits::ToUE(Hit.point)); return; }
    const bool bStake = Ghost->Type == ETerraPlaceable::Stake;
    const FVector Point = TerraUnits::ToUE(Hit.point);
    PlaceTransform = FTransform(FRotator(0.f, PlaceYaw, bStake ? PlaceBank : 0.f),
                                Point + FVector(0.f, 0.f, bStake ? PlaceHeight * 100.f : 0.f));
    Ghost->SetActorTransform(PlaceTransform);
    Ghost->LayHose();

    const terra::Vec3 O = T.Origin();
    const float X = Hit.point.x - O.x, Y = Hit.point.y - O.y;
    bool bValid = X > 4.f && Y > 4.f && X < (T.CellsX() - 1) * T.CellSize() - 4.f && Y < (T.CellsY() - 1) * T.CellSize() - 4.f;
    if (bValid && !bStake)
    {
        const terra::TerrainSample S = T.Sample(Hit.point.x, Hit.point.y);
        bValid = S.normal.z > 0.9f;
        if (Ghost->Type == ETerraPlaceable::Pump) { bValid = bValid && (S.waterDepth > 0.02f || S.moisture > 0.75f); }
        else { bValid = bValid && S.waterDepth < 0.1f; }
        for (const ATerraPlaceable* P : Placeables)
        {
            if (P && FVector::Dist2D(P->GetActorLocation(), Point) < (P->FootprintRadius() + Ghost->FootprintRadius()) * 100.f) { bValid = false; }
        }
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : World()->Vehicles())
        {
            if (V.IsValid() && V->Core() && FVector::Dist2D(TerraUnits::ToUE(V->Core()->ModelTransform().pos), Point) < (Ghost->FootprintRadius() + 3.f) * 100.f) { bValid = false; }
        }
    }
    bPlaceValid = bValid;
    Ghost->SetGhostValid(bValid);
}

// A pipe is laid from one point of the ground to another, in whole sections, down to the bottom of the water.
void UTerraGameSubsystem::UpdatePipe(const FVector& Point)
{
    constexpr double Piece = TerraYard::PipeSection * 100.0, Bed = 5.0; // cm; its floor lies this much above the ground, the wall below
    constexpr int32 Longest = 16;                                       // sections
    const terra::ITerrain& T = World()->Terrain();
    const FVector From = PipeFrom.Get(Point + FVector(0.0, 0.0, Bed));
    FVector Way = FVector(Point.X - From.X, Point.Y - From.Y, 0.0);
    const int32 Pieces = PipeFrom.IsSet() ? FMath::Clamp(FMath::RoundToInt32(Way.Size() / Piece), 1, Longest) : 1;
    Way = Way.Size() > 50.0 ? Way.GetSafeNormal() : FRotator(0.f, PlaceYaw, 0.f).Vector();
    FVector To = From + Way * (Pieces * Piece);
    To.Z = T.HeightAt(float(To.X * 0.01), float(To.Y * 0.01)) * 100.0 + Bed;
    PlaceTransform = FTransform((To - From).Rotation(), From);
    Ghost->SetPipe(Pieces);
    Ghost->SetActorTransform(PlaceTransform);

    const terra::Vec3 O = T.Origin();
    bPlaceValid = FMath::Abs(To.Z - From.Z) <= 0.2 * Pieces * Piece;
    for (const FVector& P : {From, To})
    {
        const float X = float(P.X * 0.01) - O.x, Y = float(P.Y * 0.01) - O.y;
        bPlaceValid &= X > 6.f && Y > 6.f && X < (T.CellsX() - 1) * T.CellSize() - 6.f && Y < (T.CellsY() - 1) * T.CellSize() - 6.f;
    }
    for (const TWeakObjectPtr<ATerraVehicleActor>& V : World()->Vehicles())
    {
        if (!V.IsValid() || !V->Core()) { continue; }
        const FVector At = TerraUnits::ToUE(V->Core()->ModelTransform().pos);
        if (FMath::PointDistToSegment(FVector(At.X, At.Y, 0.0), FVector(From.X, From.Y, 0.0), FVector(To.X, To.Y, 0.0)) < 350.0) { bPlaceValid = false; }
    }
    Ghost->SetGhostValid(bPlaceValid);
}

FText UTerraGameSubsystem::PlacingHint() const
{
    if (Ghost && Ghost->Type == ETerraPlaceable::Pump) { return FText::Format(LOCTEXT("PumpHint", "Bomba: {0} {1} roda. A água sai na ponta da mangueira"), TerraKeys::Label(ETerraKey::RotateLeft), TerraKeys::Label(ETerraKey::RotateRight)); }
    if (!Ghost || Ghost->Type != ETerraPlaceable::Culvert) { return FText::GetEmpty(); }
    if (!PipeFrom.IsSet()) { return LOCTEXT("PipeStart", "Tubo: marca a primeira ponta, no fundo de um dos lados"); }
    const FTerraShopItem* Item = ShopItems.FindByPredicate([this](const FTerraShopItem& I) { return I.Id == PlacingId; });
    const int32 Pieces = Ghost->PipeSections();
    return FText::Format(LOCTEXT("PipeEnd", "Tubo: marca a outra ponta. {0} m, {1} €"), FText::AsNumber(Pieces * TerraYard::PipeSection), FText::AsNumber(Item ? Item->Price * Pieces : 0));
}

void UTerraGameSubsystem::ConfirmPlacement()
{
    if (!IsPlacing() || !Ghost) { return; }
    if (!bPlaceValid) { Notify(LOCTEXT("BadSpot", "Não é possível colocar aqui."), true); return; }
    const FTerraShopItem* Item = ShopItems.FindByPredicate([this](const FTerraShopItem& I) { return I.Id == PlacingId; });
    const ETerraPlaceable Type = Ghost->Type;
    if (Type == ETerraPlaceable::Culvert && !PipeFrom.IsSet()) { PipeFrom = PlaceTransform.GetLocation(); return; } // now the other end
    const int32 Pieces = Type == ETerraPlaceable::Culvert ? Ghost->PipeSections() : 1;
    if (Item && Balance < Item->Price * Pieces)
    {
        Notify(FText::Format(LOCTEXT("NoMoney", "Dinheiro insuficiente: precisas de {0} €."), FText::AsNumber(Item->Price * Pieces)), true);
        return;
    }
    if (!Item || !Spend(Item->Price * Pieces)) { CancelPlacement(); return; }
    bPlaceValid = false;
    if (Type == ETerraPlaceable::Stake) { AddGradeStake(PlaceTransform); return; }   // keep placing
    if (ATerraPlaceable* P = SpawnPlaceable(static_cast<uint8>(Type), PlaceTransform, false)) { P->SetPipe(Pieces); Placeables.Add(P); }
    if (Type == ETerraPlaceable::Pump) { Notify(FText::Format(LOCTEXT("PumpPlaced", "Bomba a trabalhar. Aponta para ela e usa {0} {1} para a rodar."), TerraKeys::Label(ETerraKey::RotateLeft), TerraKeys::Label(ETerraKey::RotateRight))); }
    if (Type != ETerraPlaceable::Conveyor) { CancelPlacement(); }
}

void UTerraGameSubsystem::CancelPlacement()
{
    PlacingId = NAME_None;
    PipeFrom.Reset();
    bPlaceValid = false;
    if (Ghost) { Ghost->Destroy(); Ghost = nullptr; }
}

bool UTerraGameSubsystem::TurnPlaceableAt(const FVector& ViewOrigin, const FVector& ViewDir, float Degrees)
{
    if (!Running()) { return false; }
    for (ATerraPlaceable* P : Placeables)
    {
        if (!P || P->bFixed || (P->Type != ETerraPlaceable::Pump && P->Type != ETerraPlaceable::Conveyor)) { continue; }
        const FVector Middle = P->GetActorLocation() + FVector(0.0, 0.0, 80.0);
        const double Away = FVector::DotProduct(Middle - ViewOrigin, ViewDir);
        if (Away < 0.0 || Away > 1200.0 || FMath::PointDistToLine(Middle, ViewDir, ViewOrigin) > 150.0) { continue; }
        P->Turn(Degrees);
        return true;
    }
    return false;
}

bool UTerraGameSubsystem::RemovePlaceableAt(const FVector& ViewOrigin, const FVector& ViewDir)
{
    if (!Running()) { return false; }
    const terra::TerrainHit Hit = World()->Terrain().Raycast(TerraUnits::ToCore(ViewOrigin), TerraUnits::DirToCore(ViewDir), 80.f);
    if (!Hit.hit) { return false; }
    const FVector Point = TerraUnits::ToUE(Hit.point);
    const int32 Looked = StakeAt(ViewOrigin, ViewDir);
    for (int32 I = 0; I < Stakes.Num(); ++I)
    {
        if (I == Looked || (Looked == INDEX_NONE && FVector::Dist2D(Stakes[I].GetLocation(), Point) < 120.f))
        {
            Stakes.RemoveAt(I);
            if (Grade) { Grade->SetStakes(Stakes); Grade->Redraw(World()->Terrain()); }
            return true;
        }
    }
    for (int32 I = 0; I < Placeables.Num(); ++I)
    {
        ATerraPlaceable* P = Placeables[I];
        if (!P || P->bFixed) { continue; }
        const FVector A = P->GetActorLocation();
        const FVector B = P->Type == ETerraPlaceable::Conveyor ? A + P->GetActorForwardVector() * ATerraPlaceable::BeltLength * 100.f
            : P->Type == ETerraPlaceable::Culvert ? P->OutputPoint() : A;
        const FVector Flat(Point.X, Point.Y, A.Z);
        if (FMath::PointDistToSegment(Flat, A, FVector(B.X, B.Y, A.Z)) > P->FootprintRadius() * 100.f + 50.f) { continue; }
        static const FName Ids[] = { TEXT("Conveyor"), TEXT("Crusher"), TEXT("Pump"), TEXT("Stake"), TEXT("Culvert") };
        const FName Id = Ids[FMath::Clamp(int32(P->Type), 0, 4)];
        const int32 Pieces = FMath::Max(1, P->PipeSections());
        const FTerraShopItem* Item = ShopItems.FindByPredicate([Id](const FTerraShopItem& S) { return S.Id == Id; });
        P->Flush();
        P->Destroy();
        Placeables.RemoveAt(I);
        if (Item) { Earn(int32(Item->Price * Pieces * TerraEconomy::ResaleFactor), LOCTEXT("Removed", "equipamento recolhido")); }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- tow chain

ATerraPropsActor* UTerraGameSubsystem::Props() const
{
    if (!PropsActor.IsValid())
    {
        for (TActorIterator<ATerraPropsActor> It(GetWorld()); It; ++It) { PropsActor = *It; break; }
    }
    return PropsActor.Get();
}

void UTerraGameSubsystem::ToggleTowChain(ATerraVehicleActor* Vehicle)
{
    if (!Running() || !Props()) { return; }
    if (TowRope != 0)
    {
        Props()->DetachRope(TowRope);
        TowRope = 0;
        Notify(LOCTEXT("Unhooked", "Corrente solta."));
        return;
    }
    if (!Vehicle || !Vehicle->Core()) { return; }
    const terra::Vec3 From = Vehicle->Core()->ModelTransform().ToWorld(Vehicle->Core()->HitchLocal());
    ATerraVehicleActor* Other = nullptr;
    terra::Vec3 To;
    float Best = 12.f;
    for (const TWeakObjectPtr<ATerraVehicleActor>& V : World()->Vehicles())
    {
        if (!V.IsValid() || V.Get() == Vehicle || !V->Core()) { continue; }
        const terra::Vec3 Hook = V->Core()->ModelTransform().ToWorld(V->Core()->HitchLocal());
        const float D = terra::Length(Hook - From);
        if (D < Best) { Best = D; Other = V.Get(); To = Hook; }
    }
    if (!Other) { Notify(LOCTEXT("NoHook", "Nenhuma máquina ao alcance da corrente (12 m)."), true); return; }
    TowRope = Props()->AttachRope(Vehicle->Core()->Chassis(), TerraUnits::ToUE(From), Other->Core()->Chassis(),
        TerraUnits::ToUE(To), FMath::Max(3.f, Best + 0.3f) * 100.f, 600000.f);
    TowA = Vehicle;
    TowB = Other;
    if (TowRope != 0) { Notify(LOCTEXT("Hooked", "Corrente presa.")); }
}

void UTerraGameSubsystem::TickTow()
{
    if (!Props()) { return; }
    terra::BodyId A = 0, B = 0;
    const int32 Rope = Props()->CurrentRope(A, B);
    if (Rope == 0 && TowRope != 0) { Notify(LOCTEXT("Snapped", "A corrente partiu-se."), true); }
    if (Rope != 0 && Rope != TowRope)
    {
        // Restored by a loaded game: find the machines at its ends again.
        TowA.Reset();
        TowB.Reset();
        for (const TWeakObjectPtr<ATerraVehicleActor>& V : World()->Vehicles())
        {
            if (!V.IsValid() || !V->Core()) { continue; }
            if (V->Core()->Chassis() == A) { TowA = V; }
            if (V->Core()->Chassis() == B) { TowB = V; }
        }
    }
    TowRope = Rope;
}

// ---------------------------------------------------------------- weather and tick

void UTerraGameSubsystem::SetWeather(float RainMmPerHour)
{
    Rain = FMath::Clamp(RainMmPerHour, 0.f, 100.f);
    if (Running()) { World()->Terrain().SetRain(Rain); }
}

void UTerraGameSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!bSessionStarted || !Running()) { return; }

    if (Delivered.IsValid() && Delivered->Driver()) { Delivered.Reset(); }
    Hours = FMath::Fmod(Hours + DeltaTime / 120.f, 24.f);   // a day lasts 48 minutes
    if (Environment)
    {
        Environment->Apply(Hours, Rain);
        FVector Around = PoiLocation(terra::MapPoi::Depot);
        if (const APlayerController* PC = GetWorld()->GetFirstPlayerController())
        {
            FRotator Unused;
            PC->GetPlayerViewPoint(Around, Unused);
        }
        TArray<ATerraEnvironment::FRoof, TInlineAllocator<8>> Roofs;
        if (Rain > 0.1f)
        {
            for (TActorIterator<ATerraVehicleActor> It(GetWorld()); It; ++It)
            {
                ATerraEnvironment::FRoof Roof;
                if (FVector::Dist2D(It->GetActorLocation(), Around) < 1800.0 && It->Roof(Roof.Frame, Roof.Room)) { Roofs.Add(Roof); } // the rain reaches 9 to 13 m
            }
        }
        Environment->TickRain(DeltaTime, Rain, Around, Roofs);
    }
    for (ATerraPlaceable* P : Placeables) { if (P) { P->Operate(DeltaTime); } }
    TickSelling(DeltaTime);
    TickTow();
    TickMissions(DeltaTime);

    MissionTimer += DeltaTime;
    if (MissionTimer >= 0.5f)
    {
        MissionTimer = 0.f;
        if (Grade && Grade->Line.Num() > 0) { Grade->Redraw(World()->Terrain()); }
    }
    if (Smoke) { TickSmoke(DeltaTime); return; }
    WeatherTimer -= DeltaTime;
    if (WeatherTimer <= 0.f)
    {
        WeatherTimer = FMath::FRandRange(240.f, 480.f);
        const bool bWet = Rain <= 0.f && FMath::FRand() < 0.3f;
        SetWeather(bWet ? FMath::FRandRange(2.f, 25.f) : 0.f);
        if (bWet) { Notify(LOCTEXT("RainStart", "Começou a chover.")); }
    }
    TickFirstSteps(DeltaTime);
    FinishSave(false);
    AutosaveTimer += DeltaTime;
    // A save puts all flying soil on the ground at once: wait up to a minute for a quiet moment.
    const UTerraGrains* Loose = GetWorld()->GetSubsystem<UTerraGrains>();
    const bool bQuiet = !Loose || !Loose->IsActive() || Loose->Core()->Stats().active < 100;
    if (AutosaveTimer >= (bQuiet ? 300.f : 360.f))
    {
        AutosaveTimer = 0.f;
        SaveGame(AutosaveSlot, true);
    }
}

#undef LOCTEXT_NAMESPACE
