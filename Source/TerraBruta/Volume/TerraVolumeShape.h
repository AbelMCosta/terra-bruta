// The solid side of a chunk: a triangle shape cooked on a worker thread and swapped in whole. Draws nothing.
#pragma once

#include "CoreMinimal.h"
#include "Chaos/TriangleMeshImplicitObject.h"
#include "Components/PrimitiveComponent.h"
#include "Volume/VolumeMesh.h"
#include "TerraVolumeShape.generated.h"

class UBodySetup;

namespace TerraVolume
{
// Any thread. Null for a chunk without a surface.
Chaos::FTriangleMeshImplicitObjectPtr CookShape(const terra::VolumeMesh& Mesh);
}

UCLASS()
class TERRABRUTA_API UTerraVolumeShape : public UPrimitiveComponent
{
    GENERATED_BODY()
public:
    UTerraVolumeShape();
    // Takes effect at once for queries and from the next physics step for bodies. The old shape is in place until then.
    void SetShape(const Chaos::FTriangleMeshImplicitObjectPtr& Shape);
    const Chaos::FTriangleMeshImplicitObjectPtr& Shape() const { return Current; }

    virtual UBodySetup* GetBodySetup() override;
    virtual FBoxSphereBounds CalcBounds(const FTransform& LocalToWorld) const override;

private:
    UPROPERTY(Transient) TObjectPtr<UBodySetup> Body;
    Chaos::FTriangleMeshImplicitObjectPtr Current;
};