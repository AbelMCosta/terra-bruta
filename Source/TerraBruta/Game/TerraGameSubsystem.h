// Gameplay: economy, shop, missions, placeables, grade, weather, saving. One per game world.
#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraTypes.h"
#include "TerraGameSubsystem.generated.h"

class APlayerController;
class ATerraCharacter;
class ATerraEnvironment;
class ATerraGradeActor;
class ATerraPlaceable;
class ATerraPropsActor;
class ATerraVehicleActor;
class UTerraWorldSubsystem;
struct FTerraSmoke;

// Per-mission measurement baselines. Saved with the game.
struct FTerraMissionData
{
    double Baseline = 0.0;            // meaning depends on the mission
    float Timer = 0.f;
    int32 Step = 0;
    TArray<FVector> Points;           // trees to clear, checkpoints, start position
    TArray<float> Values;             // initial heights of the bike track site
};

UCLASS()
class TERRABRUTA_API UTerraGameSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    static constexpr int32 MaxMachines = 20;

    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

    // ---- Public surface from docs/ARQUITETURA.md ----
    int32 Money() const { return Balance; }
    bool Spend(int32 Amount);
    void Earn(int32 Amount, const FText& Reason);
    const TArray<FTerraShopItem>& Shop() const { return ShopItems; }
    // Vehicles are delivered to the depot. Placeables start placement (paid on confirm): close the menu.
    bool Buy(FName ItemId);
    const TArray<FTerraMission>& Missions() const { return MissionList; }
    ATerraVehicleActor* LastDelivered() const { return Delivered.Get(); }   // bought and not entered yet: the HUD points at it
    bool StartMission(FName Id);
    void Notify(const FText& Message, bool bWarning = false);
    bool SaveGame(int32 Slot, bool bBackground = false);
    bool LoadGame(int32 Slot);
    bool HasSave(int32 Slot) const;
    void SetWeather(float RainMmPerHour);
    float TimeOfDay() const { return Hours; }
    const TArray<FTransform>& GradeStakes() const { return Stakes; }
    void AddGradeStake(const FTransform& T);
    void ClearGradeStakes();
    int32 StakeAt(const FVector& ViewOrigin, const FVector& ViewDir) const;    // the stake looked at, or INDEX_NONE
    float StakeAboveGround(int32 Index) const;                                 // m
    void MoveStake(int32 Index, float Metres, float BankDegrees, bool bAll);   // bAll: the whole line keeps its shape
    int32 AimedStake = INDEX_NONE;      // on foot; set by the player controller, shown by the HUD
    FTerraCharacterLook PlayerLook;     // edited by the UI, then OnLookChanged
    FTerraOnMoney OnMoney;
    FTerraOnNotice OnNotice;
    FTerraOnChanged OnMissionsChanged;
    FTerraOnChanged OnLookChanged;

    // ---- Additions beyond the document ----
    // Slots: 0 quick save (F5/F9), 1..3 manual (menu), 4 autosave, 9 smoke test.
    static constexpr int32 AutosaveSlot = 4;
    int32 NewestSave() const;           // the slot written last among 0..4, or INDEX_NONE

    // The guide for a new player (TerraFirstSteps.cpp). Text is empty when there is none.
    static constexpr int32 FirstSteps = 5;
    int32 FirstStep = INDEX_NONE;
    FText FirstStepText() const;
    void EndFirstSteps();

    // Session and possession (game mode, player controller).
    void BeginSession(APlayerController* Player);
    void ToggleEnterVehicle(APlayerController* Player);

    // Grade: called by the vehicle actor under its blade. Core units (metres).
    bool SampleGrade(const terra::Vec3& Blade, terra::Vec3& OutPoint, terra::Vec3& OutNormal) const;

    // Economy. Vehicle argument = the machine to act on.
    int32 DeliveryFee() const;
    int32 NumMachines() const;
    int32 ResaleValue(const ATerraVehicleActor* Vehicle) const;
    bool SellVehicle(ATerraVehicleActor* Vehicle);
    bool Refuel(ATerraVehicleActor* Vehicle);
    int32 SellLoad(const terra::SoilLoad& Load);      // pays ore and gravel by dry mass
    void PaintVehicle(ATerraVehicleActor* Vehicle, const FLinearColor& Color); // persisted

    // Placement.
    bool IsPlacing() const { return !PlacingId.IsNone(); }
    void UpdatePlacement(const FVector& ViewOrigin, const FVector& ViewDir);
    void RotatePlacement(float Degrees) { PlaceYaw += Degrees; }
    bool TurnPlaceableAt(const FVector& ViewOrigin, const FVector& ViewDir, float Degrees); // a pump or belt that stands already
    void RaisePlacement(float Metres) { PlaceHeight = FMath::Clamp(PlaceHeight + Metres, -3.f, 5.f); }
    void BankPlacement(float Degrees) { PlaceBank = FMath::Clamp(PlaceBank + Degrees, -30.f, 30.f); }
    ATerraCharacter* PlayerCharacter() const { return Character.Get(); }
    const ATerraPlaceable* RunningWasher() const; // null while nobody is being washed
    FText PlacingHint() const;         // what to do next, for things that take more than one click; else empty
    void ConfirmPlacement();
    void CancelPlacement();
    bool RemovePlaceableAt(const FVector& ViewOrigin, const FVector& ViewDir);
    // Where a conveyor or crusher discharge goes: another intake, the sell point or the ground.
    void RouteDischarge(const FVector& Where, const terra::SoilLoad& Load, const ATerraPlaceable* From);
    void CountCrushed(float LooseM3) { CrushedM3 += LooseM3; }

    // Tow chain between the hitch of `Vehicle` and the nearest other machine.
    void ToggleTowChain(ATerraVehicleActor* Vehicle);

    float RainRate() const { return Rain; }
    void SetTimeOfDay(float H) { Hours = FMath::Fmod(FMath::Max(H, 0.f), 24.f); }
    float RaceTime() const { return RaceClock; }       // < 0 when not racing
    float BestTime() const { return BestLap; }         // 0 when none

