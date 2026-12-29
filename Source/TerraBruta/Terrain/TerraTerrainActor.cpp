#include "Terrain/TerraTerrainActor.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Materials/Material.h"
#include "Misc/Crc.h"
#include "ProceduralMeshComponent.h"
#include "TerraWorldSubsystem.h"

namespace
{
constexpr double kChunkBudget = 0.0015;       // s of game thread per frame for soil and water meshes
constexpr float kLodDistance[3] = {38.f, 85.f, 180.f}; // m: strides 1, 2, 4, then 8
constexpr float kWetDepth = 0.003f;           // m, thinner films are only shown as wet soil

// Soil in water scatters the light: a little paler than the wet soil itself. Linear.
FVector SiltTint(uint8 Soil)
{
    switch (static_cast<terra::ESoil>(Soil))
    {
    case terra::ESoil::Sand: return FVector(0.130, 0.098, 0.064);
    case terra::ESoil::Clay: return FVector(0.092, 0.058, 0.038);
    case terra::ESoil::Gravel:
    case terra::ESoil::Rubble:
    case terra::ESoil::Bedrock: return FVector(0.115, 0.100, 0.080);
    case terra::ESoil::Mud: return FVector(0.052, 0.038, 0.026);
    case terra::ESoil::CoalOre: return FVector(0.05, 0.045, 0.042);
    case terra::ESoil::IronOre: return FVector(0.165, 0.066, 0.034);
    case terra::ESoil::CopperOre: return FVector(0.100, 0.135, 0.100);
    case terra::ESoil::GoldOre: return FVector(0.200, 0.155, 0.090);
    default: return FVector(0.064, 0.045, 0.030);
    }
}
}

void FTerraMeshData::SetNum(int32 N)
{
    Position.SetNumUninitialized(N);
    Normal.SetNumUninitialized(N);
    UV0.SetNumUninitialized(N);
    UV1.SetNumUninitialized(N);
    UV2.SetNumUninitialized(N);
    UV3.SetNumUninitialized(N);
    Color.SetNumUninitialized(N);
    Along.Reset();
}

void FTerraMeshData::Resize(int32 N)
{
    Position.SetNumUninitialized(N, EAllowShrinking::No);
    Normal.SetNumUninitialized(N, EAllowShrinking::No);
    UV0.SetNumUninitialized(N, EAllowShrinking::No);
    UV1.SetNumUninitialized(N, EAllowShrinking::No);
    UV2.SetNumUninitialized(N, EAllowShrinking::No);
    UV3.SetNumUninitialized(N, EAllowShrinking::No);
    Color.SetNumUninitialized(N, EAllowShrinking::No);
    Along.SetNumUninitialized(N, EAllowShrinking::No);
}

void FTerraMeshData::Upload(UProceduralMeshComponent* Mesh, int32 Section, const TArray<int32>& Triangles, bool bNewTriangles) const
{
    const FProcMeshSection* Old = Mesh->GetProcMeshSection(Section);
    TArray<FProcMeshTangent> Tangents; // empty: along +X
    if (Along.Num() == Position.Num())
    {
        Tangents.Reserve(Along.Num());
        for (const FVector& V : Along) { Tangents.Emplace(V, false); }
    }
    if (!bNewTriangles && Old && Old->ProcVertexBuffer.Num() == Position.Num() && Old->ProcIndexBuffer.Num() == Triangles.Num())
    {
        Mesh->UpdateMeshSection(Section, Position, Normal, UV0, UV1, UV2, UV3, Color, Tangents);
    }
    else
    {
        Mesh->CreateMeshSection(Section, Position, Triangles, Normal, UV0, UV1, UV2, UV3, Color, Tangents, false);
    }
}

