#include "Volume/TerraVolumeMesh.h"

#include "DynamicMeshBuilder.h"
#include "Engine/Engine.h"
#include "LocalVertexFactory.h"
#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialRenderProxy.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveUniformShaderParametersBuilder.h"
#include "DistanceFieldAtlas.h"
#include "MeshCardBuild.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "StaticMeshResources.h"

class FTerraVolumeBuffers
{
public:
    explicit FTerraVolumeBuffers(int32 NumVertices) : Factory(ERHIFeatureLevel::SM5, "FTerraVolumeBuffers")
    {
        // The arrays stay in memory: a proxy that is made again (visibility, material) uploads them again.
        Vertices.StaticMeshVertexBuffer.Init(uint32(NumVertices), 4, true);
        Vertices.ColorVertexBuffer.Init(uint32(NumVertices), true);
    }
    // The renderer may still read the distances in the frame that removes the last proxy.
    ~FTerraVolumeBuffers()
    {
        if (Distances) { BeginCleanup(Distances); }
        if (Cards) { BeginCleanup(Cards); }
    }
    // Render thread. The old and the new proxy of a component may share the buffers for a moment.
    void AddUser(FRHICommandListBase& RHICmdList)
    {
        if (Users++ > 0) { return; }
        Vertices.PositionVertexBuffer.InitResource(RHICmdList);
        Vertices.StaticMeshVertexBuffer.InitResource(RHICmdList);
        Vertices.ColorVertexBuffer.InitResource(RHICmdList);
        Indices.InitResource(RHICmdList);
        FLocalVertexFactory::FDataType Data;
        Vertices.PositionVertexBuffer.BindPositionVertexBuffer(&Factory, Data);
        Vertices.StaticMeshVertexBuffer.BindTangentVertexBuffer(&Factory, Data);
        Vertices.StaticMeshVertexBuffer.BindPackedTexCoordVertexBuffer(&Factory, Data);
        Vertices.ColorVertexBuffer.BindColorVertexBuffer(&Factory, Data);
        Factory.SetData(RHICmdList, Data);
        Factory.InitResource(RHICmdList);
    }
    void RemoveUser()
    {
        if (--Users > 0) { return; }
        Factory.ReleaseResource();
        Indices.ReleaseResource();
        Vertices.ColorVertexBuffer.ReleaseResource();
        Vertices.StaticMeshVertexBuffer.ReleaseResource();
        Vertices.PositionVertexBuffer.ReleaseResource();
    }

    FStaticMeshVertexBuffers Vertices;
    FDynamicMeshIndexBuffer32 Indices;
    FLocalVertexFactory Factory;
    FBox3f Bounds = FBox3f(ForceInit);
    FDistanceFieldVolumeData* Distances = nullptr;
    FCardRepresentationData* Cards = nullptr;
private:
    int32 Users = 0;
};

