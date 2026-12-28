#include "TerraWorldSubsystem.h"

#include "Engine/World.h"
#include "Soil/TerraSoilAssets.h"
#include "Vehicles/TerraVehicleActor.h"

DEFINE_LOG_CATEGORY(LogTerra);

bool UTerraWorldSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
    return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UTerraWorldSubsystem::StartSimulation(const terra::TerrainConfig& Config)
{
    if (IsRunning()) { return; }
    const double T0 = FPlatformTime::Seconds();
    TerrainCfg = Config;
    TerraSoils::Apply();
    TerrainSim = terra::CreateTerrain(Config);
    Physics = terra::CreatePhysics(*TerrainSim);

    std::vector<terra::MapPoi> P;
    std::vector<terra::MapScatter> S;
    terra::GetMapLayout(Config, *TerrainSim, P, S);
    MapPois.Append(P.data(), int32(P.size()));
    MapScatters.Append(S.data(), int32(S.size()));
    UE_LOG(LogTerra, Log, TEXT("Simulation started in %.2f s, %d POIs, %d scatter"),
        FPlatformTime::Seconds() - T0, MapPois.Num(), MapScatters.Num());
    OnStarted.Broadcast();
}

void UTerraWorldSubsystem::Deinitialize()
{
    // Vehicles own core objects registered in Physics: release them first.
    for (const TWeakObjectPtr<ATerraVehicleActor>& V : VehicleList)
    {
        if (ATerraVehicleActor* Actor = V.Get()) { Actor->ReleaseSimulation(); }
    }
    VehicleList.Reset();
    Physics.reset();
    TerrainSim.reset();
    Super::Deinitialize();
}

void UTerraWorldSubsystem::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    if (!IsRunning()) { return; }
    Physics->Tick(FMath::Min(DeltaTime, 0.1f));
    OnSimulated.Broadcast(DeltaTime);
}

TStatId UTerraWorldSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraWorldSubsystem, STATGROUP_Tickables);
}

ATerraVehicleActor* UTerraWorldSubsystem::SpawnVehicle(ETerraVehicle Type, const FVector& Location, float YawDegrees)
{
    if (!IsRunning()) { return nullptr; }
    const FTransform Where(FRotator(0.f, YawDegrees, 0.f), Location);
    ATerraVehicleActor* Actor = GetWorld()->SpawnActorDeferred<ATerraVehicleActor>(
        ATerraVehicleActor::StaticClass(), Where, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (Actor)
    {
        Actor->VehicleType = Type;
        Actor->FinishSpawning(Where);
    }
    return Actor;
}

void UTerraWorldSubsystem::RegisterVehicle(ATerraVehicleActor* Vehicle) { VehicleList.AddUnique(Vehicle); }
void UTerraWorldSubsystem::UnregisterVehicle(ATerraVehicleActor* Vehicle)
{
    VehicleList.RemoveAll([Vehicle](const TWeakObjectPtr<ATerraVehicleActor>& V) { return !V.IsValid() || V.Get() == Vehicle; });
}