ATerraTerrainActor::ATerraTerrainActor()
{
    PrimaryActorTick.bCanEverTick = false; // driven by the simulation tick
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void ATerraTerrainActor::BeginPlay()
{
    Super::BeginPlay();
    World = GetWorld()->GetSubsystem<UTerraWorldSubsystem>();
    if (!World) { return; }
    if (World->IsRunning()) { Setup(); }
    else { StartedHandle = World->OnStarted.AddUObject(this, &ATerraTerrainActor::Setup); }
}

void ATerraTerrainActor::EndPlay(const EEndPlayReason::Type Reason)
{
    if (World)
    {
        World->OnSimulated.Remove(SimulatedHandle);
        World->OnStarted.Remove(StartedHandle);
    }
    Super::EndPlay(Reason);
}

UMaterialInterface* ATerraTerrainActor::LoadMaterial(const TCHAR* Name) const
{
    const FString Path = FString::Printf(TEXT("/Game/Terra/Terrain/%s.%s"), Name, Name);
    if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) { return M; }
    UE_LOG(LogTerra, Warning, TEXT("Missing material %s: run Tools/Editor/build_terrain.py. Using the engine default."), *Path);
    return UMaterial::GetDefaultMaterial(MD_Surface);
}

UProceduralMeshComponent* ATerraTerrainActor::NewMesh(const FString& Name, UMaterialInterface* Material, bool bShadow)
{
    UProceduralMeshComponent* M = NewObject<UProceduralMeshComponent>(this, FName(*Name), RF_Transient);
    M->SetMobility(EComponentMobility::Movable);
    M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    M->SetCanEverAffectNavigation(false);
    M->SetGenerateOverlapEvents(false);
    M->SetCastShadow(bShadow);
    // Procedural meshes count as always deforming, which redrew every shadow on the map each frame (10-20 ms of GPU).
    // Rigid: only a mesh update (digging) refreshes them.
    M->ShadowCacheInvalidationBehavior = EShadowCacheInvalidationBehavior::Rigid;
    M->SetMaterial(0, Material);
    M->SetupAttachment(RootComponent);
    M->RegisterComponent();
    return M;
}

void ATerraTerrainActor::Setup()
{
    if (Chunks.Num() > 0) { return; }
    const terra::ITerrain& T = World->Terrain();
    ChunkCells = T.ChunkCells();
    Cell = T.CellSize();
    ChunksX = FMath::DivideAndRoundUp(T.CellsX() - 1, ChunkCells);
    ChunksY = FMath::DivideAndRoundUp(T.CellsY() - 1, ChunkCells);
    SoilMaterial = LoadMaterial(TEXT("M_Terrain"));
    ClodMaterial = LoadMaterial(TEXT("M_Clod"));
    WaterMaterial = LoadMaterial(TEXT("M_Water"));
    GrassMaterial = LoadMaterial(TEXT("M_Grass"));
    DustMaterial = LoadMaterial(TEXT("M_Dust"));
    PrintMaterial = LoadMaterial(TEXT("M_Print"));

    Chunks.SetNum(ChunksX * ChunksY);
    SoilMeshes.SetNum(Chunks.Num());
    WaterMeshes.SetNum(Chunks.Num());
    const terra::Vec3 O = T.Origin();
    for (int32 C = 0; C < Chunks.Num(); ++C)
    {
        SoilMeshes[C] = NewMesh(FString::Printf(TEXT("Soil%d"), C), SoilMaterial, true);
        SoilMeshes[C]->SetWorldLocation(TerraUnits::ToUE(terra::Vec3(O.x + float(C % ChunksX) * ChunkCells * Cell, O.y + float(C / ChunksX) * ChunkCells * Cell, 0.f)));
        BuildSoil(C, 8); // the first frames refine what is near
        BuildWater(C);
    }
    World->Terrain().ConsumeDirtyChunks(DirtyList);
    SetupDebris();
    SetupGrass();
    SetupFx();
    SimulatedHandle = World->OnSimulated.AddUObject(this, &ATerraTerrainActor::Refresh);
}

FVector ATerraTerrainActor::ViewPoint() const
{
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    return PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : FVector(0.0, 0.0, 5000.0);
}

