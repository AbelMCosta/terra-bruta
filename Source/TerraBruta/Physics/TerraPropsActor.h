// Trees, bushes, rocks, logs and tow chains. Spawned once by the game mode after StartSimulation.
//
// Everything stands as cheap hierarchical instances. Near machines, people and rolling things a tree
// gets a solid trunk and a rock becomes a rigid body; they return to instances when left alone.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerraPropMeshes.h"
#include "TerraTypes.h"
#include "TerraPropsActor.generated.h"

class UHierarchicalInstancedStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTerraWorldSubsystem;

UCLASS()
class TERRABRUTA_API ATerraPropsActor : public AActor
{
    GENERATED_BODY()
public:
    ATerraPropsActor();

    // ---- Tools (all positions in Unreal world units, cm) ----

    // Drill or hydraulic hammer working at Point for one frame. EnergyJ = power * time (a 20 kW
    // hammer gives 330 J per 60 Hz frame). Rocks in range take it first, otherwise the ground does.
    // Rocks split into smaller ones and finally into gravel. Returns the solid m3 broken.
    float DrillAt(const FVector& Point, float RadiusCm, float EnergyJ);

    // Saws the nearest standing tree within RadiusCm of its foot; it falls towards FallDirection.
    bool CutTree(const FVector& Point, float RadiusCm, const FVector& FallDirection);

    // Removes loose rocks near Center (crusher, sale). Returns their mass in kg.
    float ConsumeRocks(const FVector& Center, float RadiusCm, float MaxSizeCm = 200.f);

    // Standing trees within RadiusCm (horizontal), instanced or not.
    int32 StandingTrees(const FVector& Center, float RadiusCm) const;
    // Loose rocks reaching into RadiusCm (horizontal). A machine placed on one hangs on it with its wheels unloaded.
    int32 LooseRocks(const FVector& Center, float RadiusCm) const;

    // ---- Tow chains ----

    // Finds a body (vehicle, tree, log, rock) around Point; OutPoint is on its surface. 0 = none.
    terra::BodyId BodyNear(const FVector& Point, float RadiusCm, FVector& OutPoint);

    // Links two bodies at world points. LengthCm <= 0 uses the present distance. Returns a rope id, 0 = failed.
    int32 AttachRope(terra::BodyId A, const FVector& PointA, terra::BodyId B, const FVector& PointB,
        float LengthCm = 0.f, float BreakForceN = 250000.f);
    void DetachRope(int32 RopeId);                 // safe for broken or unknown ids
    bool IsRopeAttached(int32 RopeId) const;       // false once it broke
    // The chain in use and its two bodies, also after loading a save. 0 = none.
    int32 CurrentRope(terra::BodyId& OutA, terra::BodyId& OutB) const;
    void SetRopeLength(int32 RopeId, float LengthCm); // winch
    float RopeTension(int32 RopeId) const;         // N

    // ---- State ----

