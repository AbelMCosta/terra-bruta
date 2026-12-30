// The person made from the MetaHuman Creator core data (Tools/Editor/human): skinned head and dressed body, card grooms.
// Only engine classes: no plugin is needed at run time. Without the assets the built-in human is used.
#include "TerraHumanComponent.h"

#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/PackageName.h"
#include "ReferenceSkeleton.h"

namespace
{
const TCHAR* Folder = TEXT("/Game/Terra/Character/Human");

template <class T> T* Load(const FString& Name)
{
    const FString Path = FString::Printf(TEXT("%s/%s"), Folder, *Name);
    return FPackageName::DoesPackageExist(Path) ? LoadObject<T>(nullptr, *(Path + TEXT(".") + Name)) : nullptr;
}

FString PersonName(const FTerraCharacterLook& Look)
{
    return FString::Printf(TEXT("%s%d"), Look.Body == 1 ? TEXT("F") : TEXT("M"), 1 + FMath::Min<int32>(Look.Face, 4));
}

// Each face's own hair colour, used while the player has not chosen one (order M1..M5, F1..F5).
int32 PersonSize(const FTerraCharacterLook& Look) { return Look.Build < 0.34f ? 0 : (Look.Build < 0.67f ? 1 : 2); }

const FLinearColor NaturalHair[2][5] = {
    { {0.022f, 0.014f, 0.009f}, {0.008f, 0.006f, 0.005f}, {0.16f, 0.15f, 0.14f}, {0.045f, 0.024f, 0.012f}, {0.012f, 0.009f, 0.007f} },
    { {0.012f, 0.008f, 0.006f}, {0.09f, 0.082f, 0.078f}, {0.009f, 0.006f, 0.005f}, {0.011f, 0.007f, 0.005f}, {0.11f, 0.055f, 0.022f} } };

FTransform RefBone(const USkeletalMesh* Mesh, const TCHAR* Bone) // in mesh space
{
    const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
    FTransform T = FTransform::Identity;
    for (int32 I = Skeleton.FindBoneIndex(Bone); I != INDEX_NONE; I = Skeleton.GetParentIndex(I)) { T *= Skeleton.GetRefBonePose()[I]; }
    return T;
}
}

bool UTerraHumanComponent::SpawnPerson(const FTerraCharacterLook& Look)
{
    const FString Who = PersonName(Look);
    // Three dressed bodies per body type (slim, average, heavy), chosen by the build.
    const int32 Size = PersonSize(Look);
    USkeletalMesh* Body = Load<USkeletalMesh>(FString::Printf(TEXT("%s_Worker%d"), *Who.Left(1), Size));
    USkeletalMesh* HeadMesh = Load<USkeletalMesh>(Who + TEXT("_Head"));
    if (!Body || !HeadMesh || !GetOwner()) { return false; }

    // Mesh space: faces +Y, centimetres. The head keeps its own width; only the body follows the build.
    // The head follows the body's bones: the height is the body's head joint plus what this head has above it.
    const float Top = RefBone(Body, TEXT("head")).GetLocation().Z + HeadMesh->GetBounds().GetBox().Max.Z - RefBone(HeadMesh, TEXT("head")).GetLocation().Z;
    MeshScale = FMath::Clamp(Look.Height, 1.5f, 2.1f) * 100.f / FMath::Max(Top, 100.f);
    const float Wide = MeshScale * FMath::Lerp(0.97f, 1.03f, FMath::Clamp(Look.Build, 0.f, 1.f));

    auto Set = [this](USkinnedMeshComponent* C, USkeletalMesh* Asset, const FVector& Scale)
    {
        C->SetupAttachment(this);
        C->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
        C->SetRelativeScale3D(Scale);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetSkinnedAssetAndUpdate(Asset);
        C->RegisterComponent();
    };
    MetaBody = NewObject<UPoseableMeshComponent>(GetOwner(), NAME_None, RF_Transient);
    Set(MetaBody, Body, FVector(Wide, Wide, MeshScale));
    SkinHead = NewObject<USkeletalMeshComponent>(GetOwner(), NAME_None, RF_Transient);
    Set(SkinHead, HeadMesh, FVector(MeshScale));
    SkinHead->SetLeaderPoseComponent(MetaBody);
    PersonWho = Who;
    RememberRefPose();
    return true;
}

