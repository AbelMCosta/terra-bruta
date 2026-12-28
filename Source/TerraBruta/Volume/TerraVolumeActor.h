// The diggable volume in the world. Owns the field, turns edits into new meshes and shapes on worker threads and puts
// them in place.
//
// The one rule that keeps the ground solid: all chunks changed up to one moment are rebuilt as a batch, and the old
// meshes and shapes of all of them stay until every new mesh AND every new shape is ready. Then they are swapped in one
// frame. What is seen and touched is therefore always the whole field as it was at one moment: no hole, no crack, no
// visible ground without a shape.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Tasks/Task.h"
#include "Volume/TerraVolumeMesh.h"
#include "Volume/TerraVolumeShape.h"
#include "TerraVolumeActor.generated.h"

class ACharacter;
class UBoxComponent;
class UMaterialInterface;
class UTerraVolumeDebug;
class UTerraVolumeSettings;

// One chunk on its way through a worker thread.
struct FTerraVolumeJob
{
    std::shared_ptr<const terra::VolumeSnapshot> In;
    terra::VolumeMesh Mesh;
    FTerraVolumeBuffersPtr Buffers;
    Chaos::FTriangleMeshImplicitObjectPtr Shape;
    float MeshMs = 0.f, BufferMs = 0.f, CookMs = 0.f;
};
using FTerraVolumeJobPtr = TSharedPtr<FTerraVolumeJob, ESPMode::ThreadSafe>;

struct FTerraVolumeStats
{
    int32 Edits = 0, Batches = 0, Chunks = 0, Rescues = 0;
    TArray<float> EditMs;     // field change, game thread
    TArray<float> BatchMs;    // from the first edit to the swap
    TArray<float> SnapshotMs; // game thread, whole batch
    TArray<float> SwapMs;     // game thread, whole batch
    TArray<float> MeshMs, BufferMs, CookMs; // worker threads, each chunk with a surface
};

UCLASS()
class TERRABRUTA_API ATerraVolumeActor : public AActor
{
    GENERATED_BODY()
public:
    ATerraVolumeActor();
    // Creates the ground and waits until it can be stood on. False, with a line in the log, if the settings are refused.
    bool Start(const UTerraVolumeSettings& Settings);
    bool IsRunning() const { return Field.IsValid(); }
    const terra::VolumeField& Ground() const { check(Field); return *Field; }

    terra::VolumeDig Dig(const terra::VolumeBrush& Brush, float Pascal, float Capacity);
    terra::VolumeDump Dump(const FVector& From, const terra::SoilLoad& Load);
    terra::VolumePress Press(const FVector& At, float Radius, float Pascal);

    bool SaveTo(const FString& File) const;
    bool LoadFrom(const FString& File, FString& Why);
    void Flush();                                     // builds what is pending and waits for it
    bool IsBusy() const { return Batch.IsValid() || Pending.Num() > 0; }

    const FTerraVolumeStats& Stats() const { return Numbers; }
    void ResetStats() { Numbers = FTerraVolumeStats(); }
    const TArray<FTerraVolumeJobPtr>& Built() const { return Last; }     // what is on screen, by chunk
    UTerraVolumeShape* Shape(int32 Chunk) const { return Shapes[Chunk]; }
    void ShowGround(bool bShow);                      // the views of the debug component cover it
    FVector SurfaceAt(double X, double Y) const;                         // cm, first ground from above

    DECLARE_MULTICAST_DELEGATE_OneParam(FOnSwapped, const TArray<int32>& /*Chunks*/);
    FOnSwapped OnSwapped;

    virtual void Tick(float Dt) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    struct FBatch
    {
        std::atomic<bool> bCancel{false};
        TArray<FTerraVolumeJobPtr> Jobs;
        TArray<UE::Tasks::FTask> Tasks;
        double Since = 0.0;
        bool IsDone() const;
    };
    struct FRecent { FBox Box; double Until; };
    void Queue(const std::vector<int>& Chunks);
    void Launch();
    void Swap();
    void Guard();
    bool Rescue(ACharacter* Who);
    void AddWalls();

    TUniquePtr<terra::VolumeField> Field;
    TSharedPtr<FBatch, ESPMode::ThreadSafe> Batch;
    TSet<int32> Pending;
    double PendingSince = 0.0;
    TArray<FTerraVolumeJobPtr> Last;
    TArray<FRecent> Recent;       // where the ground has changed lately
    FTerraVolumeStats Numbers;

    UPROPERTY(Transient) TArray<TObjectPtr<UTerraVolumeMesh>> Meshes;
    UPROPERTY(Transient) TArray<TObjectPtr<UTerraVolumeShape>> Shapes;
    UPROPERTY(Transient) TArray<TObjectPtr<UBoxComponent>> Walls;
    UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Material;
    UPROPERTY() TObjectPtr<UTerraVolumeDebug> Debug;
};