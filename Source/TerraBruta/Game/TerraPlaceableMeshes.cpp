#include "Game/TerraPlaceableMeshes.h"

#include "Async/Async.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "TerraWorldSubsystem.h"
#include "Vehicles/TerraVehicleMeshes.h"

namespace TerraYardMesh
{
constexpr float Dirt = 0.42f;
constexpr float Far[2] = {22.f, 60.f};    // m, where the simpler meshes take over
constexpr float Cells[2] = {4.5f, 12.f};  // cm

// Merges the vertices of a piece that share a cell and face the same way; what collapses disappears.
static FTerraMesh Simpler(const FTerraMesh& In, float Cell)
{
    FTerraMesh Out;
    for (int32 M = 0; M < TerraMatCount; ++M)
    {
        const FTerraVehSection& S = In.Sections[M];
        FTerraVehSection& D = Out.Sections[M];
        TMap<TTuple<FIntVector, int32>, int32> Seen;
        TArray<int32> Map, Count;
        for (int32 I = 0; I < S.Pos.Num(); ++I)
        {
            const FVector& N = S.Nrm[I];
            const FVector A = N.GetAbs();
            const int32 Axis = A.X > A.Y ? (A.X > A.Z ? 0 : 2) : (A.Y > A.Z ? 1 : 2);
            const int32 Side = Axis * 2 + (N[Axis] < 0.0 ? 1 : 0) + 8 * int32(S.Col[I].A);
            const FIntVector Box(FMath::FloorToInt32(S.Pos[I].X / Cell), FMath::FloorToInt32(S.Pos[I].Y / Cell), FMath::FloorToInt32(S.Pos[I].Z / Cell));
            int32& Id = Seen.FindOrAdd(MakeTuple(Box, Side), INDEX_NONE);
            if (Id == INDEX_NONE)
            {
                Id = D.Pos.Add(S.Pos[I]);
                D.Nrm.Add(N); D.UV.Add(S.UV[I]); D.Col.Add(S.Col[I]); D.Tan.Add(S.Tan[I]);
                Count.Add(1);
            }
            else { D.Pos[Id] += S.Pos[I]; D.Nrm[Id] += N; ++Count[Id]; }
            Map.Add(Id);
        }
        for (int32 I = 0; I < D.Pos.Num(); ++I) { D.Pos[I] /= double(Count[I]); D.Nrm[I] = D.Nrm[I].GetSafeNormal(1.e-8, FVector::UpVector); }
        for (int32 I = 0; I + 2 < S.Tri.Num(); I += 3)
        {
            const int32 A = Map[S.Tri[I]], B = Map[S.Tri[I + 1]], C = Map[S.Tri[I + 2]];
            if (A != B && B != C && A != C) { D.Tri.Append({A, B, C}); }
        }
    }
    return Out;
}

static FMeshDescription Describe(TConstArrayView<const FTerraMesh*> Meshes, const TArray<int32>& Slots)
{
    FMeshDescription D;
    FStaticMeshAttributes At(D);
    At.Register();
    TVertexAttributesRef<FVector3f> Pos = At.GetVertexPositions();
    TVertexInstanceAttributesRef<FVector3f> Nrm = At.GetVertexInstanceNormals(), Tan = At.GetVertexInstanceTangents();
    TVertexInstanceAttributesRef<float> Sign = At.GetVertexInstanceBinormalSigns();
    TVertexInstanceAttributesRef<FVector2f> UV = At.GetVertexInstanceUVs();
    TVertexInstanceAttributesRef<FVector4f> Col = At.GetVertexInstanceColors();
    TPolygonGroupAttributesRef<FName> Names = At.GetPolygonGroupMaterialSlotNames();
    TArray<FVertexInstanceID> Id;
    for (int32 Slot : Slots)
    {
        const FPolygonGroupID Group = D.CreatePolygonGroup();
        Names[Group] = FName(TEXT("Slot"), Slot + 1);
        for (const FTerraMesh* M : Meshes)
        {
            const FTerraVehSection& S = M->Sections[Slot];
            Id.Reset();
            for (int32 I = 0; I < S.Pos.Num(); ++I)
            {
                const FVertexID V = D.CreateVertex();
                Pos[V] = FVector3f(S.Pos[I]);
                const FVertexInstanceID K = D.CreateVertexInstance(V);
                Nrm[K] = FVector3f(S.Nrm[I]);
                const bool bTan = S.Tan.IsValidIndex(I) && !S.Tan[I].TangentX.IsNearlyZero();
                Tan[K] = bTan ? FVector3f(S.Tan[I].TangentX) : FVector3f(FVector(S.Nrm[I].Y, S.Nrm[I].Z, S.Nrm[I].X).Cross(S.Nrm[I]).GetSafeNormal());
                Sign[K] = bTan && S.Tan[I].bFlipTangentY ? -1.f : 1.f;
                UV.Set(K, 0, FVector2f(S.UV[I]));
                const FLinearColor C(S.Col[I]); // the builder encodes to sRGB again, so decoding here keeps the bytes
                Col[K] = FVector4f(C.R, C.G, C.B, C.A);
                Id.Add(K);
            }
            for (int32 I = 0; I + 2 < S.Tri.Num(); I += 3)
            {
                const FVertexInstanceID T[3] = {Id[S.Tri[I]], Id[S.Tri[I + 1]], Id[S.Tri[I + 2]]};
                D.CreateTriangle(Group, MakeArrayView(T, 3));
            }
        }
    }
    return D;
}

struct FShape
{
    TArray<FMeshDescription> Lods;
    TArray<int32> Slots;
    float Radius = 100.f;
    int32 Triangles = 0;
};

static FShape Make(TerraYard::EPiece Id)
{
    const TerraYard::FPiece& P = TerraYard::Piece(Id);
    FTerraMesh M, D;
    M.GroundZ = D.GroundZ = P.GroundZ;
    P.Build(M, D);
    if (!P.bRaw)
    {
        M.Finish();
        D.Finish();
        for (FTerraMesh* One : {&M, &D})
        {
            for (FTerraVehSection& S : One->Sections)
            {
                for (int32 I = 0; I < S.Pos.Num(); ++I)
                {
                    const float Up = 0.55f + 0.45f * float(FMath::Max(S.Nrm[I].Z, 0.0)); // lies on what faces up
                    S.Col[I].G = FMath::Max(S.Col[I].G, uint8(255.f * FMath::Clamp(Up * TerraYard::RockDust(Id, FVector3f(S.Pos[I] * 0.01)), 0.f, 1.f)));
                }
            }
        }
    }
    FShape R;
    FBox Box(ForceInit);
    for (int32 K = 0; K < TerraMatCount; ++K)
    {
        if (M.Sections[K].Tri.Num() > 0 || D.Sections[K].Tri.Num() > 0) { R.Slots.Add(K); }
        for (const FVector& V : M.Sections[K].Pos) { Box += V; }
    }
    R.Radius = float(Box.GetExtent().Size());
    R.Triangles = M.NumTriangles() + D.NumTriangles();
    const FTerraMesh* Near[] = {&M, &D};
    R.Lods.Add(Describe(Near, R.Slots));
    if (P.bRaw) { return R; }
    for (float Cell : Cells)
    {
        const FTerraMesh Less = Simpler(M, Cell);
        if (Less.NumTriangles() == 0) { break; }
        const FTerraMesh* One[] = {&Less};
        R.Lods.Add(Describe(One, R.Slots));
    }
    return R;
}
}

