// Draws the simulated terrain: soil chunks with LOD, water, grass, clods, dust and tread prints.
// It only reads the simulation (TerraCore); all motion of soil and water happens there.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerraTypes.h"
#include "Terrain/TerrainView.h"
#include "TerraTerrainActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UProceduralMeshComponent;
class UStaticMesh;
class UTerraWorldSubsystem;

// Vertex streams in the layout of UProceduralMeshComponent. Channel meaning: MATERIALS.md.
struct FTerraMeshData
{
    TArray<FVector> Position, Normal;
    TArray<FVector2D> UV0, UV1, UV2, UV3;
    TArray<FColor> Color;
    TArray<FVector> Along;           // optional: tangent, the direction of tool and tyre marks
    void SetNum(int32 N);
    void Resize(int32 N);            // keeps what is there
    // Creates the section when needed, otherwise only updates its vertices.
    void Upload(UProceduralMeshComponent* Mesh, int32 Section, const TArray<int32>& Triangles, bool bNewTriangles = false) const;
};

UCLASS()
class TERRABRUTA_API ATerraTerrainActor : public AActor
{
    GENERATED_BODY()
public:
    ATerraTerrainActor();
    // Game thread time since the reader last cleared it, for the measuring scenes.
    struct FCost { double Soil = 0.0, Grass = 0.0, Debris = 0.0, Fx = 0.0, WorstSoil = 0.0, WorstGrass = 0.0; int32 SoilBuilds = 0, GrassBuilds = 0, Drops = 0; };
    FCost Cost;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    struct FSpray { FVector Pos, Flow; FLinearColor Tint; float Power; }; // where water falls and breaks up
    struct FChunk
    {
        TArray<FSpray> Spray;
        int32 Stride = 0;            // cells per quad now on screen, 0 = not built yet
        uint32 SoilVersion = 0;      // version now on screen
        uint32 LookVersion = 0;
        double NextSoil = 0.0, NextWater = 0.0, NextLook = 0.0;
        bool bWaterDirty = false, bWet = false;
        uint32 Topology = 0;         // of its rock faces, 0 = the plain grid
    };
    struct FGrassPatch { int32 Chunk = INDEX_NONE; uint32 SoilVersion = 0; double NextBuild = 0.0; bool bLitter = false, bPressed = false; };
    struct FDustPuff { FVector Pos, Vel; FLinearColor Tint; float Age, Life, Size, Alpha, Stretch, Lean; bool bWater = false; };
    struct FCrumb { FVector Pos, Vel; float Radius, Rest, Moisture; uint32 Id; uint8 Soil; };
    static constexpr int32 kPieceShapes = 8;
    static constexpr int32 kPieceFloats = 4;
    struct FPrintTrail { FVector Left, Right, Centre; float Along = 0.f; bool bValid = false; };
    struct FPrintQuad { float CoreX = 0.f, CoreY = 0.f, Height = 0.f; bool bLive = false; };

    void Setup();
    void Refresh(float Dt);          // after every simulation tick
    FVector ViewPoint() const;
    UProceduralMeshComponent* NewMesh(const FString& Name, UMaterialInterface* Material, bool bShadow);
    UMaterialInterface* LoadMaterial(const TCHAR* Name) const;

    // TerraTerrainActor.cpp
    int32 WantedStride(int32 Chunk, const FVector& View) const;
    void UpdateChunks(const FVector& View);
    FVector BrokenRim(const terra::TerrainVertex* V, int32 P, int32 X, int32 Y) const;
    void BuildSoil(int32 Chunk, int32 Stride);
    void BuildWater(int32 Chunk);
    const TArray<int32>& GridTriangles(int32 Quads, bool bSkirt);
    void EncodeSoil(const terra::TerrainVertex& V, const float* W, int32 I);
    void BlendSoils(int32 P, int32 Stride);
    double NextLookUpdate = 0.0;
    bool CarveRock(int32 Chunk, int32 Stride, int32 P); // TerraRockFace.cpp
    TArray<int32> RockTriangles;
    TArray<float> SoilRows, SoilShare; // scratch: P * P * kSoilCount

