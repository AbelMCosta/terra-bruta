// Static meshes of the machines that stay where they are put: shaped on worker threads while the game loads, one finished per frame.
#pragma once

#include "CoreMinimal.h"
#include "Game/TerraPlaceableParts.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraPlaceableMeshes.generated.h"

class UMaterialInterface;
class UStaticMesh;

UCLASS()
class UTerraPlaceableMeshes : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickable() const override { return Left > 0; }
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses the game

    UStaticMesh* Mesh(TerraYard::EPiece Id); // waits for the piece if it is not ready yet

protected:
    virtual bool DoesSupportWorldType(const EWorldType::Type Type) const override { return Type == EWorldType::Game || Type == EWorldType::PIE; }

private:
    struct FJob;
    UMaterialInterface* Material(int32 Slot); // the paint of the vehicles, a little dirtier; shared by all
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Meshes;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Materials;
    TArray<TSharedPtr<FJob>> Jobs;
    int32 Left = 0;
};