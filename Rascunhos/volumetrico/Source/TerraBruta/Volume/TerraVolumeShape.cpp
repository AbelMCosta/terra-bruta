#include "Volume/TerraVolumeShape.h"

#include "PhysicsEngine/BodySetup.h"

namespace
{
template <class Index>
Chaos::FTriangleMeshImplicitObjectPtr Cook(const terra::VolumeMesh& Mesh)
{
    Chaos::FTriangleMeshImplicitObject::ParticlesType Points;
    Points.AddParticles(int32(Mesh.vertices.size()));
    for (int32 I = 0; I < int32(Mesh.vertices.size()); ++I)
    {
        const terra::Vec3& P = Mesh.vertices[I].pos;
        Points.SetX(I, Chaos::FVec3f(P.x * 100.f, P.y * 100.f, P.z * 100.f));
    }
    TArray<Chaos::TVec3<Index>> Triangles;
    Triangles.Reserve(int32(Mesh.triangles.size() / 3));
    for (size_t T = 0; T < Mesh.triangles.size(); T += 3)
    {
        const uint32 A = Mesh.triangles[T], B = Mesh.triangles[T + 1], C = Mesh.triangles[T + 2];
        // Slivers without a direction give contacts without one.
        const terra::Vec3& O = Mesh.vertices[A].pos;
        if (terra::Length(terra::Cross(Mesh.vertices[B].pos - O, Mesh.vertices[C].pos - O)) < 1e-7f) { continue; }
        Triangles.Add(Chaos::TVec3<Index>(Index(A), Index(B), Index(C)));
    }
    if (Triangles.Num() == 0) { return nullptr; }
    Chaos::FTriangleMeshImplicitObjectPtr Shape(new Chaos::FTriangleMeshImplicitObject(MoveTemp(Points), MoveTemp(Triangles), TArray<uint16>()));
    Shape->SetDoCollide(false); // as the engine's own cook does: simple shapes meet it through the complex channel
    return Shape;
}
} // namespace

Chaos::FTriangleMeshImplicitObjectPtr TerraVolume::CookShape(const terra::VolumeMesh& Mesh)
{
    if (Mesh.triangles.empty()) { return nullptr; }
    return Mesh.vertices.size() < MAX_uint16 ? Cook<uint16>(Mesh) : Cook<int32>(Mesh);
}

UTerraVolumeShape::UTerraVolumeShape()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetCollisionProfileName(TEXT("BlockAll"));
    SetGenerateOverlapEvents(false);
    SetMobility(EComponentMobility::Static);
    SetHiddenInGame(true);
    SetCastShadow(false);
    bCanEverAffectNavigation = false;
}

UBodySetup* UTerraVolumeShape::GetBodySetup() { return Current.IsValid() ? Body : nullptr; }

void UTerraVolumeShape::SetShape(const Chaos::FTriangleMeshImplicitObjectPtr& Shape)
{
    if (!Body)
    {
        Body = NewObject<UBodySetup>(this, NAME_None, RF_Transient);
        Body->BodySetupGuid = FGuid::NewGuid();
        Body->CollisionTraceFlag = CTF_UseComplexAsSimple;
        Body->bGenerateMirroredCollision = false;
        Body->bDoubleSidedGeometry = true;
    }
    DestroyPhysicsState();
    Current = Shape;
    Body->TriMeshGeometries.Reset();
    if (Shape.IsValid()) { Body->TriMeshGeometries.Add(Shape); }
    Body->bCreatedPhysicsMeshes = true; // cooked by us
    UpdateBounds();
    if (Shape.IsValid()) { CreatePhysicsState(); }
}

FBoxSphereBounds UTerraVolumeShape::CalcBounds(const FTransform& LocalToWorld) const
{
    if (!Current.IsValid()) { return FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.0); }
    const Chaos::FAABB3 Box = Current->BoundingBox();
    return FBoxSphereBounds(FBox(FVector(Box.Min()), FVector(Box.Max()))).TransformBy(LocalToWorld);
}