namespace TerraVolume
{
FTerraVolumeBuffersPtr MakeBuffers(const terra::VolumeMesh& Mesh)
{
    using terra::ESoil;
    if (Mesh.triangles.empty()) { return nullptr; }
    const int32 N = int32(Mesh.vertices.size());
    FTerraVolumeBuffersPtr B = MakeShared<FTerraVolumeBuffers, ESPMode::ThreadSafe>(N);
    TArray<FVector3f> Positions;
    Positions.SetNumUninitialized(N);
    float Natural[terra::kSoilCount];
    for (int32 S = 0; S < terra::kSoilCount; ++S) { Natural[S] = terra::NaturalCompaction(ESoil(S)); }
    FStaticMeshVertexBuffer& V = B->Vertices.StaticMeshVertexBuffer;
    for (int32 I = 0; I < N; ++I)
    {
        const terra::VolumeVertex& Q = Mesh.vertices[I];
        Positions[I] = FVector3f(Q.pos.x, Q.pos.y, Q.pos.z) * 100.f;
        B->Bounds += Positions[I];
        const FVector3f Normal(Q.normal.x, Q.normal.y, Q.normal.z);
        // The material reads the tangent as the direction of tool marks in the world: one for all, or edges show.
        V.SetVertexTangents(uint32(I), FVector3f(1.f, 0.f, 0.f), FVector3f(0.f, 1.f, 0.f), Normal);

        const auto W = [&Q](ESoil S) { return float(Q.weight[int32(S)]) / 255.f; };
        // Broken rock has no texture of its own: stones with the colour of the rock they come from.
        float Gravel = W(ESoil::Gravel), Rock = W(ESoil::Bedrock);
        Gravel += 0.65f * W(ESoil::Rubble);
        Rock += 0.35f * W(ESoil::Rubble);
        V.SetVertexUV(uint32(I), 0, FVector2f(W(ESoil::Sand), W(ESoil::Clay)));
        V.SetVertexUV(uint32(I), 1, FVector2f(Gravel, W(ESoil::Mud)));
        V.SetVertexUV(uint32(I), 2, FVector2f(Rock, W(ESoil::CoalOre)));
        V.SetVertexUV(uint32(I), 3, FVector2f(W(ESoil::IronOre) + W(ESoil::CopperOre) + W(ESoil::GoldOre), 0.5f * W(ESoil::CopperOre) + W(ESoil::GoldOre)));

        float Bank = 0.f;
        for (int32 S = 0; S < terra::kSoilCount; ++S) { Bank += Natural[S] * float(Q.weight[S]) / 255.f; }
        const float Dense = float(Q.compaction) / 255.f;
        const float Loose = FMath::Clamp((Bank - Dense) / FMath::Max(Bank, 0.01f), 0.f, 1.f);
        // Grass grows where nobody has dug, on earth that looks up.
        const float Grass = float(255 - Q.touched) / 255.f * W(ESoil::Topsoil) * FMath::SmoothStep(0.75f, 0.92f, Q.normal.z);
        B->Vertices.ColorVertexBuffer.VertexColor(uint32(I)) = FColor(Q.moisture, Q.compaction, uint8(Loose * 255.f), uint8(Grass * 255.f));
    }
    B->Vertices.PositionVertexBuffer.Init(Positions, true);
    B->Indices.Indices.SetNumUninitialized(int32(Mesh.triangles.size()));
    for (int32 I = 0; I < B->Indices.Indices.Num(); I += 3) // Unreal draws the other winding
    {
        B->Indices.Indices[I] = Mesh.triangles[I];
        B->Indices.Indices[I + 1] = Mesh.triangles[I + 2];
        B->Indices.Indices[I + 2] = Mesh.triangles[I + 1];
    }
    return B;
}

void AddDistances(FTerraVolumeBuffers& Buffers, const terra::VolumeSnapshot& In)
{
    namespace DF = DistanceField;
    // The layout of the engine's own meshes: bricks of 7 texels that share their borders, and a table that finds them.
    // Only the level that never needs streaming, at full resolution, so that light and ground change together.
    const int32 N = In.cells, Side = In.Side(), Bricks = FMath::DivideAndRoundUp(N + 2 * DF::MeshDistanceFieldObjectBorder, DF::UniqueDataBrickSize);
    const float Cm = In.voxel * 100.f, Half = 0.5f * N * Cm, Texels = float(Bricks * DF::UniqueDataBrickSize);
    const float Texel = float(N) / (Texels - 2.f * DF::MeshDistanceFieldObjectBorder); // in cells
    const float Farthest = 32767.f * In.unit * 100.f;
    const auto At = [&](float X, float Y, float Z)
    {
        const auto Split = [Side](float V, int32& I) { V = FMath::Clamp(V + 1.f, 0.f, float(Side) - 1.001f); I = int32(V); return V - float(I); };
        int32 I, J, K;
        const float U = Split(X, I), V = Split(Y, J), W = Split(Z, K);
        const auto D = [&](int32 A, int32 B, int32 C) { return float(In.samples[size_t((K + C) * Side + J + B) * Side + I + A].distance); };
        const auto Row = [&](int32 B, int32 C) { return FMath::Lerp(D(0, B, C), D(1, B, C), U); };
        return FMath::Lerp(FMath::Lerp(Row(0, 0), Row(1, 0), V), FMath::Lerp(Row(0, 1), Row(1, 1), V), W) / 32767.f;
    };
    TArray<uint32> Table;
    Table.Init(DF::InvalidBrickIndex, Bricks * Bricks * Bricks);
    TArray<uint8> Data;
    int32 Used = 0;
    for (int32 B = 0; B < Table.Num(); ++B)
    {
        const int32 Of[3] = {B % Bricks * DF::UniqueDataBrickSize, B / Bricks % Bricks * DF::UniqueDataBrickSize, B / Bricks / Bricks * DF::UniqueDataBrickSize};
        uint8 Brick[DF::BrickSize * DF::BrickSize * DF::BrickSize], Low = 255, High = 0, *Out = Brick;
        for (int32 Z = 0; Z < DF::BrickSize; ++Z)
        {
            for (int32 Y = 0; Y < DF::BrickSize; ++Y)
            {
                for (int32 X = 0; X < DF::BrickSize; ++X)
                {
                    const float D = At((Of[0] + X - 1) * Texel, (Of[1] + Y - 1) * Texel, (Of[2] + Z - 1) * Texel);
                    *Out = uint8(FMath::RoundToInt((D * 0.5f + 0.5f) * 255.f));
                    Low = FMath::Min(Low, *Out);
                    High = FMath::Max(High, *Out++);
                }
            }
        }
        if (Low == 255 || High == 0) { continue; } // far from any surface
        Table[B] = uint32(Used++);
        Data.Append(Brick, UE_ARRAY_COUNT(Brick));
    }
    FDistanceFieldVolumeData* R = new FDistanceFieldVolumeData();
    const FVector3f Middle = FVector3f(In.origin.x, In.origin.y, In.origin.z) * 100.f + FVector3f(float(In.base[0]), float(In.base[1]), float(In.base[2])) * Cm + FVector3f(Half);
    R->LocalSpaceMeshBounds = FBox3f(Middle - FVector3f(Half), Middle + FVector3f(Half));
    for (FSparseDistanceFieldMip& Mip : R->Mips)
    {
        Mip.IndirectionDimensions = FInt32Vector(Bricks);
        Mip.NumDistanceFieldBricks = Used;
        Mip.DistanceFieldToVolumeScaleBias = FVector2f(2.f, -1.f) * (Farthest / Half); // volume space is -1..1
        const float Border = DF::MeshDistanceFieldObjectBorder / Texels;
        Mip.VolumeToVirtualUVScale = FVector3f((1.f - 2.f * Border) * 0.5f);
        Mip.VolumeToVirtualUVAdd = FVector3f(0.5f);
    }
    R->AlwaysLoadedMip.Append(reinterpret_cast<const uint8*>(Table.GetData()), Table.Num() * int32(sizeof(uint32)));
    R->AlwaysLoadedMip.Append(Data);
    R->AssetName = TEXT("TerraVolume");
    Buffers.Distances = R;

    // Where Lumen keeps the light that the ground throws back: seen from six sides, each in two slices, so that the
    // inner walls of a trench are caught as well. Without this a pit in the shade is black.
    Buffers.Cards = new FCardRepresentationData();
    FMeshCardsBuildData& Cards = Buffers.Cards->MeshCardsBuildData;
    const FBox3f Box = Buffers.Bounds.ExpandBy(2.f);
    Cards.Bounds = FBox(Box);
    for (uint8 Side6 = 0; Side6 < 6; ++Side6)
    {
        for (const float Slice : {0.5f, -0.5f})
        {
            FLumenCardBuildData& Card = Cards.CardBuildData.AddDefaulted_GetRef();
            Card.AxisAlignedDirectionIndex = Side6;
            Card.OBB.AxisZ = MeshCardRepresentation::GetAxisAlignedDirection(Side6);
            Card.OBB.AxisZ.FindBestAxisVectors(Card.OBB.AxisX, Card.OBB.AxisY);
            Card.OBB.AxisX = FVector3f::CrossProduct(Card.OBB.AxisZ, Card.OBB.AxisY).GetSafeNormal();
            Card.OBB.Extent = Card.OBB.RotateLocalToCard(Box.GetExtent()).GetAbs();
            Card.OBB.Origin = Box.GetCenter() + Card.OBB.AxisZ * (Card.OBB.Extent.Z * Slice);
            Card.OBB.Extent.Z *= 0.5f;
        }
    }
}

FTerraVolumeBuffersPtr MakeBuffers(FTerraVolumeOverlay&& O)
{
    if (O.Indices.Num() == 0) { return nullptr; }
    FTerraVolumeBuffersPtr B = MakeShared<FTerraVolumeBuffers, ESPMode::ThreadSafe>(O.Positions.Num());
    for (int32 I = 0; I < O.Positions.Num(); ++I)
    {
        B->Bounds += O.Positions[I];
        const FVector3f Normal = O.Normals.IsValidIndex(I) ? O.Normals[I] : FVector3f(0.f, 0.f, 1.f);
        B->Vertices.StaticMeshVertexBuffer.SetVertexTangents(uint32(I), FVector3f(1.f, 0.f, 0.f), FVector3f(0.f, 1.f, 0.f), Normal);
        for (uint32 K = 0; K < 4; ++K) { B->Vertices.StaticMeshVertexBuffer.SetVertexUV(uint32(I), K, FVector2f::ZeroVector); }
        B->Vertices.ColorVertexBuffer.VertexColor(uint32(I)) = O.Colors.IsValidIndex(I) ? O.Colors[I] : FColor::White;
    }
    B->Vertices.PositionVertexBuffer.Init(O.Positions, true);
    B->Indices.Indices = MoveTemp(O.Indices);
    return B;
}
} // namespace TerraVolume

