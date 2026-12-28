// MetaHuman path. Uses only engine classes, so it builds with the MetaHuman plugins disabled:
// the assembled blueprint is spawned by path and its body is driven through a poseable mesh.
#include "TerraHumanComponent.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/Paths.h"

using namespace TerraHuman;

namespace
{
TAutoConsoleVariable<int32> CVarMetaHuman(TEXT("terra.MetaHuman"), 1,
    TEXT("1 = use a MetaHuman from /Game/MetaHumans when one exists, 0 = always the built-in human."));

// Assembled blueprints: /Game/MetaHumans/<Name>/BP_<Name>.
TArray<FString> FindMetaHumans()
{
    const FString Root = FPaths::ProjectContentDir() / TEXT("MetaHumans");
    TArray<FString> Files, Paths;
    IFileManager::Get().FindFilesRecursive(Files, *Root, TEXT("BP_*.uasset"), true, false);
    for (const FString& File : Files)
    {
        const FString Name = FPaths::GetBaseFilename(File);
        const FString Folder = FPaths::GetCleanFilename(FPaths::GetPath(File));
        if (Name == TEXT("BP_") + Folder)
        {
            Paths.Add(FString::Printf(TEXT("/Game/MetaHumans/%s/%s.%s_C"), *Folder, *Name, *Name));
        }
    }
    Paths.Sort();
    return Paths;
}

// Our bone, MetaHuman bone, MetaHuman child and our child that give the limb direction.
struct FBoneMap { EBone Bone; const TCHAR* Name; const TCHAR* Child; EBone ChildBone; };
const FBoneMap MetaMap[] = {
    { Pelvis, TEXT("pelvis"), nullptr, Pelvis }, { Spine, TEXT("spine_02"), nullptr, Spine },
    { Chest, TEXT("spine_04"), nullptr, Chest }, { Neck, TEXT("neck_01"), nullptr, Neck }, { Head, TEXT("head"), nullptr, Head },
    { UpperArmL, TEXT("upperarm_l"), TEXT("lowerarm_l"), ForeArmL }, { ForeArmL, TEXT("lowerarm_l"), TEXT("hand_l"), HandL },
    { UpperArmR, TEXT("upperarm_r"), TEXT("lowerarm_r"), ForeArmR }, { ForeArmR, TEXT("lowerarm_r"), TEXT("hand_r"), HandR },
    { ThighL, TEXT("thigh_l"), TEXT("calf_l"), ShinL }, { ShinL, TEXT("calf_l"), TEXT("foot_l"), FootL },
    { ThighR, TEXT("thigh_r"), TEXT("calf_r"), ShinR }, { ShinR, TEXT("calf_r"), TEXT("foot_r"), FootR },
};
}

