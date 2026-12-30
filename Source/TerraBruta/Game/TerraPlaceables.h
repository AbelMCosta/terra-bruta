// Conveyor belt, crusher, drain pump and concrete pipes that lead water under a fill. The crusher has a model of its own (TerraPlaceableParts.h) and a solid body.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Game/TerraPlaceableParts.h"
#include "IPhysics.h"
#include "ITerrain.h"
#include "Terrain/ToolSurfaces.h"
#include "TerraPlaceables.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;
class UMaterialInterface;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

// Saved to disk: append only.
enum class ETerraPlaceable : uint8 { Conveyor, Crusher, Pump, Stake, Culvert, Washer, Count };

struct FTerraParcel { terra::SoilLoad Load; float Dist = 0.f; };

// Only for the eye: a stone or clod on the apron or the belt, or falling from it. Metres, in the space of the machine.
struct FTerraLoose
{
    FVector3f At, Vel, Size;
    FQuat4f Turn;
    float Way = 0.f, Stop = 0.f, Moisture = 0.f, Random = 0.f;
    uint8 Soil = 0, Mesh = 0, Place = 0; // Place: 0 apron, 1 belt, 2 falling
};
struct FTerraYardPuff { FVector Pos, Vel; float Age = 0.f, Life = 1.f, Size = 0.f, Alpha = 0.f; };

// Plates that carry or hold back loose grains.
struct FTerraYardPlates : public terra::ISubstepListener
{
    terra::ITerrain* Terrain = nullptr;
    std::vector<terra::ToolPart> Parts;
    bool bActive = false; // only while a machine is near
    virtual void PreSubstep(float) override { if (bActive && Terrain) { terra::MoveTool(*Terrain, this, Parts.data(), int(Parts.size())); } }
};

UCLASS()
class TERRABRUTA_API ATerraPlaceable : public AActor
{
    GENERATED_BODY()
public:
    ATerraPlaceable();

    static constexpr float BeltLength = 8.f;   // m, horizontal
    static constexpr float BeltRise = 2.2f;    // m

    void Build(ETerraPlaceable InType, bool bAsGhost);
    void SetGhostValid(bool bValid);
    void SetPipe(int32 InSections);            // culvert only: how many sections it is long
    int32 PipeSections() const { return Sections; }
    void Operate(float Dt);                    // real work, called by the game subsystem
    FVector IntakePoint() const;               // world cm, at ground level
    FVector OutputPoint() const;               // world cm
    float FootprintRadius() const;             // m
    bool Accept(const terra::SoilLoad& Load);  // material arriving at the intake
    bool IsWashing() const { return Type == ETerraPlaceable::Washer && Run > 0.f; }
    void LayHose();                            // pump: again, after it was moved
    void Turn(float Degrees);
    void Flush();                              // drops everything held onto the ground (before removal)
    void SerializeContents(FArchive& Ar);
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

    ETerraPlaceable Type = ETerraPlaceable::Conveyor;
    bool bFixed = false;                       // map installation: not removable

private:
    UStaticMeshComponent* AddBox(const FVector& Centre, const FVector& SizeCm, const FRotator& Rot,
                                 const FLinearColor& Color, UStaticMesh* Mesh = nullptr);
    void Scoop(float Dt);
    void Animate(float Dt);

    // TerraPlaceableModel.cpp
    UStaticMeshComponent* AddPiece(TerraYard::EPiece Id, const FVector3f& At);
    UInstancedStaticMeshComponent* AddMany(TerraYard::EPiece Id, int32 Num, bool bGrains);
    void BuildCrusher();
    void BuildWasher();
    void BuildPump();
    void MovePump(float Dt);
    void AddDust();
    void Wash(float Dt);
    void SolidPipe();
    void MakeSolid();
    void DropSolid();
    void MoveCrusher(float Dt);
    void MoveLoose(float Dt);
    void MoveDust(float Dt, const FVector& Eye);

    UPROPERTY() TObjectPtr<USceneComponent> Root;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Cylinder;
    UPROPERTY() TObjectPtr<UMaterialInterface> BaseMaterial;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Meshes;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Cleats;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Lumps;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;

    TArray<FTerraParcel> Parcels;   // conveyor
    terra::SoilLoad Hopper;         // crusher input
    terra::SoilLoad Pending;        // output waiting to be released
    // Crusher, for the eye only: not saved.
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Many;   // pans, cleats, then five kinds of loose pieces
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> DustMesh;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> GhostMaterial;
    // Pump
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> HoseMesh;
    TArray<float> HoseAt;           // m, heights it was last drawn with
    FVector HoseEnd = FVector::ZeroVector;
    float Afloat = -1.f, FloatUp = 0.f, HoseWait = 0.f; // m: how high the water carries it, and where it is now
    TArray<FTerraLoose> Loose;
    TArray<FTerraYardPuff> Puffs;
    TArray<int32> Drawn;            // pieces of each kind in the last frame
    terra::SoilLoad FeedMix, OutMix;
    FTerraYardPlates Plates;
    terra::BodyId Body = 0;
    float Run = 0.f, Speed = 0.f;   // s the machine still works; 0..1 of its speed
    float Turned = 0.f, ApronWay = 0.f, OutletWay = 0.f, ApronOwed = 0.f, OutletOwed = 0.f, DustOwed = 0.f;
    uint32 Seed = 1;
    float BeltPhase = 0.f;
    float WorkTimer = 0.f;
    int32 Sections = 0;             // culvert
    TWeakObjectPtr<class ATerraVehicleActor> Washed; // washer: the machine that is being cleaned
    bool bToldWasher = false;
    bool bChoked = false;           // culvert: a mouth is under earth
    bool bGhost = false;
};