void ATerraTerrainActor::Refresh(float Dt)
{
    const FVector View = ViewPoint();
    const double T0 = FPlatformTime::Seconds();
    UpdateChunks(View);
    const double T1 = FPlatformTime::Seconds();
    UpdateGrass(View);
    const double T2 = FPlatformTime::Seconds();
    UpdateDebris(Dt, View);
    const double T3 = FPlatformTime::Seconds();
    UpdateDust(Dt, View);
    UpdatePrints();
    Cost.Soil += T1 - T0;
    Cost.Grass += T2 - T1;
    Cost.Debris += T3 - T2;
    Cost.Fx += FPlatformTime::Seconds() - T3;
    Cost.WorstSoil = FMath::Max(Cost.WorstSoil, T1 - T0);
    Cost.WorstGrass = FMath::Max(Cost.WorstGrass, T2 - T1);
}

int32 ATerraTerrainActor::WantedStride(int32 C, const FVector& View) const
{
    const FVector Origin = SoilMeshes[C]->GetComponentLocation();
    const FBoxSphereBounds& Box = SoilMeshes[C]->Bounds;
    const double Side = ChunkCells * Cell * 100.0;
    const double Dx = FMath::Max3(Origin.X - View.X, View.X - Origin.X - Side, 0.0);
    const double Dy = FMath::Max3(Origin.Y - View.Y, View.Y - Origin.Y - Side, 0.0);
    // Height counts too: from the air the whole map may be coarse.
    const double Dz = FMath::Max(0.0, View.Z - Box.Origin.Z - Box.BoxExtent.Z);
    const float D = float(FMath::Sqrt(Dx * Dx + Dy * Dy + Dz * Dz) * 0.01);
    int32 Stride = 1;
    for (int32 L = 0; L < 3; ++L)
    {
        // 10% hysteresis so that a chunk on the limit does not flicker between levels.
        const float Limit = kLodDistance[L] * (Chunks[C].Stride > 0 && Chunks[C].Stride <= (1 << L) ? 1.1f : 1.f);
        if (D > Limit) { Stride = 2 << L; }
    }
    return Chunks[C].bWet ? FMath::Min(Stride, 4) : Stride; // keeps the stream continuous far away
}

void ATerraTerrainActor::UpdateChunks(const FVector& View)
{
    terra::ITerrain& T = World->Terrain();
    T.ConsumeDirtyChunks(DirtyList);
    for (int C : DirtyList) { Chunks[C].bWaterDirty = true; }

    // Nearest first; what does not fit in the budget waits for the next frame.
    const double Now = GetWorld()->GetTimeSeconds();
    const double Half = ChunkCells * Cell * 50.0;
    Work.Reset();
    for (int32 C = 0; C < Chunks.Num(); ++C)
    {
        const FChunk& K = Chunks[C];
        const bool bSoil = WantedStride(C, View) != K.Stride || (terra::TerrainSoilVersion(T, C) != K.SoilVersion && Now >= K.NextSoil);
        const bool bWater = K.bWaterDirty && Now >= K.NextWater;
        if (bSoil || bWater)
        {
            // Who waits moves up, or a flood nearby would keep the far half of a lake at its old level.
            const double Waited = 1.0 + 3.0 * FMath::Max(0.0, Now - FMath::Max(K.NextWater, K.NextSoil));
            Work.Emplace(float(FVector::DistSquared2D(SoilMeshes[C]->GetComponentLocation() + FVector(Half, Half, 0.0), View) / FMath::Square(Waited)), C);
        }
    }
    Work.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
    const double Start = FPlatformTime::Seconds();
    for (const TPair<float, int32>& W : Work)
    {
        const int32 C = W.Value;
        FChunk& K = Chunks[C];
        const int32 Stride = WantedStride(C, View);
        const bool bNewStride = Stride != K.Stride;
        if (bNewStride || (terra::TerrainSoilVersion(T, C) != K.SoilVersion && Now >= K.NextSoil))
        {
            BuildSoil(C, Stride);
            K.NextSoil = Now + (Stride == 1 ? 0.03 : 0.1 * Stride); // the simulation itself moves soil at 30 Hz
        }
        if (bNewStride || (K.bWaterDirty && Now >= K.NextWater))
        {
            BuildWater(C);
            K.NextWater = Now + 0.1 * Stride;
        }
        if (FPlatformTime::Seconds() - Start > kChunkBudget) { break; }
    }

    // Drying and wetting change the colour of the whole map all the time. Each new mesh also makes the renderer redraw
    // its shadows, so these updates trickle in: ten a second, nearest first.
    if (Now < NextLookUpdate) { return; }
    NextLookUpdate = Now + 0.1;
    int32 Best = INDEX_NONE;
    double BestDistance = TNumericLimits<double>::Max();
    for (int32 C = 0; C < Chunks.Num(); ++C)
    {
        if (Chunks[C].Stride == 0 || Now < Chunks[C].NextLook || terra::TerrainLookVersion(T, C) == Chunks[C].LookVersion) { continue; }
        const double D = FVector::DistSquared2D(SoilMeshes[C]->GetComponentLocation() + FVector(Half, Half, 0.0), View);
        if (D < BestDistance) { BestDistance = D; Best = C; }
    }
    if (Best != INDEX_NONE)
    {
        BuildSoil(Best, Chunks[Best].Stride);
        Chunks[Best].NextLook = Now + 6.0;
    }
}

