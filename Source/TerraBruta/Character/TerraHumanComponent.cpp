// Mesh sections, materials, detail levels and CPU skinning of the procedural human.
#include "TerraHumanComponent.h"
#include "Character/TerraHumanMocap.h"

#include "Async/ParallelFor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

using namespace TerraHuman;

namespace
{
const TCHAR* HumanMaterialName(int32 Group)
{
    switch (Group)
    {
    case GrpSkin: return TEXT("M_TC_Skin");
    case GrpEye: return TEXT("M_TC_Eye");
    case GrpHair: return TEXT("M_TC_Hair");
    case GrpFabric: return TEXT("M_TC_Fabric");
    case GrpLeather: return TEXT("M_TC_Leather");
    case GrpPlastic: return TEXT("M_TC_Plastic");
    case GrpReflective: return TEXT("M_TC_Reflective");
    default: return TEXT("M_TC_Lens");
    }
}

// Colour of one slot of a draw group (UV3.x picks the slot in the shader).
FLinearColor HumanSlotColor(const FTerraCharacterLook& L, int32 Group, int32 Slot)
{
    switch (Group)
    {
    case GrpSkin: return L.Skin;
    case GrpEye: return FLinearColor(0.72f, 0.70f, 0.68f);
    case GrpHair: return L.HairColor;
    case GrpFabric: return Slot == 0 ? L.JacketColor : (Slot == 1 ? L.TrousersColor : FLinearColor(0.11f, 0.115f, 0.125f));
    case GrpLeather:
        if (Slot == 1) { return L.Gloves == 2 ? FLinearColor(0.20f, 0.09f, 0.03f) : FLinearColor(0.42f, 0.30f, 0.10f); }
        return Slot == 2 ? FLinearColor(0.14f, 0.075f, 0.028f) : FLinearColor(0.018f, 0.016f, 0.015f);
    case GrpPlastic: return L.HelmetColor;
    case GrpReflective: return FLinearColor(0.55f, 0.58f, 0.60f);
    default: return FLinearColor(0.05f, 0.09f, 0.12f);
    }
}

// Detail level for a camera distance in metres (as seen through a 75 degree lens), with a margin against flicker.
int32 HumanLod(float Distance, int32 Current)
{
    const float Near = Current == 0 ? 2.4f : 2.1f, Far = Current == 2 ? 14.f : 15.5f;
    return Distance < Near ? 0 : (Distance < Far ? 1 : 2);
}
}