struct UTerraPlaceableMeshes::FJob { TFuture<TerraYardMesh::FShape> Work; };

void UTerraPlaceableMeshes::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Collection.InitializeDependency<UTerraVehicleMeshes>();
    Left = int32(TerraYard::EPiece::Count);
    Meshes.SetNum(Left);
    Materials.SetNum(TerraMatCount);
    for (int32 I = 0; I < Left; ++I)
    {
        TSharedPtr<FJob> Job = MakeShared<FJob>();
        Job->Work = Async(EAsyncExecution::ThreadPool, [I] { return TerraYardMesh::Make(TerraYard::EPiece(I)); });
        Jobs.Add(Job);
    }
}

void UTerraPlaceableMeshes::Deinitialize()
{
    for (TSharedPtr<FJob>& Job : Jobs) { if (Job) { Job->Work.Wait(); } }
    Jobs.Reset();
    Left = 0;
    Super::Deinitialize();
}

TStatId UTerraPlaceableMeshes::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraPlaceableMeshes, STATGROUP_Tickables); }

void UTerraPlaceableMeshes::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    for (int32 I = 0; I < Jobs.Num(); ++I) { if (Jobs[I] && Jobs[I]->Work.IsReady()) { Mesh(TerraYard::EPiece(I)); return; } }
}