const TArray<int32>& ATerraTerrainActor::GridTriangles(int32 Quads, bool bSkirt)
{
    TArray<int32>& T = TriangleCache.FindOrAdd(Quads * 2 + (bSkirt ? 1 : 0));
    if (T.Num() > 0) { return T; }
    const int32 N = Quads + 1;
    for (int32 Y = 0; Y < Quads; ++Y)
    {
        for (int32 X = 0; X < Quads; ++X)
        {
            const int32 A = Y * N + X, B = A + 1, C = A + N, D = C + 1;
            T.Append({A, C, B, B, C, D});
        }
    }
    if (bSkirt)
    {
        // Four strips: the N surface vertices of each border repeated, lowered, after the grid.
        for (int32 Side = 0; Side < 4; ++Side)
        {
            const auto Top = [&](int32 Q) { return Side == 0 ? Q : Side == 1 ? Quads * N + Q : Side == 2 ? Q * N : Q * N + Quads; };
            for (int32 K = 0; K < Quads; ++K)
            {
                const int32 A = Top(K), B = Top(K + 1), C = N * N + Side * N + K, D = C + 1;
                T.Append({A, B, C, B, D, C, A, C, B, B, C, D}); // both windings: seen from either side
            }
        }
    }
    return T;
}

// W: share of each soil at this vertex, already blended with its neighbours.
void ATerraTerrainActor::EncodeSoil(const terra::TerrainVertex& V, const float* W, int32 I)
{
    using terra::ESoil;
    const auto At = [W](ESoil E) { return double(W[int32(E)]); };
    Data.UV0[I] = FVector2D(At(ESoil::Sand), At(ESoil::Clay));
    Data.UV1[I] = FVector2D(At(ESoil::Gravel) + 0.55 * At(ESoil::Rubble), At(ESoil::Mud)) /* fragmented rock: stones among gravel */;
    Data.UV2[I] = FVector2D(At(ESoil::Bedrock) + 0.45 * At(ESoil::Rubble), V.wet / 255.0);
    // y / x tells the ore kind: 0 iron, 0.5 copper, 1 gold, 1.5 coal.
    Data.UV3[I] = FVector2D(At(ESoil::IronOre) + At(ESoil::CopperOre) + At(ESoil::GoldOre) + At(ESoil::CoalOre), 0.5 * At(ESoil::CopperOre) + At(ESoil::GoldOre) + 1.5 * At(ESoil::CoalOre));
    Data.Color[I].A = V.grass; // the rest is spread over the neighbours in BuildSoil
}

