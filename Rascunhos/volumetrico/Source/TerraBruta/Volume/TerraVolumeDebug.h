// Six ways to look at the diggable volume. Each has a console variable (terra.Volume.Chunks and so on) and a key 1 to 6
// in the test area. The collision is drawn from the cooked data itself, not from the mesh it was made of.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TerraVolumeDebug.generated.h"

class ATerraVolumeActor;
class UTerraVolumeMesh;

enum class ETerraVolumeView : uint8 { Chunks, Field, Surfaces, Shapes, Modified, Timing, Count };

UCLASS()
class TERRABRUTA_API UTerraVolumeDebug : public UActorComponent
{
    GENERATED_BODY()
public:
    UTerraVolumeDebug();
    static bool IsOn(ETerraVolumeView View);
    static void Set(ETerraVolumeView View, bool bOn);
    static const TCHAR* Label(ETerraVolumeView View);

    void DrawSlice(class UCanvas& Canvas) const; // for the HUD, over everything
    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt, ELevelTick Type, FActorComponentTickFunction* Function) override;

private:
    void Rebuild(int32 Chunk);
    void DrawChunks() const;
    UTerraVolumeMesh* NewMesh(bool bWire, const FLinearColor& Color);
    ATerraVolumeActor* Volume() const;

    UPROPERTY(Transient) TArray<TObjectPtr<UTerraVolumeMesh>> Lines;    // mesh
    UPROPERTY(Transient) TArray<TObjectPtr<UTerraVolumeMesh>> Solids;   // collision
    UPROPERTY(Transient) TArray<TObjectPtr<UTerraVolumeMesh>> Paint;    // modified, time
    TArray<double> Changed;       // s, when each chunk was last replaced
    uint32 Shown = 0;
};