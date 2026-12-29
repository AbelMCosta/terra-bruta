// Grass tufts around the camera. Each patch covers one soil chunk and is rebuilt when that soil
// changes, so grass vanishes where the simulation removed it. The same patches carry the litter of
// small clods and stones (TerraDebris.cpp).
#include "Terrain/TerraTerrainActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "TerraWorldSubsystem.h"

namespace
{
constexpr int32 kGrassPatches = 80;
constexpr float kGrassRadius = 42.f;    // m: M_Grass has shrunk every tuft to nothing by here (FadeEnd), so a wider ring is drawn but never seen
constexpr float kLitterRadius = 34.f;   // m, pieces further away are under a pixel
constexpr int32 kTuftsPerSide = 64;     // per 16 m chunk: one tuft each 25 cm, close enough to hide the ground

// Bent blades, unit = cm, up to 52 cm tall. UV.y runs from root 0 to tip 1. Distant levels have fewer, wider blades.
void DescribeTuft(FMeshDescription& D, int32 Blades, int32 Segments, float Widen)
{
    FStaticMeshAttributes A(D);
    A.Register();
    TVertexAttributesRef<FVector3f> Positions = A.GetVertexPositions();
    TVertexInstanceAttributesRef<FVector3f> Normals = A.GetVertexInstanceNormals();
    TVertexInstanceAttributesRef<FVector3f> Tangents = A.GetVertexInstanceTangents();
    TVertexInstanceAttributesRef<float> Signs = A.GetVertexInstanceBinormalSigns();
    TVertexInstanceAttributesRef<FVector2f> UVs = A.GetVertexInstanceUVs();
    const FPolygonGroupID Group = D.CreatePolygonGroup();
    A.GetPolygonGroupMaterialSlotNames()[Group] = FName(TEXT("Grass"));

    FRandomStream R(7);
    for (int32 B = 0; B < Blades; ++B)
    {
        // Stylised meadow: clear leaves, many short and few long, each arching over under its own weight.
        const float Long = FMath::Square(R.FRand()), Height = FMath::Lerp(15.f, 52.f, Long);
        const float Yaw = R.FRandRange(0.f, 2.f * UE_PI), Out = 16.f * FMath::Sqrt(R.FRand());
        const float Lean = R.FRandRange(0.1f, 0.35f), Droop = R.FRandRange(0.25f, 0.95f);  // rad: at the root, added to the tip
        const float Half = R.FRandRange(0.4f, 0.75f) * Widen, Twist = R.FRandRange(-0.7f, 0.7f);
        const FVector3f Dir(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.f);
        const float RootYaw = R.FRandRange(0.f, 2.f * UE_PI);
        FVector3f At(FMath::Cos(RootYaw) * Out, FMath::Sin(RootYaw) * Out, 0.f);
        TArray<FVertexInstanceID, TInlineAllocator<16>> Id;
        for (int32 K = 0; K <= Segments; ++K)
        {
            const float V = float(K) / Segments, Angle = Lean + Droop * V * V;
            const FVector3f Along = Dir * FMath::Sin(Angle) + FVector3f(0.f, 0.f, FMath::Cos(Angle));
            const float Turn = Yaw + 0.5f * UE_PI + Twist * V;
            const FVector3f Side(FMath::Cos(Turn), FMath::Sin(Turn), 0.f);
            const float Wide = Half * (V < 0.35f ? FMath::Lerp(0.75f, 1.f, V / 0.35f) : 1.f - FMath::Square((V - 0.35f) / 0.65f));
            const int32 Count = K == Segments ? 1 : 2; // ends in a point
            for (int32 E = 0; E < Count; ++E)
            {
                const FVertexID Vertex = D.CreateVertex();
                Positions[Vertex] = At + Side * (Count == 1 ? 0.f : E == 0 ? -Wide : Wide);
                const FVertexInstanceID I = D.CreateVertexInstance(Vertex);
                // Mostly upward normals: grass is lit like the ground it grows on.
                Normals[I] = (Dir * 0.35f + FVector3f(0.f, 0.f, 1.f)).GetSafeNormal();
                Tangents[I] = Side;
                Signs[I] = 1.f;
                UVs.Set(I, 0, FVector2f(Count == 1 ? 0.5f : float(E), V));
                Id.Add(I);
            }
            At += Along * (Height / Segments);
        }
        const auto Face = [&](int32 I, int32 J, int32 K)
        {
            const TArray<FVertexInstanceID> Triangle = {Id[I], Id[J], Id[K]};
            D.CreateTriangle(Group, Triangle); // the material is two-sided
        };
        for (int32 K = 0; K < Segments - 1; ++K) { Face(2 * K, 2 * K + 2, 2 * K + 1); Face(2 * K + 1, 2 * K + 2, 2 * K + 3); }
        const int32 Last = 2 * (Segments - 1);
        Face(Last, Last + 2, Last + 1);
    }
}
UStaticMesh* BuildGrassTuft(UObject* Outer, UMaterialInterface* Material)
{
    FMeshDescription D[3];
    DescribeTuft(D[0], 20, 3, 1.f);
    DescribeTuft(D[1], 12, 2, 1.8f);
    DescribeTuft(D[2], 5, 2, 3.6f);
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, FName(TEXT("GrassTuft")), RF_Transient);
    Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, FName(TEXT("Grass")), FName(TEXT("Grass"))));
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bBuildSimpleCollision = false;
    Params.bFastBuild = true;
    Params.bCommitMeshDescription = false;
    const TArray<const FMeshDescription*> Lods = {&D[0], &D[1], &D[2]};
    Mesh->SetNumSourceModels(3);
    Mesh->BuildFromMeshDescriptions(Lods, Params);
    if (FStaticMeshRenderData* Data = Mesh->GetRenderData())
    {
        Data->ScreenSize[0].Default = 1.f;     // measured per tuft, about 0.35 m in radius
        Data->ScreenSize[1].Default = 0.05f;    // from about 12 m
        Data->ScreenSize[2].Default = 0.022f;   // from about 28 m
    }
    return Mesh;
}