// Materials, clothes, hair and beard: everything that changes without building the meshes again.
void UTerraHumanComponent::DressPerson()
{
    if (!SkinHead || !MetaBody) { return; }
    const FTerraCharacterLook& L = Current;
    const USkeletalMesh* HeadMesh = SkinHead->GetSkeletalMeshAsset();
    const float Top = HeadMesh->GetBounds().GetBox().Max.Z;
        // What people.py measured on this head.
    float EyeZ = Top - 12.0f, BrimZ = Top - 6.0f, BrimK = 0.12f;
    if (const UMaterialInterface* Measures = Load<UMaterialInterface>(TEXT("MI_") + PersonWho + TEXT("_Skin")))
    {
        Measures->GetScalarParameterValue(FName(TEXT("MeasuredEyeZ")), EyeZ);
        Measures->GetScalarParameterValue(FName(TEXT("BrimZ")), BrimZ);
        Measures->GetScalarParameterValue(FName(TEXT("BrimK")), BrimK);
    }
    const FLinearColor HairColor = L.HairColor.Equals(FTerraCharacterLook().HairColor, 0.002f)
        ? NaturalHair[L.Body == 1 ? 1 : 0][FMath::Min<int32>(L.Face, 4)] : L.HairColor;
    const FVector HeadAt = RefBone(HeadMesh, TEXT("head")).GetLocation();
    const float NeckZ = RefBone(HeadMesh, TEXT("neck_01")).GetLocation().Z + 0.5f;
    const float Waist = RefBone(Cast<USkeletalMesh>(MetaBody->GetSkinnedAsset()), TEXT("pelvis")).GetLocation().Z + 8.f;
    // Every face takes the chosen tone, the default one too: the skin seen matches the swatch.
    const FLinearColor Tone = L.Skin;

    UMaterialInterface* Hidden = Load<UMaterialInterface>(TEXT("M_Human_Hidden"));
    UMaterialInterface* SkinBody = Load<UMaterialInterface>(TEXT("MI_") + PersonWho + TEXT("_Body"));

    auto Dynamic = [](UMeshComponent* C, int32 Slot)
    {
        UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(C->GetMaterial(Slot));
        return Mid ? Mid : C->CreateDynamicMaterialInstance(Slot);
    };

    // The darker the skin, the less the whites and the iris may shine out of it.
    const float EyeShade = FMath::Lerp(0.45f, 1.f, FMath::Clamp((Tone.GetLuminance() - 0.03f) / 0.22f, 0.f, 1.f));

    const TArray<FName> HeadSlots = SkinHead->GetMaterialSlotNames();
    for (int32 S = 0; S < HeadSlots.Num(); ++S)
    {
        UMaterialInstanceDynamic* Mid = Dynamic(SkinHead, S);
        if (!Mid) { continue; }
        Mid->SetVectorParameterValue(TEXT("Tone"), Tone);
        Mid->SetScalarParameterValue(TEXT("Shade"), EyeShade);
        Mid->SetVectorParameterValue(TEXT("HairColor"), HairColor);
        Mid->SetVectorParameterValue(TEXT("EyeColor"), L.EyeColor);
        Mid->SetVectorParameterValue(TEXT("HairCentre"), FLinearColor(0.f, HeadAt.Y + 2.f, EyeZ + 2.f, 0.f));
        Mid->SetScalarParameterValue(TEXT("HairEyeZ"), EyeZ);
        Mid->SetScalarParameterValue(TEXT("EyeZ"), EyeZ);
        Mid->SetScalarParameterValue(TEXT("Woman"), L.Body == 1 ? 1.f : 0.f);
        Mid->SetScalarParameterValue(TEXT("NeckZ"), NeckZ);
        Mid->SetScalarParameterValue(TEXT("Stubble"), L.Body == 1 || L.Beard == 0 ? 0.f : (L.Beard == 1 ? 0.8f : 0.45f));
        Mid->SetScalarParameterValue(TEXT("Scalp"), L.Hair == 0 ? 0.2f : 0.45f);
    }

    const TArray<FName> BodySlots = MetaBody->GetMaterialSlotNames();
    // Where the cloth folds: the relief of the clothes (cloth.py) is drawn around these joints.
    const USkeletalMesh* Dressed = Cast<USkeletalMesh>(MetaBody->GetSkinnedAsset());
    auto Joint = [Dressed](const TCHAR* Bone) { const FVector At = RefBone(Dressed, Bone).GetLocation(); return FLinearColor(FMath::Abs(At.X), At.Y, At.Z, 0.f); };
    const FLinearColor Shoulder = Joint(TEXT("upperarm_l")), Elbow = Joint(TEXT("lowerarm_l")), Knee = Joint(TEXT("calf_l")), Ankle = Joint(TEXT("foot_l"));
    const FLinearColor Under(0.055f, 0.078f, 0.120f);
    for (int32 S = 0; S < BodySlots.Num(); ++S)
    {
        const FString Slot = BodySlots[S].ToString();
        const bool bSleeve = Slot == TEXT("sleeve"), bArms = Slot == TEXT("arms"), bShin = Slot == TEXT("shin"), bLegs = Slot == TEXT("legs");
        const bool bSkin = bArms || bLegs || (Slot == TEXT("hands") && L.Gloves == 0);
        const bool bShow = !(bSleeve && L.Jacket == 0) && !(bArms && L.Jacket != 0) && !(bShin && L.Trousers == 2)
            && !(bLegs && L.Trousers != 2) && !(Slot == TEXT("vest") && L.Jacket != 1);
        UMaterialInterface* Want = !bShow ? Hidden : (bSkin ? SkinBody : Body_Material(S));
        if (!Want) { continue; }
        UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(MetaBody->GetMaterial(S));
        if (!Mid || Mid->Parent != Want)
        {
            Mid = UMaterialInstanceDynamic::Create(Want, this);
            MetaBody->SetMaterial(S, Mid);
        }
        if (bSkin)
        {
            Mid->SetVectorParameterValue(TEXT("Tone"), L.Skin);
            continue;
        }
        if (Slot == TEXT("shirt") || bSleeve)
        {
            Mid->SetVectorParameterValue(TEXT("Color"), L.Jacket == 1 ? Under : L.JacketColor);
            Mid->SetVectorParameterValue(TEXT("Color2"), L.TrousersColor);
            Mid->SetScalarParameterValue(TEXT("Bib"), L.Jacket == 3 ? 1.f : 0.f);
        }
        else if (Slot == TEXT("vest")) { Mid->SetVectorParameterValue(TEXT("Color"), L.JacketColor); }
        else if (Slot == TEXT("trousers") || bShin) { Mid->SetVectorParameterValue(TEXT("Color"), L.TrousersColor); }
        else if (Slot == TEXT("hands")) { Mid->SetVectorParameterValue(TEXT("Color"), L.Gloves == 2 ? FLinearColor(0.20f, 0.09f, 0.03f) : FLinearColor(0.32f, 0.19f, 0.055f)); }
        Mid->SetVectorParameterValue(TEXT("JSh"), Shoulder);
        Mid->SetVectorParameterValue(TEXT("JEl"), Elbow);
        Mid->SetVectorParameterValue(TEXT("JKn"), Knee);
        Mid->SetVectorParameterValue(TEXT("JFt"), Ankle);
        Mid->SetScalarParameterValue(TEXT("Waist"), Waist);
        Mid->SetScalarParameterValue(TEXT("Dirt"), Dirt);
        Mid->SetScalarParameterValue(TEXT("Wet"), Wet);
    }

    // Grooms: brows, hair and beard, held by the head bone.
    TArray<TPair<FString, bool>, TInlineAllocator<6>> Wanted; // asset name without the part number, is brow
    Wanted.Emplace(PersonWho + TEXT("_Brows"), true);
    Wanted.Emplace(FString::Printf(TEXT("%s_Hair%d"), *PersonWho, FMath::Clamp<int32>(L.Hair, 0, 5)), false);
    if (L.Beard >= 2 && L.Body != 1) { Wanted.Emplace(FString::Printf(TEXT("%s_Beard%d"), *PersonWho, FMath::Min<int32>(L.Beard, 3)), false); }

    TArray<TPair<FString, FName>, TInlineAllocator<2>> Gear; // head gear shaped on this head
    if (L.Helmet != 0) { Gear.Emplace(FString::Printf(TEXT("%s_Gear%d"), *PersonWho, FMath::Min<int32>(L.Helmet, 3)), FName(TEXT("gear"))); }
    // The motocross helmet has its own goggles.
    if (L.Glasses != 0 && L.Helmet != 3) { Gear.Emplace(PersonWho + TEXT("_Glasses"), FName(TEXT("glasses"))); }

    FString Key;
    for (const TPair<FString, bool>& W : Wanted) { Key += W.Key; }
    for (const TPair<FString, FName>& G : Gear) { Key += G.Key; }
    if (Key != GroomKey)
    {
        DestroyGrooms();
        GroomKey = Key;
        const FTransform FromHead = RefBone(HeadMesh, TEXT("head")).Inverse();
        auto Hold = [this, &FromHead](UStaticMesh* Asset, FName Tag)
        {
            UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
            C->SetupAttachment(SkinHead, TEXT("head"));
            C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            C->SetStaticMesh(Asset);
            C->SetRelativeTransform(FromHead);
            C->RegisterComponent();
            if (!Tag.IsNone()) { C->ComponentTags.Add(Tag); }
            Grooms.Add(C);
            if (Asset && Asset->GetName().Contains(TEXT("_Beard"))) { C->ComponentTags.Add(TEXT("beard")); }
        };
        for (const TPair<FString, FName>& G : Gear)
        {
            if (UStaticMesh* Piece = Load<UStaticMesh>(G.Key)) { Hold(Piece, G.Value); }
        }
        for (const TPair<FString, bool>& W : Wanted)
        {
            for (int32 Part = 0; Part < 4; ++Part)
            {
                UStaticMesh* CardMesh = Load<UStaticMesh>(FString::Printf(TEXT("%s_%d"), *W.Key, Part));
                if (!CardMesh) { break; }
                Hold(CardMesh, W.Value ? FName(TEXT("brows")) : NAME_None);
            }
        }
    }
    for (UStaticMeshComponent* C : Grooms)
    {
        if (C->ComponentHasTag(TEXT("gear")))
        {
            if (UMaterialInstanceDynamic* Mid = Dynamic(C, 0))
            {
                Mid->SetVectorParameterValue(TEXT("Color"), L.HelmetColor);
                Mid->SetScalarParameterValue(TEXT("Rough"), L.Helmet == 2 ? 0.85f : 0.3f); // a cap is cloth
            }
        }
        else if (C->ComponentHasTag(TEXT("glasses")))
        {
            if (UMaterialInstanceDynamic* Mid = Dynamic(C, 2))
            {
                Mid->SetVectorParameterValue(TEXT("Color"), L.Glasses == 2 ? FLinearColor(0.018f, 0.016f, 0.014f) : FLinearColor(0.55f, 0.62f, 0.66f));
                Mid->SetScalarParameterValue(TEXT("Opacity"), L.Glasses == 2 ? 0.86f : 0.16f);
            }
        }
        else if (UMaterialInstanceDynamic* Mid = Dynamic(C, 0))
        {
            const bool bBrows = C->ComponentHasTag(TEXT("brows"));
            Mid->SetVectorParameterValue(TEXT("HairColor"), bBrows ? HairColor * 0.45f : HairColor);
            if (bBrows) { Mid->SetScalarParameterValue(TEXT("Density"), 2.8f); }
            // Hair stays below the rim of what is worn; the motocross helmet covers much more.
            const bool bCovered = !bBrows && L.Helmet != 0;
            const float Rim = L.Helmet == 3 ? BrimZ - 7.f : (L.Helmet == 2 ? BrimZ : BrimZ + 0.7f);
            Mid->SetScalarParameterValue(TEXT("ClipZ"), bCovered ? Rim : 100000.f);
            Mid->SetScalarParameterValue(TEXT("ClipK"), bCovered && L.Helmet != 3 ? BrimK : 0.f);
            // A beard ends at the collar.
            Mid->SetScalarParameterValue(TEXT("FloorZ"), C->ComponentHasTag(TEXT("beard")) ? EyeZ - 14.5f : -100000.f);
        }
        C->SetVisibility(!bHeadHidden);
    }
    SkinHead->SetVisibility(!bHeadHidden);
}