namespace
{
class FTerraVolumeProxy final : public FPrimitiveSceneProxy
{
public:
    explicit FTerraVolumeProxy(const UTerraVolumeMesh* C)
        : FPrimitiveSceneProxy(C), Buffers(C->Buffers()), Relevance(C->GetMaterialRelevance(GetScene().GetShaderPlatform())),
          bWire(C->bWireframe), WireColor(C->WireColor)
    {
        const UMaterialInterface* M = C->GetMaterial(0);
        Material = (M ? M : UMaterial::GetDefaultMaterial(MD_Surface))->GetRenderProxy();
        bSupportsDistanceFieldRepresentation = Buffers->Distances != nullptr;
        UpdateVisibleInLumenScene(); // the base class decided before it could know about the distances
    }
    virtual SIZE_T GetTypeHash() const override { static size_t Unique; return reinterpret_cast<size_t>(&Unique); }
    virtual uint32 GetMemoryFootprint() const override { return uint32(sizeof(*this) + GetAllocatedSize()); }
    virtual void GetDistanceFieldAtlasData(const FDistanceFieldVolumeData*& Out, float& SelfShadowBias) const override { Out = Buffers->Distances; SelfShadowBias = 0.f; }
    virtual const FCardRepresentationData* GetMeshCardRepresentation() const override { return Buffers->Cards; }
    virtual bool HasDistanceFieldRepresentation() const override { return Buffers->Distances != nullptr && AffectsDistanceFieldLighting(); }
    virtual void CreateRenderThreadResources(FRHICommandListBase& RHICmdList) override { Buffers->AddUser(RHICmdList); }
    virtual void DestroyRenderThreadResources() override { Buffers->RemoveUser(); }

    virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
    {
        FPrimitiveViewRelevance R;
        const bool bDynamic = bWire || (AllowDebugViewmodes() && View->Family->EngineShowFlags.Wireframe);
        R.bDrawRelevance = IsShown(View);
        R.bShadowRelevance = IsShadowCast(View);
        R.bStaticRelevance = !bDynamic;
        R.bDynamicRelevance = bDynamic;
        R.bRenderInMainPass = ShouldRenderInMainPass();
        R.bUsesLightingChannels = GetLightingChannelMask() != GetDefaultLightingChannelMask();
        R.bRenderCustomDepth = ShouldRenderCustomDepth();
        Relevance.SetPrimitiveViewRelevance(R);
        R.bVelocityRelevance = DrawsVelocity() && R.bOpaque && R.bRenderInMainPass;
        return R;
    }
    virtual void DrawStaticElements(FStaticPrimitiveDrawInterface* PDI) override
    {
        if (bWire) { return; }
        FMeshBatch Mesh;
        Fill(Mesh);
        Mesh.MaterialRenderProxy = Material;
        Mesh.Elements[0].PrimitiveUniformBuffer = GetUniformBuffer();
        PDI->DrawMesh(Mesh, FLT_MAX);
    }
    virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views, const FSceneViewFamily& Family, uint32 Visible, FMeshElementCollector& Collector) const override
    {
        FColoredMaterialRenderProxy* Lines = new FColoredMaterialRenderProxy(GEngine->WireframeMaterial->GetRenderProxy(), WireColor);
        Collector.RegisterOneFrameMaterialProxy(Lines);
        for (int32 V = 0; V < Views.Num(); ++V)
        {
            if (!(Visible & (1u << V))) { continue; }
            FMeshBatch& Mesh = Collector.AllocateMesh();
            Fill(Mesh);
            Mesh.MaterialRenderProxy = Lines;
            Mesh.bWireframe = true;
            FDynamicPrimitiveUniformBuffer& Uniform = Collector.AllocateOneFrameResource<FDynamicPrimitiveUniformBuffer>();
            FPrimitiveUniformShaderParametersBuilder Builder;
            BuildUniformShaderParameters(Builder);
            Uniform.Set(Collector.GetRHICommandList(), Builder);
            Mesh.Elements[0].PrimitiveUniformBufferResource = &Uniform.UniformBuffer;
            Collector.AddMesh(V, Mesh);
        }
    }

private:
    void Fill(FMeshBatch& Mesh) const
    {
        FMeshBatchElement& E = Mesh.Elements[0];
        E.IndexBuffer = &Buffers->Indices;
        E.FirstIndex = 0;
        E.NumPrimitives = uint32(Buffers->Indices.Indices.Num() / 3);
        E.MinVertexIndex = 0;
        E.MaxVertexIndex = Buffers->Vertices.PositionVertexBuffer.GetNumVertices() - 1;
        Mesh.VertexFactory = &Buffers->Factory;
        Mesh.Type = PT_TriangleList;
        Mesh.LODIndex = 0; // a static batch without a level is never chosen
        Mesh.ReverseCulling = IsLocalToWorldDeterminantNegative();
        Mesh.DepthPriorityGroup = SDPG_World;
        Mesh.bCanApplyViewModeOverrides = !bWire;
        Mesh.CastShadow = true;
        Mesh.bUseForMaterial = true;
        Mesh.bUseForDepthPass = true;
        Mesh.bUseAsOccluder = ShouldUseAsOccluder();
    }