float GrassHash(int32 X, int32 Y, uint32 Salt)
{
    uint32 H = uint32(X) * 0x85EBCA77u ^ uint32(Y) * 0xC2B2AE3Du ^ Salt * 0x9E3779B1u;
    H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
    return float(H >> 8) / 16777216.f;
}
}

void ATerraTerrainActor::SetupGrass()
{
    Tuft = BuildGrassTuft(this, GrassMaterial);
    Patches.SetNum(kGrassPatches);
    for (int32 P = 0; P < kGrassPatches; ++P)
    {
        UInstancedStaticMeshComponent* M = NewObject<UInstancedStaticMeshComponent>(this, FName(*FString::Printf(TEXT("Grass%d"), P)), RF_Transient);
        M->SetMobility(EComponentMobility::Movable);
        M->SetStaticMesh(Tuft);
        M->SetNumCustomDataFloats(1); // moisture: yellow when dry, dark when wet
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->SetCanEverAffectNavigation(false);
        M->SetCastShadow(false); // contact shadows are enough at this size
        M->bAffectDynamicIndirectLighting = false; // the ground below already gives this light
        M->bAffectDistanceFieldLighting = false;
        M->SetCullDistances(int32(kGrassRadius * 100.f), int32(kGrassRadius * 100.f) + 100);
        M->SetupAttachment(RootComponent);
        M->RegisterComponent();
        GrassMeshes.Add(M);
        LitterMeshes.Add(NewInstances(FString::Printf(TEXT("LitterClods%d"), P), PieceShapes[6], true, 32.f));
        LitterMeshes.Add(NewInstances(FString::Printf(TEXT("LitterStones%d"), P), PieceShapes[7], true, 32.f));
    }
}

void ATerraTerrainActor::FlattenGrass(const FVector& Centre, const FVector& Dir, float Width)
{
    const int32 Nx = ChunksX * ChunkCells, Ny = ChunksY * ChunkCells;
    if (Pressed.Num() != Nx * Ny) { Pressed.Init(0, Nx * Ny); }
    const terra::Vec3 O = World->Terrain().Origin();
    const uint8 Way = uint8(1 + FMath::Clamp(FMath::FloorToInt32((FMath::Atan2(Dir.Y, Dir.X) / (2.0 * UE_PI) + 0.5) * 255.0), 0, 254));
    const FVector Across(-Dir.Y, Dir.X, 0.0);
    const int32 Steps = FMath::CeilToInt32(Width / (Cell * 0.7f));
    for (int32 S = 0; S <= Steps; ++S)
    {
        const FVector P = Centre + Across * (Width * (double(S) / Steps - 0.5));
        const int32 X = FMath::FloorToInt32((P.X - O.x) / Cell + 0.5), Y = FMath::FloorToInt32((P.Y - O.y) / Cell + 0.5);
        if (X < 0 || Y < 0 || X >= Nx || Y >= Ny || Pressed[Y * Nx + X] == Way) { continue; }
        Pressed[Y * Nx + X] = Way;
        const int32 Chunk = (Y / ChunkCells) * ChunksX + X / ChunkCells;
        for (FGrassPatch& G : Patches) { if (G.Chunk == Chunk) { G.bPressed = true; } }
    }
}