UMaterialInterface* UTerraHumanComponent::Body_Material(int32 Slot) const
{
    const USkeletalMesh* BodyMesh = MetaBody ? Cast<USkeletalMesh>(MetaBody->GetSkinnedAsset()) : nullptr;
    return BodyMesh && BodyMesh->GetMaterials().IsValidIndex(Slot) ? BodyMesh->GetMaterials()[Slot].MaterialInterface : nullptr;
}

void UTerraHumanComponent::GrimePerson()
{
    if (!SkinHead || !MetaBody) { return; }
    for (int32 S = 0; S < MetaBody->GetNumMaterials(); ++S)
    {
        if (UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(MetaBody->GetMaterial(S)))
        {
            Mid->SetScalarParameterValue(TEXT("Dirt"), Dirt);
            Mid->SetScalarParameterValue(TEXT("Wet"), Wet);
        }
    }
}

void UTerraHumanComponent::DestroyGrooms()
{
    for (UStaticMeshComponent* C : Grooms) { if (C) { C->DestroyComponent(); } }
    Grooms.Reset();
    GroomKey.Reset();
}

void UTerraHumanComponent::DestroyPerson()
{
    DestroyGrooms();
    if (SkinHead) { SkinHead->DestroyComponent(); SkinHead = nullptr; }
    if (MetaBody && !MetaActor) { MetaBody->DestroyComponent(); }
}

void UTerraHumanComponent::ShowHead()
{
    if (!SkinHead || SkinHead->IsVisible() != bHeadHidden) { return; }
    SkinHead->SetVisibility(!bHeadHidden);
    for (UStaticMeshComponent* C : Grooms) { C->SetVisibility(!bHeadHidden); }
}