    void ResetProps();                             // everything back to the generated map
    // Felled trees, logs, crushed bushes, rocks and chains. Chains re-attach shortly after loading,
    // once the vehicles are back in place. LoadState: false = bad data, nothing changed.
    void SaveState(TArray<uint8>& Out) const;
    bool LoadState(const TArray<uint8>& In);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    struct FTree
    {
        FVector3f Base;                 // m, foot at the original ground level
        float Yaw = 0.f, Scale = 1.f;
        uint8 Variant = 0;
        bool bStanding = true, bCut = false;
        int32 Instance = INDEX_NONE;
        terra::BodyId Body = 0;         // solid trunk while standing, log afterwards
        FVector2f Lean = FVector2f::ZeroVector, LeanVel = FVector2f::ZeroVector; // rad, towards +X/+Y
        float LastImpulse = 0.f;
        float Roots = 1.f;              // root hold left after digging around the tree
        UStaticMeshComponent* Mesh = nullptr; // when it no longer matches its instance
    };
    struct FBush
    {
        FVector3f Base;
        float Yaw = 0.f, Scale = 1.f;
        uint8 Variant = 0, State = 0;   // 0 standing, 1 crushed, 2 gone
        int32 Instance = INDEX_NONE;
    };
    struct FRock
    {
        FVector3f Size = FVector3f(0.5f); // m, half axes
        terra::Transform Pose;
        uint8 Variant = 0;
        bool bAlive = true;
        float Damage = 0.f;             // J received
        float Ground = 0.f;             // m, ground level when it came to rest
        int32 Instance = INDEX_NONE;
        terra::BodyId Body = 0;
        UStaticMeshComponent* Mesh = nullptr;
    };
    struct FRopeEnd { terra::BodyId Body = 0; terra::Vec3 Local; int32 Tree = INDEX_NONE; };
    struct FRope
    {
        int32 Id = 0;
        FRopeEnd Ends[2];
        float Length = 5.f, BreakForce = 0.f; // m, N
        terra::JointId Joint = 0;
        UInstancedStaticMeshComponent* Links = nullptr;
    };
    struct FAgent { FVector3f Pos; float Reach; bool bHeavy; };
    struct FRopeSave { FVector A, B; float Length = 0.f, BreakForce = 0.f; };

    void Setup();
    void OnSimulated(float Dt);
    void Populate();
    void ClearAll();

    // Trees
    FTransform TreeTransform(const FTree& T) const;
    float TreeMass(const FTree& T) const;
    float TreeStrength(const FTree& T, bool& bBreaks) const; // Nm at the foot
    void SolidTree(int32 Index);
    void RestTree(FTree& T);
    void UpdateTrees(float Dt);
    void Fell(int32 Index, FVector2f Direction, float AngularSpeed, bool bCut);
    void MakeLog(int32 Index, const terra::Transform& Foot);
    void AddStump(const FTree& T);
    // Rocks and bushes
    float RockMass(const FRock& R) const;
    void WakeRock(FRock& R);
    void RestRock(FRock& R);
    void RemoveRock(FRock& R);
    void BreakRock(int32 Index);
    void CrushBushes();
    // Shared
    void GatherAgents();
    void UpdateActivation();
    void CheckGround();
    void UpdateRopes(float Dt);
    void DrawRope(FRope& R);
    bool MakeRopeJoint(FRope& R);
    UStaticMeshComponent* NewMesh(UStaticMesh* Mesh);
    UHierarchicalInstancedStaticMeshComponent* NewInstances(UStaticMesh* Mesh, int32 CullCm);
    static void HideInstance(UHierarchicalInstancedStaticMeshComponent* Comp, int32 Instance, const FVector& Where);
    terra::Vec3 EndPoint(const FRopeEnd& E) const;

    UPROPERTY(Transient) TObjectPtr<UTerraWorldSubsystem> Sim;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> TreeMeshes;    // with roots
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> CutMeshes;     // same trees without
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> BushMeshes;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMesh>> RockMeshes;
    UPROPERTY(Transient) TObjectPtr<UStaticMesh> LinkMesh;
    UPROPERTY(Transient) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> TreeInst;
    UPROPERTY(Transient) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> StumpInst; // pine, birch
    UPROPERTY(Transient) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> BushInst;
    UPROPERTY(Transient) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> RockInst;

    TArray<FTerraTreeShape> TreeShapes;
    TArray<FTree> Trees;
    TArray<FBush> Bushes;
    TArray<FRock> Rocks;
    TArray<FRope> Ropes;
    TArray<FRopeSave> PendingRopes;
    TArray<int32> SolidTrees, Logs;
    TMap<uint32, int32> TreeOfBody;
    TArray<FAgent> Agents;
    float ActivationClock = 0.f, PendingClock = 0.f;
    int32 CheckCursor = 0;
    int32 NextRope = 1;
    FDelegateHandle SimHandle, StartHandle;
};
