// The visible side of a chunk: a mesh component of our own whose buffers are filled on a worker thread. The game thread
// only hands over a pointer. Drawn from cached commands like a static mesh, not rebuilt every frame.
#pragma once

#include "CoreMinimal.h"
#include "Components/MeshComponent.h"
#include "Volume/VolumeMesh.h"
#include "TerraVolumeMesh.generated.h"

// Vertex and index buffers. Filled once, on any thread, then only read.
class FTerraVolumeBuffers;
using FTerraVolumeBuffersPtr = TSharedPtr<FTerraVolumeBuffers, ESPMode::ThreadSafe>;

// A debug surface: positions in cm, one colour a vertex, no light.
struct FTerraVolumeOverlay
{
    TArray<FVector3f> Positions;
    TArray<FVector3f> Normals;
    TArray<FColor> Colors;
    TArray<uint32> Indices;   // in the order Unreal draws
};

namespace TerraVolume
{
// Null for a chunk without a surface. Positions become cm from the core's origin; layout as in Terrain/MATERIALS.md.
FTerraVolumeBuffersPtr MakeBuffers(const terra::VolumeMesh& Mesh);
// Gives the engine the distances the core already has. Without them the light of Lumen does not know this ground: the sky
// shines through it into tunnels. Call before the buffers are used.
void AddDistances(FTerraVolumeBuffers& Buffers, const terra::VolumeSnapshot& Snapshot);
FTerraVolumeBuffersPtr MakeBuffers(FTerraVolumeOverlay&& Overlay);
}

UCLASS()
class TERRABRUTA_API UTerraVolumeMesh : public UMeshComponent
{
    GENERATED_BODY()
public:
    UTerraVolumeMesh();
    void SetBuffers(const FTerraVolumeBuffersPtr& InBuffers);
    const FTerraVolumeBuffersPtr& Buffers() const { return Current; }

    bool bWireframe = false;            // lines instead of faces, in WireColor
    FLinearColor WireColor = FLinearColor::White;

    virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;
    virtual int32 GetNumMaterials() const override { return 1; }

private:
    FTerraVolumeBuffersPtr Current;
};