UMaterialInterface* UTerraPlaceableMeshes::Material(int32 Slot)
{
    if (!Materials[Slot])
    {
        UMaterialInterface* Base = GetWorld()->GetSubsystem<UTerraVehicleMeshes>()->Material(Slot);
        UMaterialInstanceDynamic* M = Base ? UMaterialInstanceDynamic::Create(Base, this) : nullptr;
        if (M) { M->SetScalarParameterValue(TEXT("Dirt"), TerraYardMesh::Dirt); }
        Materials[Slot] = M ? static_cast<UMaterialInterface*>(M) : Base;
    }
    return Materials[Slot];
}

UStaticMesh* UTerraPlaceableMeshes::Mesh(TerraYard::EPiece Id)
{
    const int32 I = int32(Id);
    if (!Jobs.IsValidIndex(I) || !Jobs[I]) { return Meshes.IsValidIndex(I) ? Meshes[I].Get() : nullptr; }
    TerraYardMesh::FShape S = Jobs[I]->Work.Consume();
    Jobs[I].Reset();
    --Left;
    const double Start = FPlatformTime::Seconds();
    UStaticMesh* Mesh = NewObject<UStaticMesh>(this, NAME_None, RF_Transient);
    TArray<FStaticMaterial> Slots;
    for (int32 K : S.Slots)
    {
        FStaticMaterial M(Material(K), FName(TEXT("Slot"), K + 1));
#if WITH_EDITORONLY_DATA
        M.ImportedMaterialSlotName = M.MaterialSlotName;
#endif
        Slots.Add(M);
    }
    Mesh->SetStaticMaterials(Slots);
    TArray<const FMeshDescription*> Lods;
    for (const FMeshDescription& D : S.Lods) { Lods.Add(&D); }
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bFastBuild = true;
    Params.bCommitMeshDescription = false;
    Params.bMarkPackageDirty = false;
    Params.PerLODOverrides.SetNum(Lods.Num());
    for (UStaticMesh::FBuildMeshDescriptionsLODParams& P : Params.PerLODOverrides) { P.bUseFullPrecisionUVs = true; } // metres
    Mesh->BuildFromMeshDescriptions(Lods, Params);
    if (FStaticMeshRenderData* Data = Mesh->GetRenderData())
    {
        Data->ScreenSize[0].Default = 100.f;
        for (int32 K = 1; K < Lods.Num(); ++K) { Data->ScreenSize[K].Default = 1.78f * S.Radius / (TerraYardMesh::Far[K - 1] * 100.f); }
    }
    Meshes[I] = Mesh;
    UE_LOG(LogTerra, Log, TEXT("Placeable mesh %d: %d triangles, %.1f ms"), I, S.Triangles, 1000.0 * (FPlatformTime::Seconds() - Start));
    return Mesh;
}