UTerraHumanComponent::UTerraHumanComponent()
{
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Basic(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Fallback = Basic.Object;
}

void UTerraHumanComponent::Ensure()
{
    if (Mesh || !GetOwner()) { return; }
    Mesh = NewObject<UProceduralMeshComponent>(GetOwner(), NAME_None, RF_Transient);
    Mesh->SetupAttachment(this);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->bUseAsyncCooking = true;
    Mesh->RegisterComponent();
}

void UTerraHumanComponent::OnUnregister()
{
    DestroyMetaHuman();
    Super::OnUnregister();
}

void UTerraHumanComponent::ApplyLook(const FTerraCharacterLook& Look)
{
    Ensure();
    if (!Mesh) { return; }
    const bool bTaller = Built != 0 && !FMath::IsNearlyEqual(Current.Height, Look.Height, 0.004f);
    Current = Look;
    const uint32 Hash = (ShapeHash(Look) ^ (uint32(Look.Face) * 2654435761u)) | 1u;
    if (Hash != Built)
    {
        Built = Hash;
        DestroyMetaHuman();
        TerraHuman::Build(Look, Model);
        SpawnMetaHuman(Look);
        Rebuild();
    }
    else if (bTaller)
    {
        if (UsesMetaHuman())
        {
            Built = 0; // the MetaHuman is scaled when spawned
            ApplyLook(Look);
            return;
        }
        TerraHuman::Rescale(Model, Look.Height);
        Rebuild();
    }
    ApplyColors();
    DressPerson();
}

void UTerraHumanComponent::Rebuild()
{
    // With a MetaHuman only the head gear of the procedural model is kept.
    if (UsesMetaHuman())
    {
        for (int32 S = 0; S < SectionCount; ++S)
        {
            FPart& Part = Model.Parts[S];
            const bool bGear = !SkinHead && (S == SecHelmet || S == SecLens || S == SecDark || S == SecReflective); // our people bring their own
            TArray<int32> Kept;
            for (int32 T = 0; bGear && T + 2 < Part.Tri.Num(); T += 3)
            {
                if (Part.B0[Part.Tri[T]] == Head)
                {
                    Kept.Append({ Part.Tri[T], Part.Tri[T + 1], Part.Tri[T + 2] });
                }
            }
            Part.Tri = MoveTemp(Kept);
        }
        BuildLods(Model);
    }

    Mesh->ClearAllMeshSections();
    Materials.SetNum(GroupCount);
    for (int32 G = 0; G < GroupCount; ++G)
    {
        const FString Name = HumanMaterialName(G);
        UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr,
            *FString::Printf(TEXT("/Game/Terra/Character/%s.%s"), *Name, *Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
        if (!Base)
        {
            static bool bWarned = false;
            if (!bWarned) { UE_LOG(LogTerra, Warning, TEXT("Character material %s missing, using flat colours."), *Name); bWarned = true; }
            Base = Fallback;
        }
        Materials[G] = UMaterialInstanceDynamic::Create(Base, this);
    }

    int32 Count[LodCount] = {};
    for (int32 L = 0; L < LodCount; ++L)
    {
        for (int32 G = 0; G < GroupCount; ++G) { Count[L] += Model.Lod[L][G].Tri.Num() > 0 ? Model.Lod[L][G].Pos.Num() : 0; }
    }
    UE_LOG(LogTerra, Log, TEXT("Person vertices per detail level: %d, %d, %d"), Count[0], Count[1], Count[2]);
    // Section = level * GroupCount + group. All levels are created once, one of them is shown.
    for (int32 L = 0; L < LodCount; ++L)
    {
        for (int32 G = 0; G < GroupCount; ++G)
        {
            const FPart& Part = Model.Lod[L][G];
            if (Part.Tri.Num() == 0) { continue; }
            TArray<FVector> Verts, Normals;
            TArray<FVector2D> UVs, UVs1, UVs2, UVs3;
            TArray<FProcMeshTangent> Tangents;
            Verts.Reserve(Part.Pos.Num());
            for (int32 I = 0; I < Part.Pos.Num(); ++I)
            {
                Verts.Add(FVector(Part.Pos[I]) * 100.0);
                Normals.Add(FVector(Part.Nrm[I]));
                UVs.Add(FVector2D(Part.UV[I]));
                UVs1.Add(FVector2D(Part.UV1[I]));
                UVs2.Add(FVector2D(Part.UV2[I]));
                UVs3.Add(FVector2D(Part.UV3[I]));
                Tangents.Add(FProcMeshTangent(FVector(Part.Tan[I]), Part.Flip[I] != 0));
            }
            const int32 Section = L * GroupCount + G;
            Mesh->CreateMeshSection(Section, Verts, Part.Tri, Normals, UVs, UVs1, UVs2, UVs3, Part.Col, Tangents, false);
            Mesh->SetMaterial(Section, Materials[G]);
            Mesh->SetMeshSectionVisible(Section, false);
        }
    }
    Shown = INDEX_NONE;
    bPosed = false;
}

void UTerraHumanComponent::Show(int32 Lod)
{
    if (Lod == Shown) { return; }
    for (int32 L = 0; L < LodCount; ++L)
    {
        for (int32 G = 0; G < GroupCount; ++G)
        {
            if (Model.Lod[L][G].Tri.Num() > 0) { Mesh->SetMeshSectionVisible(L * GroupCount + G, L == Lod); }
        }
    }
    Shown = Lod;
}

void UTerraHumanComponent::ApplyColors()
{
    const FLinearColor Mud(0.085f, 0.052f, 0.028f);
    for (int32 G = 0; G < Materials.Num(); ++G)
    {
        UMaterialInstanceDynamic* Mid = Materials[G];
        if (!Mid) { continue; }
        FLinearColor C = HumanSlotColor(Current, G, 0);
        if (Mid->Parent == Fallback)
        {
            // No custom shader: bake mud and water into the flat colour.
            const float Exposure = G == GrpFabric ? 0.5f : (G == GrpLeather ? 0.7f : (G == GrpEye ? 0.f : 0.2f));
            C = FMath::Lerp(C, Mud, Dirt * Exposure) * (1.f - 0.45f * Wet);
            C.A = 1.f;
        }
        Mid->SetVectorParameterValue(TEXT("Color"), C);
        Mid->SetVectorParameterValue(TEXT("Color1"), HumanSlotColor(Current, G, 1));
        Mid->SetVectorParameterValue(TEXT("Color2"), HumanSlotColor(Current, G, 2));
        if (G == GrpSkin)
        {
            const float Rose = Current.Body == 1 ? 0.54f : 0.58f; // near the skin tone, never a painted-on look
            Mid->SetVectorParameterValue(TEXT("LipColor"), FLinearColor(Current.Skin.R * 0.86f, Current.Skin.G * Rose, Current.Skin.B * (Rose + 0.04f)));
            Mid->SetVectorParameterValue(TEXT("StubbleColor"), FMath::Lerp(Current.Skin, Current.HairColor, 0.65f));
        }
        if (G == GrpEye) { Mid->SetVectorParameterValue(TEXT("IrisColor"), Current.EyeColor); }
        Mid->SetScalarParameterValue(TEXT("Dirt"), Dirt);
        Mid->SetScalarParameterValue(TEXT("Wetness"), Wet);
    }
}

void UTerraHumanComponent::SetGrime(float InDirt, float InWet)
{
    InDirt = FMath::Clamp(InDirt, 0.f, 1.f);
    InWet = FMath::Clamp(InWet, 0.f, 1.f);
    if (FMath::Abs(InDirt - Dirt) < 0.02f && FMath::Abs(InWet - Wet) < 0.02f) { return; }
    Dirt = InDirt;
    Wet = InWet;
    ApplyColors();
    GrimePerson();
}

float UTerraHumanComponent::ViewDistance() const
{
    const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC || !PC->PlayerCameraManager) { return 0.f; }
    const APlayerCameraManager& Camera = *PC->PlayerCameraManager;
    const FVector Middle = GetComponentTransform().TransformPosition(FVector(0.0, 0.0, 130.0 * Model.Scale));
    const float Lens = FMath::Tan(FMath::DegreesToRadians(Camera.GetFOVAngle() * 0.5f)) / 0.767f;
    return float(FVector::Dist(Camera.GetCameraLocation(), Middle)) * 0.01f * Lens;
}

static TAutoConsoleVariable<int32> CVarMocap(TEXT("terra.Mocap"), TERRA_HAS_MOCAP, TEXT("Captured motion on foot (0: the older computed gait)."));

void UTerraHumanComponent::Animate(const FTerraAnimInput& In, float Dt)
{
    if (!Mesh || Built == 0) { return; }
    const double Start = FPlatformTime::Seconds();
    ON_SCOPE_EXIT { CostSeconds += FPlatformTime::Seconds() - Start; };

    const float Distance = bFullDetail ? 0.f : ViewDistance();
    // A hidden head means first person or a cockpit: the arms do not need the portrait mesh.
    const int32 Lod = bFullDetail ? 0 : (bHeadHidden ? 1 : HumanLod(Distance, Shown < 0 ? 1 : Shown));
    Waiting += Dt;
    if (In.LandSeverity >= 0.f) { Landing = In.LandSeverity; }
    if (bPosed && Lod == Shown && !bFullDetail && !UsesMetaHuman())
    {
        // Nothing to do while unseen; farther away the pose changes less often.
        if (!Mesh->WasRecentlyRendered(0.3f)) { return; }
        const float Interval = Distance < 8.f ? 0.f : (Distance < 16.f ? 1.f / 30.f : (Distance < 40.f ? 0.1f : 0.25f));
        if (Waiting < Interval) { return; }
    }
    FTerraAnimInput Now = In;
    Now.LandSeverity = Landing; // a landing between two updates is not lost
    const float Step = FMath::Min(Waiting, 0.25f);
    Animator.Evaluate(Model, Now, Step, Pose);
    if (CVarMocap.GetValueOnGameThread() != 0) { Mocap.Apply(Model, Now, Step, GetComponentTransform(), Ground, bHeadHidden, Pose); }
    else { Mocap.Weight = 0.f; }
    if (BlendTime > 0.f)
    {
        BlendTime = FMath::Max(0.f, BlendTime - Step);
        const float Old = FMath::SmoothStep(0.f, 1.f, BlendTime / BlendLength);
        for (int32 B = 0; B < BoneCount; ++B)
        {
            Pose.Rot[B] = FQuat4f::Slerp(Pose.Rot[B], BlendPose.Rot[B], Old);
            Pose.Pos[B] = FMath::Lerp(Pose.Pos[B], BlendPose.Pos[B], Old);
        }
    }
    Waiting = 0.f;
    Landing = -1.f;
    ShowHead();
    for (int32 I = 0; I < 2; ++I)
    {
        SeatTouch[I] = In.SeatHands[I]; // unused unless seated or climbing a machine's steps
        SeatTouch[2 + I] = In.SeatFeet[I];
    }
    if (UsesMetaHuman()) { PoseMetaHuman(); } // first: the head gear follows its head
    Skin(Lod);
    Show(Lod);
    ++SkinCount;
    bPosed = true;
}

void UTerraHumanComponent::BlendFromCurrent(float Seconds)
{
    if (!bPosed) { return; }
    BlendPose = Pose;
    BlendTime = BlendLength = Seconds;
}

void UTerraHumanComponent::Skin(int32 Lod)
{
    // One matrix per bone, then all groups in one parallel pass of chunks.
    struct FBoneMatrix { FVector3f X, Y, Z, T; };
    FBoneMatrix Bones[BoneCount];
    for (int32 B = 0; B < BoneCount; ++B)
    {
        const FQuat4f& R = Pose.Rot[B];
        Bones[B].X = R.RotateVector(FVector3f(1.f, 0.f, 0.f));
        Bones[B].Y = R.RotateVector(FVector3f(0.f, 1.f, 0.f));
        Bones[B].Z = R.RotateVector(FVector3f(0.f, 0.f, 1.f));
        Bones[B].T = Pose.Pos[B] - R.RotateVector(Model.Bones[B].Pos);
    }
    if (GearShift != FVector3f::ZeroVector) { Bones[Head].T += GearShift; }

    constexpr int32 Chunk = 768;
    struct FJob { int32 Group, First, Count; };
    TArray<FJob, TInlineAllocator<64>> Jobs;
    for (int32 G = 0; G < GroupCount; ++G)
    {
        const int32 Num = Model.Lod[Lod][G].Tri.Num() > 0 ? Model.Lod[Lod][G].Pos.Num() : 0;
        SkinVerts[G].SetNumUninitialized(Num, EAllowShrinking::No);
        SkinNormals[G].SetNumUninitialized(Num, EAllowShrinking::No);
        SkinTangents[G].SetNum(Num, EAllowShrinking::No);
        for (int32 First = 0; First < Num; First += Chunk) { Jobs.Add({ G, First, FMath::Min(Chunk, Num - First) }); }
    }

    const bool bCollapse = bHeadHidden;
    const FVector3f Hidden = Pose.Pos[Chest];
    ParallelFor(Jobs.Num(), [&](int32 J)
    {
        const FJob& Job = Jobs[J];
        const FPart& Part = Model.Lod[Lod][Job.Group];
        FVector* Verts = SkinVerts[Job.Group].GetData();
        FVector* Normals = SkinNormals[Job.Group].GetData();
        FProcMeshTangent* Tangents = SkinTangents[Job.Group].GetData();
        for (int32 I = Job.First; I < Job.First + Job.Count; ++I)
        {
            const int32 A = Part.B0[I];
            const FBoneMatrix& M = Bones[A];
            const FVector3f& Q = Part.Pos[I];
            const FVector3f& N = Part.Nrm[I];
            const FVector3f& T = Part.Tan[I];
            FVector3f P = M.X * Q.X + M.Y * Q.Y + M.Z * Q.Z + M.T;
            FVector3f Nrm = M.X * N.X + M.Y * N.Y + M.Z * N.Z;
            const float W = Part.W0[I];
            if (W < 0.999f)
            {
                const FBoneMatrix& O = Bones[Part.B1[I]];
                P = P * W + (O.X * Q.X + O.Y * Q.Y + O.Z * Q.Z + O.T) * (1.f - W);
                Nrm = Nrm * W + (O.X * N.X + O.Y * N.Y + O.Z * N.Z) * (1.f - W);
                Nrm *= FMath::InvSqrt(FMath::Max(Nrm.SizeSquared(), 1e-8f));
            }
            // First person: fold the head into the chest so that the camera sees out.
            if (bCollapse && (A == Head || A >= EyeL)) { P = Hidden; }
            Verts[I] = FVector(P) * 100.0;
            Normals[I] = FVector(Nrm);
            Tangents[I].TangentX = FVector(M.X * T.X + M.Y * T.Y + M.Z * T.Z);
            Tangents[I].bFlipTangentY = Part.Flip[I] != 0;
        }
    });

    const TArray<FVector2D> NoUV;
    const TArray<FColor> NoColor;
    for (int32 G = 0; G < GroupCount; ++G)
    {
        if (SkinVerts[G].Num() == 0) { continue; }
        Mesh->UpdateMeshSection(Lod * GroupCount + G, SkinVerts[G], SkinNormals[G], NoUV, NoColor, SkinTangents[G]);
    }
}

FVector UTerraHumanComponent::EyeLocation() const
{
    const float S = Model.Scale;
    const FVector3f Local = bPosed ? Pose.Pos[Head] + Pose.Rot[Head].RotateVector(FVector3f(0.085f, 0.f, 0.085f) * S)
                                   : FVector3f(0.09f, 0.f, 1.68f) * S;
    return GetComponentTransform().TransformPosition(FVector(Local) * 100.0);
}

void UTerraHumanComponent::SeePastChest(bool bOn)
{
    if (!MetaBody) { return; }
    MetaBody->SetScalarParameterValueOnMaterials(TEXT("OwnView"), bOn ? 1.f : 0.f);
    MetaBody->SetVectorParameterValueOnMaterials(TEXT("OwnForward"), GetForwardVector());
}

FVector UTerraHumanComponent::HipOffset() const { return FVector(Model.Bones[Pelvis].Pos) * 100.0; }