    // TerraGrass.cpp
    void SetupGrass();
    void UpdateGrass(const FVector& View);
    void FlattenGrass(const FVector& Centre, const FVector& Dir, float Width); // core metres
    TArray<uint8> Pressed;               // per terrain cell: 0 = standing, else the direction it was run over

    // TerraDebris.cpp
    UInstancedStaticMeshComponent* NewInstances(const FString& Name, UStaticMesh* Mesh, bool bShadow, float CullMetres);
    void SetupDebris();
    void UpdateDebris(float Dt, const FVector& View);
    void EmitGrains(const terra::SoilEvent& Event, const FVector& View);
    void LandingDust(const FVector& View);
    void AddPiece(uint32 Id, const FVector& Pos, const FQuat& Rot, float Radius, float Shrink, uint8 Soil, float Moisture);
    void BuildLitter(int32 PatchIndex, int32 Chunk); // reads Cells, filled by UpdateGrass

    // TerraTerrainFx.cpp
    void SetupFx();
    void UpdateDust(float Dt, const FVector& View);
    void EmitSpray(float Dt, const FVector& View);
    float SprayCarry = 0.f;
    void UpdatePrints();
    void AddPuff(const FVector& Pos, const FVector& Vel, float Size, float Alpha, uint8 Soil, bool bWisp = false);
    void LayPrint(uint64 Key, const FVector& Centre, float Width, float Kind);

    UPROPERTY() TObjectPtr<UTerraWorldSubsystem> World;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> SoilMeshes;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> WaterMeshes;  // null until a chunk gets wet
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> GrassMeshes;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> LitterMeshes; // two per patch: clods, stones
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> PieceMeshes;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> PieceShapes;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> DustMesh;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> PrintMesh;
    UPROPERTY() TObjectPtr<UStaticMesh> Tuft;
    UPROPERTY() TObjectPtr<UMaterialInterface> SoilMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> ClodMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> WaterMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> GrassMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> DustMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> PrintMaterial;

    int32 ChunksX = 0, ChunksY = 0, ChunkCells = 64;
    float Cell = 0.25f;                 // m
    TArray<FChunk> Chunks;
    TArray<FGrassPatch> Patches;
    TArray<FDustPuff> Puffs;
    float LandingCarry = 0.f, BakedCarry = 0.f;
    TMap<uint64, FPrintTrail> Trails;
    TArray<FPrintQuad> PrintQuads;
    TArray<FTerraMeshData> PrintData;   // one per section
    TArray<bool> PrintDirty;
    int32 PrintHead = 0, PrintCheck = 0;
    float ClodAge = 0.f;                // s since the clods last moved
    float LastClodAge = -1.f;
    uint32 LastClodId = 0, CrumbId = 0;
    // Measured volume not yet shown, per soil: emission is exact over time, not random.
    float CrumbCarry[terra::kSoilCount] = {}, DustCarry[terra::kSoilCount] = {}, SplashCarry = 0.f;
    TMap<uint32, float> RoadDust;       // m travelled on dusty ground since the last puff, per vehicle
    TArray<FCrumb> Crumbs;
    std::vector<terra::SoilEvent> SoilEvents;
    TArray<TArray<FTransform>> PieceTransforms;
    TArray<TArray<float>> PieceData;
    FRandomStream Fx;

    // Scratch, kept to avoid allocations.
    FTerraMeshData Data;
    TArray<terra::TerrainVertex> Cells;
    TArray<TPair<float, int32>> Work;
    std::vector<int> DirtyList;
    TMap<int32, TArray<int32>> TriangleCache;
    TArray<int32> QuadTriangles;
    FDelegateHandle SimulatedHandle, StartedHandle;
};
