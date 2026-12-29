// Shared static meshes of the machines: built once per type while the game loads, a few milliseconds per frame.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraTypes.h"
#include "TerraVehicleMeshes.generated.h"

class UMaterialInterface;
class UStaticMesh;

USTRUCT()
struct FTerraVehicleMeshSet
{
    GENERATED_BODY()
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Parts; // same order as FTerraVehicleModel::Parts
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Rams;  // barrel, rod, eye for each ram
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Levers; // same order as FTerraVehicleModel::Levers
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Shoes; // one track shoe with different wear and dirt, or one piece of the drive chain; empty without either
};

UCLASS()
class UTerraVehicleMeshes : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickable() const override { return bPreparing; }
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses the game

    const FTerraVehicleMeshSet& Meshes(ETerraVehicle Type); // finishes the type at once if it is not ready yet
    UMaterialInterface* Material(int32 Slot);               // null only for smoke without its material
    UMaterialInterface* MotoMaterial(int32 Slot);           // the bike: plastic, aluminium, castings and anodised parts in place of paint and steel
    static int32 SlotOf(const UStaticMesh& Mesh, int32 Index); // mesh kit material of a material slot

protected:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FJob; // geometry made on a worker thread
    bool Step(int32 Type); // builds one mesh; false when the type is complete

    UPROPERTY() TArray<FTerraVehicleMeshSet> Sets;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Materials;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> MotoMaterials;
    TArray<TSharedPtr<FJob>> Jobs;
    TArray<bool> Looked;
    bool bPreparing = false;
    float Worst = 0.f, Total = 0.f;
};