// One soil per cell would draw every border along the triangles, as teeth. Spread each cell over its neighbours
// (about 50 cm to each side near the camera) so that the material can break the border up by height and noise.
void ATerraTerrainActor::BlendSoils(int32 P, int32 Stride)
{
    constexpr int32 S = terra::kSoilCount;
    const float Near[3] = {0.32f, 0.24f, 0.10f}, Middle[3] = {0.52f, 0.22f, 0.02f}, Far[3] = {0.76f, 0.12f, 0.f};
    const float* K = Stride == 1 ? Near : Stride == 2 ? Middle : Far;
    SoilRows.Init(0.f, P * P * S);
    SoilShare.Init(0.f, P * P * S);
    for (int32 Y = 0; Y < P; ++Y)
    {
        for (int32 X = 2; X < P - 2; ++X)
        {
            float* Out = &SoilRows[(Y * P + X) * S];
            for (int32 D = -2; D <= 2; ++D) { Out[Cells[Y * P + X + D].soil] += K[FMath::Abs(D)]; }
        }
    }
    for (int32 Y = 2; Y < P - 2; ++Y)
    {
        for (int32 X = 2; X < P - 2; ++X)
        {
            float* Out = &SoilShare[(Y * P + X) * S];
            for (int32 D = -2; D <= 2; ++D)
            {
                const float* In = &SoilRows[((Y + D) * P + X) * S];
                for (int32 E = 0; E < S; ++E) { Out[E] += K[FMath::Abs(D)] * In[E]; }
            }
        }
    }
}

// Where a tool has cut a step, the edge is not a ruler line: bits have broken off. Only the drawn mesh is moved, by at
// most a few centimetres; the ground machines stand on stays as it is. Depends on the place alone, so that chunks meet.
FVector ATerraTerrainActor::BrokenRim(const terra::TerrainVertex* V, int32 P, int32 X, int32 Y) const
{
    // Bend of the ground, not its slope: a hillside has no edge.
    const float Bx = V[-1].height + V[1].height - 2.f * V->height, By = V[-P].height + V[P].height - 2.f * V->height;
    const float Bend = FMath::Abs(Bx) > FMath::Abs(By) ? Bx : By, Step = FMath::Abs(Bend);
    const terra::ESoil Soil = static_cast<terra::ESoil>(V->soil);
    if (Soil == terra::ESoil::Sand) { return FVector(0.0, 0.0, FMath::Clamp(15.f * (Bx + By), -5.f, 5.f)); } // sand rounds off
    if (Step < 0.12f || V->loose > 90) { return FVector::ZeroVector; } // loose soil has no edges
    uint32 H = uint32(X) * 0x85EBCA77u ^ uint32(Y) * 0xC2B2AE3Du;
    const auto Next = [&H]() { H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 13; H += 0x9E3779B9u; return float(H >> 8) / 16777216.f; };
    const float K = FMath::Clamp((Step - 0.12f) / 0.12f, 0.f, 1.f) * (Soil == terra::ESoil::Clay && V->moisture > 100 ? 0.5f : 1.f);
    const float A = Next(), B = Next(), Chip = Next();
    const float Side = 0.42f * Cell * 100.f;
    // Upper edge: chips of up to 7 cm. Foot: crumbs that have piled up.
    const float Z = Bend < 0.f ? -7.f * Chip * Chip : 4.f * Chip;
    return FVector((2.f * A - 1.f) * Side, (2.f * B - 1.f) * Side, Z) * K;
}