bool UTerraHumanComponent::SpawnMetaHuman(const FTerraCharacterLook& Look)
{
    if (CVarMetaHuman.GetValueOnGameThread() == 0 || !GetWorld()) { return false; }
    if (SpawnPerson(Look)) { return true; }
    const TArray<FString> Found = FindMetaHumans();
    if (Found.Num() == 0) { return false; }
    const FString& Path = Found[Look.Body % Found.Num()];
    UClass* Class = LoadClass<AActor>(nullptr, *Path);
    if (!Class)
    {
        UE_LOG(LogTerra, Warning, TEXT("Could not load %s, using the built-in human."), *Path);
        return false;
    }
    FActorSpawnParameters Params;
    Params.Owner = GetOwner();
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    AActor* Actor = GetWorld()->SpawnActor<AActor>(Class, FTransform::Identity, Params);
    if (!Actor) { return false; }

    USkeletalMeshComponent* Body = nullptr;
    TArray<USkeletalMeshComponent*> Skeletal;
    Actor->GetComponents(Skeletal);
    for (USkeletalMeshComponent* C : Skeletal)
    {
        if (C->GetName().Contains(TEXT("Body"))) { Body = C; }
    }
    if (!Body || !Body->GetSkeletalMeshAsset())
    {
        UE_LOG(LogTerra, Warning, TEXT("%s has no Body mesh, using the built-in human."), *Path);
        Actor->Destroy();
        return false;
    }
    Actor->SetActorEnableCollision(false);
    Actor->AttachToComponent(this, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    // MetaHuman meshes face +Y. Sizes follow the look.
    const float Scale = FMath::Clamp(Look.Height, 1.5f, 2.1f) / 1.78f;
    const float Wide = Scale * FMath::Lerp(0.95f, 1.08f, FMath::Clamp(Look.Build, 0.f, 1.f));
    Actor->SetActorRelativeRotation(FRotator(0.f, -90.f, 0.f));
    Actor->SetActorRelativeScale3D(FVector(Wide, Wide, Scale));
    MeshScale = Scale;

    MetaBody = NewObject<UPoseableMeshComponent>(Actor, NAME_None, RF_Transient);
    MetaBody->SetupAttachment(Body->GetAttachParent() ? Body->GetAttachParent() : Actor->GetRootComponent());
    MetaBody->SetRelativeTransform(Body->GetRelativeTransform());
    MetaBody->SetSkinnedAssetAndUpdate(Body->GetSkeletalMeshAsset());
    for (int32 M = 0; M < Body->GetNumMaterials(); ++M) { MetaBody->SetMaterial(M, Body->GetMaterial(M)); }
    MetaBody->RegisterComponent();
    for (USkeletalMeshComponent* C : Skeletal)
    {
        C->SetLeaderPoseComponent(MetaBody);
    }
    Body->SetVisibility(false, false);

    RememberRefPose();


    // Grooms are found by class name to avoid a dependency on the HairStrands plugin.
    TArray<UPrimitiveComponent*> Prims;
    Actor->GetComponents(Prims);
    for (UPrimitiveComponent* C : Prims)
    {
        if (!C->GetClass()->GetName().Contains(TEXT("Groom"))) { continue; }
        const FString Name = C->GetName();
        const bool bBeard = Name.Contains(TEXT("Beard")) || Name.Contains(TEXT("Mustache"));
        const bool bHair = Name.Contains(TEXT("Hair"));
        if (bBeard) { C->SetVisibility(Look.Beard != 0); }
        else if (bHair) { C->SetVisibility(Look.Hair != 0 && Look.Helmet == 0); }
        if (bBeard || bHair)
        {
            for (int32 M = 0; M < C->GetNumMaterials(); ++M)
            {
                if (UMaterialInstanceDynamic* Mid = C->CreateDynamicMaterialInstance(M))
                {
                    // MetaHuman hair shaders are driven by melanin, not by RGB.
                    const float Luma = Look.HairColor.GetLuminance();
                    Mid->SetScalarParameterValue(TEXT("hairMelanin"), FMath::Clamp(1.f - Luma * 2.2f, 0.f, 1.f));
                    Mid->SetScalarParameterValue(TEXT("hairRedness"), FMath::Clamp((Look.HairColor.R - Look.HairColor.G) * 3.f, 0.f, 1.f));
                }
            }
        }
    }
    MetaActor = Actor;
    return true;
}

void UTerraHumanComponent::RememberRefPose()
{
    MetaRefRot.Reset();
    MetaRefPos.Reset();
    for (const FBoneMap& B : MetaMap)
    {
        for (const TCHAR* Name : { B.Name, B.Child })
        {
            if (!Name || MetaBody->GetBoneIndex(Name) == INDEX_NONE) { continue; }
            const FTransform Ref = MetaBody->GetBoneTransformByName(Name, EBoneSpaces::ComponentSpace);
            MetaRefRot.Add(Name, Ref.GetRotation());
            MetaRefPos.Add(Name, Ref.GetLocation());
        }
    }
}

void UTerraHumanComponent::DestroyMetaHuman()
{
    DestroyPerson();
    if (MetaActor && IsValid(MetaActor)) { MetaActor->Destroy(); }
    MetaActor = nullptr;
    MetaBody = nullptr;
    GearShift = FVector3f::ZeroVector;
}

// Fingers close as much as ours do, around axes measured on the MetaHuman hand itself.
void UTerraHumanComponent::CurlMetaFingers()
{
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const TCHAR* Suffix = Side == 0 ? TEXT("_l") : TEXT("_r");
        auto Has = [this](const FString& Name) { return MetaBody->GetBoneIndex(*Name) != INDEX_NONE; };
        auto At = [this](const FString& Name) { return MetaBody->GetBoneLocationByName(*Name, EBoneSpaces::ComponentSpace); };
        const FString Hand = FString(TEXT("hand")) + Suffix, Index = FString(TEXT("index_01")) + Suffix,
                      Pinky = FString(TEXT("pinky_01")) + Suffix, Thumb = FString(TEXT("thumb_02")) + Suffix;
        if (!Has(Hand) || !Has(Index) || !Has(Pinky) || !Has(Thumb)) { continue; }
        FVector Palm = FVector::CrossProduct(At(Index) - At(Hand), At(Pinky) - At(Hand)).GetSafeNormal();
        if (FVector::DotProduct(Palm, At(Thumb) - At(Hand)) < 0.0) { Palm = -Palm; }

        const int32 O = Side * ArmStride;
        const float Curl = (Pose.Rot[HandL + O].Inverse() * Pose.Rot[Fing1L + O]).GetAngle();
        for (const TCHAR* Finger : { TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky"), TEXT("thumb") })
        {
            const bool bThumb = FCString::Strcmp(Finger, TEXT("thumb")) == 0;
            const FString Root = FString::Printf(TEXT("%s_01%s"), Finger, Suffix);
            const FString Next = FString::Printf(TEXT("%s_02%s"), Finger, Suffix);
            if (!Has(Root) || !Has(Next) || (bThumb && SeatTouch[Side].bUsed)) { continue; } // at the controls: see HoldControls
            // The axis comes from the straight finger. Taken from the one bent a frame ago, a tight grip turned it round every frame.
            MetaBody->ResetBoneTransformByName(*Root);
            const FVector Axis = FVector::CrossProduct((At(Next) - At(Root)).GetSafeNormal(), Palm).GetSafeNormal();
            for (int32 Joint = 1; Joint <= 3; ++Joint)
            {
                const FString Name = FString::Printf(TEXT("%s_0%d%s"), Finger, Joint, Suffix);
                if (!Has(Name)) { continue; }
                // Start from the reference pose so that the curl does not add up frame after frame.
                MetaBody->ResetBoneTransformByName(*Name);
                const FQuat BoneRot = MetaBody->GetBoneTransformByName(*Name, EBoneSpaces::ComponentSpace).GetRotation();
                const FQuat Bend(Axis, Curl * (bThumb ? 0.3f : (Joint == 1 ? 0.9f : 1.f)));
                MetaBody->SetBoneRotationByName(*Name, (Bend * BoneRot).Rotator(), EBoneSpaces::ComponentSpace);
            }
        }
    }
}

// The MetaHuman's legs are not quite ours: on foot its ankles are put where ours are, so planted feet stay put.
void UTerraHumanComponent::PlantMetaFeet()
{
    const FQuat ToMesh(FVector::UpVector, UE_HALF_PI);
    const FTransform Mine = GetComponentTransform(), Theirs = MetaBody->GetComponentTransform();
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const FName Thigh(Side == 0 ? TEXT("thigh_l") : TEXT("thigh_r")), Calf(Side == 0 ? TEXT("calf_l") : TEXT("calf_r")),
                    Foot(Side == 0 ? TEXT("foot_l") : TEXT("foot_r"));
        if (SeatTouch[2 + Side].bUsed) { continue; } // on a tread or a pedal: see HoldControls
        if (MetaBody->GetBoneIndex(Foot) == INDEX_NONE || !MetaRefPos.Contains(Foot) || !MetaRefRot.Contains(Foot)) { continue; }
        const int32 O = Side * LegStride;
        FVector Target = Theirs.InverseTransformPosition(Mine.TransformPosition(FVector(Pose.Pos[FootL + O]) * 100.0));
        Target.Z = MetaRefPos[Foot].Z + (Pose.Pos[FootL + O].Z - Model.Bones[FootL + O].Pos.Z) * 100.0 / MeshScale;

        const FTransform Hip = MetaBody->GetBoneTransformByName(Thigh, EBoneSpaces::ComponentSpace);
        const FTransform Knee = MetaBody->GetBoneTransformByName(Calf, EBoneSpaces::ComponentSpace);
        const FVector Ankle = MetaBody->GetBoneLocationByName(Foot, EBoneSpaces::ComponentSpace);
        const double A = FVector::Dist(Hip.GetLocation(), Knee.GetLocation()), B = FVector::Dist(Knee.GetLocation(), Ankle);
        const FVector To = Target - Hip.GetLocation();
        const double D = FMath::Clamp(To.Size(), FMath::Abs(A - B) + 1.0, (A + B) * 0.9995);
        const FVector Axis = To.GetSafeNormal(1e-6, FVector::DownVector);
        const FVector Pole = Knee.GetLocation() - Hip.GetLocation();
        const FVector Out = (Pole - Axis * FVector::DotProduct(Pole, Axis)).GetSafeNormal(1e-6, FVector::RightVector);
        const double CosA = FMath::Clamp((A * A + D * D - B * B) / (2.0 * A * D), -1.0, 1.0);
        const FVector Joint = Hip.GetLocation() + (Axis * CosA + Out * FMath::Sqrt(1.0 - CosA * CosA)) * A;

        const FVector HaveA = (Knee.GetLocation() - Hip.GetLocation()).GetSafeNormal(), HaveB = (Ankle - Knee.GetLocation()).GetSafeNormal();
        const FQuat TurnA = FQuat::FindBetweenNormals(HaveA, (Joint - Hip.GetLocation()).GetSafeNormal());
        const FQuat TurnB = FQuat::FindBetweenNormals(TurnA.RotateVector(HaveB), (Hip.GetLocation() + Axis * D - Joint).GetSafeNormal());
        const FQuat KneeRot = TurnB * TurnA * Knee.GetRotation();
        MetaBody->SetBoneRotationByName(Thigh, (TurnA * Hip.GetRotation()).Rotator(), EBoneSpaces::ComponentSpace);
        MetaBody->SetBoneRotationByName(Calf, KneeRot.Rotator(), EBoneSpaces::ComponentSpace);
        const FQuat Sole = ToMesh * FQuat(Pose.Rot[FootL + O]) * ToMesh.Inverse();
        MetaBody->SetBoneRotationByName(Foot, (Sole * MetaRefRot[Foot]).Rotator(), EBoneSpaces::ComponentSpace);
    }
}

void UTerraHumanComponent::PoseMetaHuman()
{
    if (!MetaBody) { return; }
    // Mesh space = our space turned by +90 degrees of yaw.
    const FQuat ToMesh(FVector::UpVector, UE_HALF_PI);
    for (const FBoneMap& B : MetaMap)
    {
        const FQuat* Ref = MetaRefRot.Find(B.Name);
        if (!Ref) { continue; }
        FQuat Delta;
        if (B.Child && MetaRefPos.Contains(B.Child))
        {
            // Limbs follow the direction of ours, whatever the bind pose of the MetaHuman.
            const FVector Want = ToMesh.RotateVector(FVector(Pose.Pos[B.ChildBone] - Pose.Pos[B.Bone])).GetSafeNormal();
            const FVector Have = (MetaRefPos[B.Child] - MetaRefPos[B.Name]).GetSafeNormal();
            Delta = FQuat::FindBetweenNormals(Have, Want);
        }
        else
        {
            Delta = ToMesh * FQuat(Pose.Rot[B.Bone]) * ToMesh.Inverse();
        }
        MetaBody->SetBoneRotationByName(B.Name, (Delta * *Ref).Rotator(), EBoneSpaces::ComponentSpace);
        if (B.Bone == Pelvis)
        {
            const FVector Offset = ToMesh.RotateVector(FVector(Pose.Pos[Pelvis] - Model.Bones[Pelvis].Pos)) * 100.0 / MeshScale;
            MetaBody->SetBoneLocationByName(B.Name, MetaRefPos[B.Name] + Offset, EBoneSpaces::ComponentSpace);
        }
    }
    HoldControls();
    CurlMetaFingers();
    if (Mocap.Weight > 0.5f) { PlantMetaFeet(); } // bone reads use the local poses: one refresh is enough
    MetaBody->RefreshBoneTransforms();
    // Hair and head gear hang on the follower head, which does not move its children when only the leader is posed.
    for (UStaticMeshComponent* C : Grooms) { if (C) { C->UpdateComponentToWorld(); } }
    if (MetaBody->GetBoneIndex(TEXT("head")) != INDEX_NONE)
    {
        const FVector World = MetaBody->GetBoneLocationByName(TEXT("head"), EBoneSpaces::WorldSpace);
        const FVector3f Ours = FVector3f(GetComponentTransform().InverseTransformPosition(World) * 0.01);
        GearShift = Ours - Pose.Pos[Head];
    }
}