void ATerraTerrainActor::UpdateGrass(const FVector& View)
{
    const terra::ITerrain& T = World->Terrain();
    const terra::Vec3 O = T.Origin(), V = TerraUnits::ToCore(View);
    const float Side = ChunkCells * Cell;
    const auto Distance = [&](int32 C)
    {
        const float X = O.x + float(C % ChunksX) * Side, Y = O.y + float(C / ChunksX) * Side;
        const float Dx = FMath::Max3(X - V.x, V.x - X - Side, 0.f), Dy = FMath::Max3(Y - V.y, V.y - Y - Side, 0.f);
        return FMath::Sqrt(Dx * Dx + Dy * Dy);
    };
    // Release patches left behind, then find the nearest chunk without one, or one that changed.
    const double Now = GetWorld()->GetTimeSeconds();
    int32 Free = INDEX_NONE, BestPatch = INDEX_NONE, BestChunk = INDEX_NONE;
    float Best = kGrassRadius;
    TSet<int32> Covered;
    for (int32 P = 0; P < Patches.Num(); ++P)
    {
        FGrassPatch& G = Patches[P];
        if (G.Chunk != INDEX_NONE && Distance(G.Chunk) > kGrassRadius + 6.f)
        {
            GrassMeshes[P]->ClearInstances();
            LitterMeshes[P * 2]->ClearInstances();
            LitterMeshes[P * 2 + 1]->ClearInstances();
            G.Chunk = INDEX_NONE;
        }
        if (G.Chunk == INDEX_NONE) { Free = P; continue; }
        Covered.Add(G.Chunk);
        const float D = Distance(G.Chunk);
        const bool bStale = terra::TerrainSoilVersion(T, G.Chunk) != G.SoilVersion || G.bPressed || (!G.bLitter && D < kLitterRadius);
        if (bStale && Now >= G.NextBuild && D < Best) { Best = D; BestPatch = P; BestChunk = G.Chunk; }
    }
    if (Free != INDEX_NONE)
    {
        const int32 Cx = FMath::FloorToInt32((V.x - O.x) / Side), Cy = FMath::FloorToInt32((V.y - O.y) / Side), Reach = FMath::CeilToInt32(kGrassRadius / Side);
        for (int32 Y = FMath::Max(0, Cy - Reach); Y <= FMath::Min(ChunksY - 1, Cy + Reach); ++Y)
        {
            for (int32 X = FMath::Max(0, Cx - Reach); X <= FMath::Min(ChunksX - 1, Cx + Reach); ++X)
            {
                const int32 C = Y * ChunksX + X;
                const float D = Distance(C);
                if (D < Best && !Covered.Contains(C)) { Best = D; BestPatch = Free; BestChunk = C; }
            }
        }
    }
    if (BestPatch == INDEX_NONE) { return; }

    // At most one patch per frame: about 4000 tufts.
    ++Cost.GrassBuilds;
    FGrassPatch& G = Patches[BestPatch];
    G.Chunk = BestChunk;
    G.SoilVersion = terra::TerrainSoilVersion(T, BestChunk);
    G.NextBuild = Now + 0.25;
    G.bPressed = false;
    const int32 N = ChunkCells + 1, Px = BestChunk % ChunksX, Py = BestChunk / ChunksX;
    Cells.SetNumUninitialized(N * N);
    terra::ReadTerrainPatch(T, Px * ChunkCells, Py * ChunkCells, N, N, 1, Cells.GetData());
    TArray<FTransform> Tufts;
    TArray<float> Damp;
    Tufts.Reserve(kTuftsPerSide * kTuftsPerSide);
    Damp.Reserve(kTuftsPerSide * kTuftsPerSide);
    for (int32 Y = 0; Y < kTuftsPerSide; ++Y)
    {
        for (int32 X = 0; X < kTuftsPerSide; ++X)
        {
            const int32 Hx = Px * kTuftsPerSide + X, Hy = Py * kTuftsPerSide + Y;
            const float Fx01 = (X + GrassHash(Hx, Hy, 1)) / kTuftsPerSide * ChunkCells, Fy01 = (Y + GrassHash(Hx, Hy, 2)) / kTuftsPerSide * ChunkCells;
            const terra::TerrainVertex& Q = Cells[FMath::Min(int32(Fy01 + 0.5f), ChunkCells) * N + FMath::Min(int32(Fx01 + 0.5f), ChunkCells)];
            const float Cover = Q.grass / 255.f;
            // Reeds in clumps along the edge of standing water: mud or clay that is wet through, with open water close by.
            bool bReed = false;
            if ((Q.soil == uint8(terra::ESoil::Mud) || Q.soil == uint8(terra::ESoil::Clay)) && Q.water < 0.12f && Q.moisture > 170 && Q.compaction < 140 && GrassHash(Hx, Hy, 12) < 0.3f
                && FMath::PerlinNoise2D(FVector2D(Px * ChunkCells + Fx01, Py * ChunkCells + Fy01) * 0.11) > 0.08f)
            {
                const int32 Cx = int32(Fx01 + 0.5f), Cy = int32(Fy01 + 0.5f);
                for (const FIntPoint Step : {FIntPoint(4, 0), FIntPoint(-4, 0), FIntPoint(0, 4), FIntPoint(0, -4), FIntPoint(0, 0)})
                {
                    bReed |= Cells[FMath::Clamp(Cy + Step.Y, 0, ChunkCells) * N + FMath::Clamp(Cx + Step.X, 0, ChunkCells)].water > 0.02f;
                }
            }
            if (!bReed && (Cover < 0.12f + 0.45f * GrassHash(Hx, Hy, 3) || Q.water > 0.08f)) { continue; }
            const float Wx = O.x + (Px * ChunkCells + Fx01) * Cell, Wy = O.y + (Py * ChunkCells + Fy01) * Cell;
            // Meadows grow in patches a few metres wide: tall and thick here, short and thin there.
            const float Patch = 0.5f + 0.5f * FMath::PerlinNoise2D(FVector2D(Wx, Wy) * 0.22 + FVector2D(17.3, 5.1));
            if (!bReed && GrassHash(Hx, Hy, 6) > 0.7f + 0.6f * Patch) { continue; }
            const double Tall = bReed ? 1.3 + 0.9 * GrassHash(Hx, Hy, 4) : (0.6f + 0.7f * Patch) * (0.7f + 0.6f * GrassHash(Hx, Hy, 4)) * (0.5f + 0.5f * Cover)
                * FMath::Lerp(0.55f, 1.f, FMath::SmoothStep(0.08f, 0.24f, Q.moisture / 255.f)) * (1.f + 0.3f * FMath::SmoothStep(0.4f, 0.7f, Q.moisture / 255.f)); // stunted when parched
            const double Broad = bReed ? 0.55 : 0.8f + 0.4f * GrassHash(Hx, Hy, 7);
            FQuat Turn = FRotator(10.0 * GrassHash(Hx, Hy, 8) - 5.0, 360.0 * GrassHash(Hx, Hy, 5), 0.0).Quaternion();
            const int32 CellIndex = (Py * ChunkCells + FMath::Min(int32(Fy01 + 0.5f), ChunkCells - 1)) * ChunksX * ChunkCells + Px * ChunkCells + FMath::Min(int32(Fx01 + 0.5f), ChunkCells - 1);
            const uint8 Way = Pressed.IsValidIndex(CellIndex) ? Pressed[CellIndex] : 0;
            // Meadow soil starts at 0.45: denser means that something heavy passed, also after loading a save.
            const float Packed = FMath::SmoothStep(0.5f, 0.68f, Q.compaction / 255.f);
            const float Lie = Way ? 1.f : Packed;
            if (Lie > 0.05f)
            {
                // Lies along the wheel or track that ran over it.
                const double Yaw = (Way ? (Way - 0.5) / 255.0 - 0.5 : double(GrassHash(Hx, Hy, 9))) * 2.0 * UE_PI + 0.5 * (GrassHash(Hx, Hy, 10) - 0.5);
                const FVector Axis(-FMath::Sin(Yaw), FMath::Cos(Yaw), 0.0);
                Turn = FQuat(Axis, FMath::DegreesToRadians(Lie * (58.0 + 18.0 * GrassHash(Hx, Hy, 11)))) * Turn;
            }
            const double Narrow = Broad * (1.0 - 0.45 * Lie);
            Tufts.Emplace(Turn, TerraUnits::ToUE(terra::Vec3(Wx, Wy, T.HeightAt(Wx, Wy) - 0.01f)), FVector(Narrow, Narrow, Tall));
            Damp.Add(Q.moisture / 255.f);
        }
    }
    GrassMeshes[BestPatch]->ClearInstances();
    if (Tufts.Num() > 0)
    {
        GrassMeshes[BestPatch]->AddInstances(Tufts, false, true, false);
        GrassMeshes[BestPatch]->SetCustomData(0, Tufts.Num() - 1, TConstArrayView<float>(Damp), false);
    }
    G.bLitter = Best < kLitterRadius; // built once the camera comes near
    if (G.bLitter) { BuildLitter(BestPatch, BestChunk); }
    else { LitterMeshes[BestPatch * 2]->ClearInstances(); LitterMeshes[BestPatch * 2 + 1]->ClearInstances(); }
}