void ATerraTerrainActor::BuildSoil(int32 C, int32 Stride)
{
    ++Cost.SoilBuilds;
    const terra::ITerrain& T = World->Terrain();
    const int32 Quads = ChunkCells / Stride, N = Quads + 1, P = N + 4; // two more rings: normals and soil blending
    const int32 X0 = (C % ChunksX) * ChunkCells, Y0 = (C / ChunksX) * ChunkCells;
    Cells.SetNumUninitialized(P * P);
    terra::ReadTerrainPatch(T, X0 - 2 * Stride, Y0 - 2 * Stride, P, P, Stride, Cells.GetData());
    BlendSoils(P, Stride);

    Data.SetNum(N * N + 4 * N);
    Data.Along.SetNumUninitialized(N * N + 4 * N);
    const float Step = Stride * Cell * 100.f;
    bool bWet = false;
    for (int32 Y = 0; Y < N; ++Y)
    {
        for (int32 X = 0; X < N; ++X)
        {
            const int32 From = (Y + 2) * P + X + 2;
            const terra::TerrainVertex* V = &Cells[From];
            const int32 I = Y * N + X;
            Data.Position[I] = FVector(X * Step, Y * Step, V->height * 100.f);
            if (Stride == 1) { Data.Position[I] += BrokenRim(V, P, X0 + X, Y0 + Y); }
            Data.Normal[I] = FVector((V[-1].height - V[1].height) * 100.f, (V[-P].height - V[P].height) * 100.f, 2.f * Step).GetSafeNormal();
            EncodeSoil(*V, &SoilShare[From * terra::kSoilCount], I);
            // The edge of what was under water, of a track or of a damp patch is a line of cells: spread it, so that the material can fray it.
            const auto Spread = [V, P](uint8 terra::TerrainVertex::* M) { return 4 * V->*M + 2 * (V[-1].*M + V[1].*M + V[-P].*M + V[P].*M) + V[-P - 1].*M + V[-P + 1].*M + V[P - 1].*M + V[P + 1].*M; };
            Data.UV2[I].Y = Spread(&terra::TerrainVertex::wet) / (16.0 * 255.0);
            Data.Color[I].R = uint8((Spread(&terra::TerrainVertex::moisture) + 8) / 16);
            Data.Color[I].G = uint8((Spread(&terra::TerrainVertex::compaction) + 8) / 16);
            Data.Color[I].B = uint8((Spread(&terra::TerrainVertex::loose) + 8) / 16);
            if (V->dir == 0 && Data.UV3[I].Y == 0.0) { Data.UV3[I].Y = -0.01; } // no tool has passed: the material draws no marks
            const float Angle = V->dir > 0 ? (V->dir - 1) / 254.f * UE_PI : 0.f;
            Data.Along[I] = FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0);
            bWet |= V->water > kWetDepth;
        }
    }
    // Skirts hide the gap between neighbours of different detail.
    const float Drop = 30.f + 0.6f * Step;
    for (int32 Side = 0; Side < 4; ++Side)
    {
        for (int32 K = 0; K < N; ++K)
        {
            const int32 From = Side == 0 ? K : Side == 1 ? Quads * N + K : Side == 2 ? K * N : K * N + Quads;
            const int32 To = N * N + Side * N + K;
            Data.Position[To] = Data.Position[From] - FVector(0.0, 0.0, Drop);
            Data.Normal[To] = Data.Normal[From];
            Data.UV0[To] = Data.UV0[From];
            Data.UV1[To] = Data.UV1[From];
            Data.UV2[To] = Data.UV2[From];
            Data.UV3[To] = FVector2D(Data.UV3[From].X, -1.0); // tells the material that this is a skirt
            Data.Color[To] = Data.Color[From];
            Data.Along[To] = Data.Along[From];
        }
    }
    if (CarveRock(C, Stride, P))
    {
        const uint32 Topology = FCrc::MemCrc32(RockTriangles.GetData(), RockTriangles.Num() * sizeof(int32), 7u) | 1u;
        Data.Upload(SoilMeshes[C], 0, RockTriangles, Topology != Chunks[C].Topology);
        Chunks[C].Topology = Topology;
    }
    else
    {
        Data.Upload(SoilMeshes[C], 0, GridTriangles(Quads, true), Chunks[C].Topology != 0);
        Chunks[C].Topology = 0;
    }
    Chunks[C].Stride = Stride;
    Chunks[C].SoilVersion = terra::TerrainSoilVersion(T, C);
    Chunks[C].LookVersion = terra::TerrainLookVersion(T, C);
    // The shore line depends on the soil: keep the water in step.
    if (bWet || Chunks[C].bWet) { Chunks[C].bWaterDirty = true; }
}