private:
    UTerraWorldSubsystem* World() const;
    ATerraPropsActor* Props() const;   // trees, rocks, chains; null before the session starts
    bool Running() const;
    void BuildShop();
    void BuildMissions();
    friend class UTerraShots; // visual check
    friend class UTerraRoadReport;
    FVector GroundAt(const FVector& P, float LiftMetres = 0.f) const;
    FVector PoiLocation(terra::MapPoi::Type Type, float* OutRadius = nullptr) const;
    ATerraVehicleActor* DeliverVehicle(ETerraVehicle Type);
    ATerraCharacter* SpawnCharacter(APlayerController* Player, const FVector& Location, float Yaw);
    void DestroyVehicle(ATerraVehicleActor* Vehicle);
    ATerraPlaceable* SpawnPlaceable(uint8 Type, const FTransform& T, bool bFixed);
    void UpdatePipe(const FVector& Point);
    void AddWasher();
    void TickSelling(float Dt);
    void TickTow();
    void TickMissions(float Dt);
    void CompleteMission(int32 Index);
    void Lend(ETerraVehicle Type, bool bActive, const FText& Arrived, const FText& Returned);
    void SetObjective(int32 Index, const FText& Text, float Progress);
    float MeasureRoad(const FVector& From, const FVector& To, bool bNeedGravel, float& OutGoodMetres, struct FTerraRoadCheck* Check = nullptr) const;
    int32 ReadSave(const FString& Path, TArray<uint8>& OutPayload) const;   // the version of the file, 0 when it is missing or damaged
    bool ApplySave(const TArray<uint8>& Payload, int32 Version);
    void TickSmoke(float Dt);

    UPROPERTY() TArray<FTerraShopItem> ShopItems;
    UPROPERTY() TArray<FTerraMission> MissionList;
    UPROPERTY() TArray<TObjectPtr<ATerraPlaceable>> Placeables;
    UPROPERTY() TObjectPtr<ATerraPlaceable> Ghost;
    UPROPERTY() TObjectPtr<ATerraEnvironment> Environment;
    UPROPERTY() TObjectPtr<ATerraGradeActor> Grade;

    TArray<FTerraMissionData> MissionData;
    TArray<FTransform> Stakes;
    TWeakObjectPtr<ATerraVehicleActor> Delivered;
    TWeakObjectPtr<ATerraCharacter> Character;
    TArray<TWeakObjectPtr<ATerraVehicleActor>> MissionVehicles; // not owned by the player
    TMap<TWeakObjectPtr<ATerraVehicleActor>, FLinearColor> Paints;
    TMap<TWeakObjectPtr<ATerraVehicleActor>, float> SellDwell;
    TWeakObjectPtr<ATerraVehicleActor> TowA, TowB;
    int32 TowRope = 0;
    mutable TWeakObjectPtr<ATerraPropsActor> PropsActor;

    int32 Balance = 25000;
    double SaleCarry = 0.0;
    double OreSoldKg = 0.0;
    double CrushedM3 = 0.0;
    float Hours = 9.f;
    float Rain = 0.f;
    float AutosaveTimer = 0.f;
    TFuture<bool> Writing;             // the autosave being written
    void FinishSave(bool bWait);
    float FirstStepTime = 0.f;
    void StartFirstSteps();
    void TickFirstSteps(float Dt);
    float WeatherTimer = 240.f;       // s until the weather changes by itself
    float MissionTimer = 0.f;
    float RaceClock = -1.f;
    float BestLap = 0.f;

    FName PlacingId;
    FTransform PlaceTransform;
    float PlaceYaw = 0.f, PlaceHeight = 0.f, PlaceBank = 0.f;
    TOptional<FVector> PipeFrom;       // first end of the pipe being laid
    bool bPlaceValid = false;
    bool bSessionStarted = false;

    TSharedPtr<FTerraSmoke> Smoke;
};
