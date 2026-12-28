// The visible person: procedural skinned mesh, or a MetaHuman when one is installed.
#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "ProceduralMeshComponent.h"
#include "TerraHumanAnim.h"
#include "TerraHumanMocap.h"
#include "TerraHumanComponent.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPoseableMeshComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;

// Component origin = between the feet, +X forward, centimetres.
UCLASS()
class UTerraHumanComponent : public USceneComponent
{
    GENERATED_BODY()
public:
    UTerraHumanComponent();
    virtual void OnUnregister() override;

    void ApplyLook(const FTerraCharacterLook& Look);
    void Animate(const FTerraAnimInput& In, float Dt);
    void SetGrime(float Dirt, float Wetness);     // 0..1 each
    void SetHeadHidden(bool bHidden) { bHeadHidden = bHidden; }
    FVector EyeLocation() const;                  // world
    FVector HipOffset() const;                    // component space, bind pose, cm
    float BodyScale() const { return Model.Scale; }
    bool UsesMetaHuman() const { return MetaBody != nullptr; }
    AActor* MetaHumanActor() const { return MetaActor; }
    // Where the visible hand (0 left, 1 right) really closes, or the sole of the foot (2, 3) really rests: measured on the posed bones, world, cm.
    bool HoldPoint(int32 Limb, FVector& Out) const;
    FTerraGroundFn Ground; // terrain under the feet on foot; unset while riding or standing on a machine
    const FTerraHumanMocap& Motion() const { return Mocap; }
    void SeePastChest(bool bOn); // the wearer's own eyes: the chest is pressed back out of the way (not its shadow)
    void BlendFromCurrent(float Seconds); // the next pose changes are eased from the pose shown now
    bool bFullDetail = false; // portraits: finest mesh every frame, whatever the player camera does

    // Game thread time spent animating and skinning, for measurements.
    double CostSeconds = 0.0;
    int32 SkinCount = 0;
    int32 ShownLod() const { return Shown; }

private:
    void Ensure();
    void Rebuild();
    void ApplyColors();
    void Skin(int32 Lod);
    void Show(int32 Lod);
    float ViewDistance() const; // metres to the player camera, corrected for its lens
    // MetaHuman path (TerraMetaHuman.cpp).
    bool SpawnMetaHuman(const FTerraCharacterLook& Look);
    void DestroyMetaHuman();
    void PoseMetaHuman();
    void PlantMetaFeet();
    void CurlMetaFingers();
    void HoldControls(); // TerraHumanSeat.cpp
    const FTransform& SeatBone(const TCHAR* Name) const; // reference pose, component space
    void RememberRefPose();
    // Our own person from the core data (TerraHumanPerson.cpp).
    bool SpawnPerson(const FTerraCharacterLook& Look);
    void DressPerson();
    void GrimePerson();
    void DestroyPerson();
    void DestroyGrooms();
    void ShowHead();
    UMaterialInterface* Body_Material(int32 Slot) const;

    UPROPERTY() TObjectPtr<USkeletalMeshComponent> SkinHead;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Grooms;
    FString PersonWho, GroomKey;
    float MeshScale = 1.f;

    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
    UPROPERTY() TObjectPtr<UMaterialInterface> Fallback;
    UPROPERTY() TObjectPtr<AActor> MetaActor;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> MetaBody;

    TerraHuman::FModel Model;
    FTerraCharacterLook Current;
    FTerraHumanAnimator Animator;
    FTerraPoseResult Pose;
    FTerraHumanMocap Mocap;
    FTerraPoseResult BlendPose;
    float BlendTime = 0.f, BlendLength = 1.f;
    TArray<FVector> SkinVerts[TerraHuman::GroupCount], SkinNormals[TerraHuman::GroupCount]; // reused every frame
    TArray<FProcMeshTangent> SkinTangents[TerraHuman::GroupCount];
    int32 Shown = INDEX_NONE;     // detail level on screen
    float Waiting = 0.f;          // time since the last pose
    float Landing = -1.f;
    FTerraSeatTouch SeatTouch[4]; // left hand, right hand, left foot, right foot
    mutable TMap<FName, FTransform> SeatRef;
    mutable TWeakObjectPtr<const UObject> SeatRefOf;
    TMap<FName, FQuat> MetaRefRot;
    TMap<FName, FVector> MetaRefPos;
    FVector3f GearShift = FVector3f::ZeroVector; // MetaHuman head minus ours, for helmet and glasses
    uint32 Built = 0;
    float Dirt = 0.f, Wet = 0.f;
    bool bHeadHidden = false;
    bool bPosed = false;
};
