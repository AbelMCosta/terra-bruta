// CONTRACT: owned by the integrator. The one place that owns and ticks the simulation.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraTypes.h"
#include "TerraWorldSubsystem.generated.h"

class ATerraVehicleActor;

UCLASS()
class TERRABRUTA_API UTerraWorldSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Deinitialize() override;
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;

    // Creates the simulation (game mode calls it once, before anything spawns).
    void StartSimulation(const terra::TerrainConfig& Config);
    bool IsRunning() const { return Physics != nullptr; }

    // Valid only while IsRunning().
    terra::ITerrain& Terrain() const { check(TerrainSim); return *TerrainSim; }
    terra::IPhysics& Sim() const { check(Physics); return *Physics; }
    const TArray<terra::MapPoi>& Pois() const { return MapPois; }
    const TArray<terra::MapScatter>& Scatter() const { return MapScatters; }
    const terra::TerrainConfig& Config() const { return TerrainCfg; }

    ATerraVehicleActor* SpawnVehicle(ETerraVehicle Type, const FVector& Location, float YawDegrees);
    void RegisterVehicle(ATerraVehicleActor* Vehicle);
    void UnregisterVehicle(ATerraVehicleActor* Vehicle);
    const TArray<TWeakObjectPtr<ATerraVehicleActor>>& Vehicles() const { return VehicleList; }

    // Fired after each simulation tick: update render transforms and chunks here.
    DECLARE_MULTICAST_DELEGATE_OneParam(FOnSimulated, float);
    FOnSimulated OnSimulated;
    FTerraOnChanged OnStarted;

private:
    // Destruction order matters: physics before terrain.
    std::unique_ptr<terra::ITerrain> TerrainSim;
    std::unique_ptr<terra::IPhysics> Physics;
    terra::TerrainConfig TerrainCfg;
    TArray<terra::MapPoi> MapPois;
    TArray<terra::MapScatter> MapScatters;
    TArray<TWeakObjectPtr<ATerraVehicleActor>> VehicleList;
};