    FTerraVolumeBuffersPtr Buffers;
    FMaterialRelevance Relevance;
    const FMaterialRenderProxy* Material = nullptr;
    bool bWire;
    FLinearColor WireColor;
};
} // namespace

UTerraVolumeMesh::UTerraVolumeMesh()
{
    PrimaryComponentTick.bCanEverTick = false;
    SetCollisionEnabled(ECollisionEnabled::NoCollision); // the shape players touch is UTerraVolumeShape
    SetGenerateOverlapEvents(false);
    CanCharacterStepUpOn = ECB_No;
    // Shadows are drawn again only where a chunk has been replaced.
    ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
}

void UTerraVolumeMesh::SetBuffers(const FTerraVolumeBuffersPtr& InBuffers)
{
    Current = InBuffers;
    UpdateBounds();
    MarkRenderStateDirty(); // proxies of all chunks changed in this frame are replaced together at its end
}

FPrimitiveSceneProxy* UTerraVolumeMesh::CreateSceneProxy() { return Current.IsValid() ? new FTerraVolumeProxy(this) : nullptr; }

FBoxSphereBounds UTerraVolumeMesh::CalcBounds(const FTransform& LocalToWorld) const
{
    return Current.IsValid() ? FBoxSphereBounds(FBox(Current->Bounds)).TransformBy(LocalToWorld) : FBoxSphereBounds(LocalToWorld.GetLocation(), FVector::ZeroVector, 0.0);
}