void ATerraTerrainActor::BuildWater(int32 C)
{
    FChunk& K = Chunks[C];
    K.bWaterDirty = false;
    const int32 Stride = K.Stride, Quads = ChunkCells / Stride, N = Quads + 1, P = N + 2;
    const int32 X0 = (C % ChunksX) * ChunkCells, Y0 = (C / ChunksX) * ChunkCells;
    Cells.SetNumUninitialized(P * P);
    terra::ReadTerrainPatch(World->Terrain(), X0 - Stride, Y0 - Stride, P, P, Stride, Cells.GetData());
    K.bWet = false;
    for (const terra::TerrainVertex& V : Cells) { if (V.water > kWetDepth) { K.bWet = true; break; } }
    if (!K.bWet)
    {
        K.Spray.Reset();
        if (WaterMeshes[C]) { WaterMeshes[C]->SetVisibility(false); }
        return;
    }
    if (!WaterMeshes[C])
    {
        WaterMeshes[C] = NewMesh(FString::Printf(TEXT("Water%d"), C), WaterMaterial, false);
        WaterMeshes[C]->SetWorldLocation(SoilMeshes[C]->GetComponentLocation());
    }
    Data.SetNum(N * N);
    K.Spray.Reset();
    int32 Falling = 0;
    const float Step = Stride * Cell * 100.f;
    const auto Level = [](const terra::TerrainVertex& V) { return V.height + V.water; };
    for (int32 Y = 0; Y < N; ++Y)
    {
        for (int32 X = 0; X < N; ++X)
        {
            const terra::TerrainVertex* V = &Cells[(Y + 1) * P + X + 1];
            const int32 I = Y * N + X;
            float Z = Level(*V);
            FVector Normal(0.0, 0.0, 1.0);
            if (V->water > kWetDepth)
            {
                const auto Around = [&](int32 Off) { return V[Off].water > kWetDepth ? Level(V[Off]) : Z; };
                Normal = FVector((Around(-1) - Around(1)) * 100.f, (Around(-P) - Around(P)) * 100.f, 2.f * Step).GetSafeNormal();
            }
            else
            {
                // Continue the neighbouring water level into the bank: a clean, straight shore line.
                float Best = -1e9f;
                for (int32 Dy = -1; Dy <= 1; ++Dy)
                {
                    for (int32 Dx = -1; Dx <= 1; ++Dx)
                    {
                        const terra::TerrainVertex& Q = V[Dy * P + Dx];
                        if (Q.water > kWetDepth) { Best = FMath::Max(Best, Level(Q)); }
                    }
                }
                Z = Best > -1e8f ? FMath::Min(Best, V->height - 0.01f) : V->height - 0.05f;
            }
            Data.Position[I] = FVector(X * Step, Y * Step, Z * 100.f);
            Data.Normal[I] = Normal;
            // Values of the wet cells around, or neighbouring cells would tear the pattern of the material apart.
            double AlongX = 0.0, AlongY = 0.0, Foam = 0.0, Silt = 0.0, Depth = 0.0, All = 0.0, Tinted = 0.0;
            FVector Tint = FVector::ZeroVector;
            for (int32 Dy = -1; Dy <= 1; ++Dy)
            {
                for (int32 Dx = -1; Dx <= 1; ++Dx)
                {
                    const terra::TerrainVertex& Q = V[Dy * P + Dx];
                    if (Q.water <= kWetDepth) { continue; }
                    const double W = (2 - FMath::Abs(Dx)) * (2 - FMath::Abs(Dy)), S = W * (Q.silt + 0.01);
                    All += W; AlongX += W * Q.flowX; AlongY += W * Q.flowY; Foam += W * Q.foam; Silt += W * Q.silt; Depth += W * Q.water;
                    Tinted += S; Tint += S * SiltTint(Q.silt > 0 ? Q.siltSoil : Q.soil);
                }
            }
            if (All > 0.0) { AlongX /= All; AlongY /= All; Foam /= All; Silt /= All; Depth /= All; Tint /= Tinted; }
            const double Speed = FMath::Sqrt(AlongX * AlongX + AlongY * AlongY);
            if (Speed > 0.25 && Foam < 120.0 && Stride <= 2)
            {
                // Foam drifts on below the fast water that made it.
                for (const float Away : {1.f, 2.2f, 3.6f, 5.2f})
                {
                    terra::TerrainVertex Q;
                    const double Cells_ = Away / (Cell * Speed);
                    terra::ReadTerrainPatch(World->Terrain(), X0 + X * Stride - FMath::RoundToInt32(AlongX * Cells_), Y0 + Y * Stride - FMath::RoundToInt32(AlongY * Cells_), 1, 1, 1, &Q);
                    if (Q.water > kWetDepth) { Foam = FMath::Max(Foam, 0.75 * Q.foam * (1.0 - Away / 7.0)); }
                }
            }
            if (Speed > 0.06 && Silt < 90.0 && Stride <= 4)
            {
                // Eddies carry soil back into the clear water that runs towards a breach.
                for (const float Away : {1.2f, 2.6f, 4.2f, 6.f})
                {
                    terra::TerrainVertex Q;
                    const double Cells_ = Away / (Cell * FMath::Max(Speed, 0.01));
                    terra::ReadTerrainPatch(World->Terrain(), X0 + X * Stride + FMath::RoundToInt32(AlongX * Cells_), Y0 + Y * Stride + FMath::RoundToInt32(AlongY * Cells_), 1, 1, 1, &Q);
                    if (Q.water <= kWetDepth || Q.silt < 20) { continue; }
                    const double Back = 0.85 * Q.silt * (1.0 - Away / 7.5);
                    if (Back > Silt) { Tint = FMath::Lerp(Tint, SiltTint(Q.siltSoil), 0.7); Silt = Back; }
                }
            }
            if (Speed > 0.4)
            {
                // Water that drops to the next cell breaks up.
                const int32 Ahead = FMath::Abs(AlongX) > FMath::Abs(AlongY) ? (AlongX > 0.0 ? 1 : -1) : (AlongY > 0.0 ? P : -P);
                const double Fall = V->water > kWetDepth && V[Ahead].water > kWetDepth ? (Level(*V) - Level(V[Ahead])) / (Stride * Cell) : 0.0;
                Foam = FMath::Max(Foam, 255.0 * FMath::SmoothStep(0.12, 0.6, Fall) * FMath::Min(Speed / 1.5, 1.0));
                // It is thrown up where it falls, and where fast water runs into slower water.
                const double Hit = V[Ahead].water > kWetDepth ? Speed - FMath::Sqrt(double(FMath::Square(V[Ahead].flowX) + FMath::Square(V[Ahead].flowY))) : 0.0;
                if (Stride <= 2 && Speed > 1.0 && ((Fall > 0.10 && Foam > 70.0) || (Foam > 40.0 && Hit > 0.45)))
                {
                    const FSpray Spray{WaterMeshes[C]->GetComponentLocation() + FVector(X * Step, Y * Step, Z * 100.f), FVector(AlongX, AlongY, 0.0) * 100.0, FLinearColor(float(Tint.X), float(Tint.Y), float(Tint.Z)), float(FMath::Clamp(FMath::Max(2.0 * Fall, 1.2 * Hit) * Speed / 3.0, 0.15, 1.0))};
                    ++Falling;
                    if (K.Spray.Num() < 32) { K.Spray.Add(Spray); } else if (const int32 At = Fx.RandHelper(Falling); At < 32) { K.Spray[At] = Spray; }
                }
            }
            Data.UV0[I] = FVector2D(AlongX, AlongY);
            Data.UV1[I] = FVector2D(Depth, Speed);
            Data.UV2[I] = FVector2D(Tint.X, Tint.Y);
            Data.UV3[I] = FVector2D(Tint.Z, 0.0);
            // Still water over fresh loose soil or mud is a bog.
            const bool bMud = V->soil == static_cast<uint8>(terra::ESoil::Mud);
            Data.Color[I] = FColor(uint8(Silt), uint8(Foam), bMud ? 255 : V->loose, V->water > kWetDepth ? 255 : 0);
        }
    }
    Data.Upload(WaterMeshes[C], 0, GridTriangles(Quads, false));
    WaterMeshes[C]->SetVisibility(true);
}
