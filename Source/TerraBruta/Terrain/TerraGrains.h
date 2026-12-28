// Loosened soil as real colliding grains on screen (off with terra.Grains 0 or -TerraNoGrains). The core moves them
// and exchanges them with the terrain; this class feeds it the tools and draws the result.
#pragma once

#include "CoreMinimal.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "Terrain/TerrainGrains.h"
#include "TerraGrains.generated.h"

class UStaticMesh;
class UTerraWorldSubsystem;

// Instances of one grain shape. The engine walks all instances for their bounds after every change, and spare ones
// lie at the origin; here the bounds are given.
UCLASS()
class UTerraGrainMesh : public UInstancedStaticMeshComponent
{
    GENERATED_BODY()
public:
    FBox Around = FBox(FVector(-100.0), FVector(100.0)); // world, the component stands at the origin
    virtual FBoxSphereBounds CalcBounds(const FTransform&) const override { return FBoxSphereBounds(Around); }
    virtual void UpdateBounds() override { Bounds = FBoxSphereBounds(Around); }
};

UCLASS()
class TERRABRUTA_API UTerraGrains : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;

    bool IsActive() const { return Field != nullptr; }
    // The solid parts of all tools during the coming simulation step, in core coordinates.
    void SetTools(const std::vector<terra::GrainTool>& InTools) { Tools = InTools; }
    const terra::GrainField* Core() const { return Field.get(); }
    // Where falling grains struck something in the last frame: ground, heap or the bed of a truck. For dust.
    struct FLanding { FVector3f Pos; float Fall, Volume, Moisture; uint8 Soil; }; // cm, m/s, m3
    const TArray<FLanding>& Landings() const { return Landed; }
    int32 Drawn() const { return NumDrawn; }
    float DrawMs() const { return ApplyTime; }     // game thread: handing the instances over
    float PrepareMs() const { return PrepareTime; } // background, after the solve

private:
    // Lying patches of fine earth x2 and of sand; rolling crumbs, lump, stone, small stones; far: patch, soft, stone; shadow only.
    enum : int32 { Earth, Earth2, Sand, Crumbs, Lump, Stone, Stones, FarEarth, FarSoft, FarStone, Shade, kKinds };
    static constexpr uint32 kSlots = 1u << 18;   // by grain id
    // A grain keeps its instance for life, so that only what moves is written. Slots are 1-based, 0 = none.
    struct FPlace { int32 Slot = 0, Shade = 0, Kind = 0; };
    struct FLook { FVector3f Pos; FQuat4f Rot; uint32 Id, Frame; float Size, Fall, Volume, Moisture; FPlace Place; uint8 Near, bMoved, bLies, Soil; };
    struct FGhost { FVector3f Pos; FQuat4f Rot; float Size, Age, Rest; FPlace Place; float Drawn = 0.f; bool bStepped = false; float Haste = 1.f; }; // Rest: height it settles to, cm
    struct FFresh { int32 Kind, Slot; float Values[4]; };
    struct FView { FVector3f Eye; float Near, Ahead, Dt; bool bShade; };

    void Start();
    void Stop();
    void Update(float Dt);
    void Prepare();                              // background
    void Settle();                               // reads the ground below grains that became terrain
    void Sink();                                 // moves them into it, background
    static uint32 Pace(float Age);               // they are looked at every so many frames, less 1
    void Apply();
    int32 Take(int32 Kind) { return Spare[Kind].Num() ? Spare[Kind].Pop(EAllowShrinking::No) : 0; }
    void Free(FPlace& P);
    void Write(int32 Kind, int32 Slot, const FVector3f& Pos, const FQuat4f& Rot, const FVector3f& From, const FQuat4f& Was, float Size, float WasSize = -1.f);
    void Move(const FPlace& P, const FVector3f& Pos, const FQuat4f& Rot, const FVector3f& From, const FQuat4f& Was, float Size, float WasSize = -1.f);

    UPROPERTY() TObjectPtr<UTerraWorldSubsystem> World;
    UPROPERTY() TObjectPtr<AActor> Holder;
    UPROPERTY() TArray<TObjectPtr<UStaticMesh>> Shapes;
    UPROPERTY() TArray<TObjectPtr<UTerraGrainMesh>> Meshes;
    std::vector<terra::GrainTool> Tools;
    // From Begin to Finish these belong to Prepare, otherwise to the game thread.
    FView View;
    TArray<FLook> Looks;
    TArray<uint32> Live, Before;                 // ids drawn now and in the last frame
    TArray<FGhost> Ghosts;
    FBox3f Extent = FBox3f(ForceInit);           // of all drawn grains
    TArray<FFresh> Fresh;                        // instances with a new owner
    TArray<FLanding> Landing;
    TArray<float> Tops;
    std::vector<terra::GrainTool> Around;        // the tools of the running solve
    TArray<int32> Spare[kKinds];
    TArray<FInstancedStaticMeshInstanceData> Mirror[kKinds];
    TArray<FMatrix> MirrorPrev[kKinds];
    TArray<uint8> Dirty[kKinds];
    TArray<FLanding> Landed;                     // the finished ones, game thread only
    uint32 Frame = 0;
    int32 NumDrawn = 0;
    float ApplyTime = 0.f, PrepareTime = 0.f, Debt = 0.f;
    FDelegateHandle Handle;
    std::unique_ptr<terra::GrainField> Field;    // last: its threads use all of the above
};