// The driver at the controls: two-bone reach on the skeleton that is really drawn, so that hands and feet land where the machine
// says its levers, wheel and pedals are, whatever the proportions of the person.
#include "TerraHumanComponent.h"

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "ReferenceSkeleton.h"

using namespace TerraHuman;

namespace
{
struct FLimb { const TCHAR *Upper, *Mid, *End, *Tip, *Twist[2]; };
const FLimb Limbs[4] = {
    { TEXT("upperarm_l"), TEXT("lowerarm_l"), TEXT("hand_l"), TEXT("middle_01_l"), { TEXT("lowerarm_twist_02_l"), TEXT("lowerarm_twist_01_l") } },
    { TEXT("upperarm_r"), TEXT("lowerarm_r"), TEXT("hand_r"), TEXT("middle_01_r"), { TEXT("lowerarm_twist_02_r"), TEXT("lowerarm_twist_01_r") } },
    { TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"), TEXT("ball_l"), { nullptr, nullptr } },
    { TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r"), TEXT("ball_r"), { nullptr, nullptr } } };
constexpr double PalmDepth = 3.0, Reach = 0.85; // cm from the bones of the palm to the middle of what it holds; share of the way to the knuckles

FQuat Basis(const FVector& Dir, const FVector& Up) { return FRotationMatrix::MakeFromXZ(Dir, Up).ToQuat(); }
}

const FTransform& UTerraHumanComponent::SeatBone(const TCHAR* Name) const
{
    const USkinnedAsset* Asset = MetaBody ? MetaBody->GetSkinnedAsset() : nullptr;
    if (SeatRefOf.Get() != Asset) { SeatRef.Reset(); SeatRefOf = Asset; }
    if (const FTransform* Known = SeatRef.Find(Name)) { return *Known; }
    FTransform T = FTransform::Identity;
    if (Asset)
    {
        const FReferenceSkeleton& Bones = Asset->GetRefSkeleton();
        for (int32 I = Bones.FindBoneIndex(Name); I != INDEX_NONE; I = Bones.GetParentIndex(I)) { T = T * Bones.GetRefBonePose()[I]; }
    }
    return SeatRef.Add(Name, T);
}

// Reference directions of the end of a limb: along the fingers or toes, out of the palm or up from the foot, and the offset from its joint to what it touches.
static void EndFrame(int32 Limb, const FVector& End, const FVector& Tip, const FVector& Index, const FVector& Pinky, const FVector& Thumb, FVector& Along, FVector& Out, FVector& Offset)
{
    if (Limb >= 2)
    {
        Along = FVector(Tip.X - End.X, Tip.Y - End.Y, 0.0).GetSafeNormal();
        Out = -FVector::UpVector;
        Offset = FVector(0.0, 0.0, -End.Z);
        return;
    }
    Along = (Tip - End).GetSafeNormal();
    Out = FVector::CrossProduct(Index - End, Pinky - End).GetSafeNormal();
    if (FVector::DotProduct(Out, Thumb - End) < 0.0) { Out = -Out; }
    Offset = (Tip - End) * Reach + Out * PalmDepth;
}

void UTerraHumanComponent::HoldControls()
{
    const FTransform& Here = GetComponentTransform();
    const FTransform Drawn = MetaBody->GetComponentTransform();
    auto Dir = [&](const FVector3f& V) { return Drawn.InverseTransformVectorNoScale(Here.TransformVectorNoScale(FVector(V))).GetSafeNormal(); };
    auto Turn = [&](const TCHAR* Bone, const FQuat& Delta) { MetaBody->SetBoneRotationByName(Bone, (Delta * SeatBone(Bone).GetRotation()).Rotator(), EBoneSpaces::ComponentSpace); };
    for (int32 L = 0; L < 4; ++L)
    {
        const FTerraSeatTouch& T = SeatTouch[L];
        const FLimb& B = Limbs[L];
        if (!T.bUsed || MetaBody->GetBoneIndex(B.End) == INDEX_NONE || MetaBody->GetBoneIndex(B.Tip) == INDEX_NONE) { continue; }
        const bool bHand = L < 2;
        const TCHAR* S = (L & 1) == 0 ? TEXT("_l") : TEXT("_r");
        const FVector RefA = SeatBone(B.Upper).GetLocation(), RefB = SeatBone(B.Mid).GetLocation(), RefC = SeatBone(B.End).GetLocation();
        FVector Along, Out, Offset;
        EndFrame(L, RefC, SeatBone(B.Tip).GetLocation(), SeatBone(*(FString(TEXT("index_01")) + S)).GetLocation(), SeatBone(*(FString(TEXT("pinky_01")) + S)).GetLocation(),
                 SeatBone(*(FString(TEXT("thumb_02")) + S)).GetLocation(), Along, Out, Offset);
        FQuat LastThumb = FQuat::Identity;
        const FQuat EndTurn = Basis(Dir(T.Along), Dir(T.Palm)) * Basis(Along, Out).Inverse();
        const FVector Goal = Drawn.InverseTransformPosition(Here.TransformPosition(HipOffset() + FVector(T.Pos) * 100.0)) - EndTurn.RotateVector(Offset);

        const FVector Root = MetaBody->GetBoneLocationByName(B.Upper, EBoneSpaces::ComponentSpace);
        const float Y = (L & 1) == 0 ? -1.f : 1.f;
        const float Splay = bHand ? 0.f : FMath::Clamp((0.12f - FMath::Abs(T.Pos.Y)) / 0.04f, 0.f, 1.f); // feet together: the knees fall apart
        const FVector Pole = Dir(bHand ? FVector3f(-0.35f, Y * 0.45f, -0.80f) : FVector3f(0.7f, Y * FMath::Lerp(0.22f, 0.62f, Splay), 0.6f));
        const FVector BindPole = Dir(FVector3f(bHand ? -1.f : 1.f, 0.f, 0.f)); // elbows point back, knees ahead
        const double A = (RefB - RefA).Size(), C = (RefC - RefB).Size();
        const FVector To = Goal - Root;
        const double D = FMath::Clamp(To.Size(), FMath::Abs(A - C) + 1.0, (A + C) * 0.9995);
        const FVector Axis = To.GetSafeNormal();
        const FVector Side = (Pole - Axis * FVector::DotProduct(Pole, Axis)).GetSafeNormal();
        const double CosA = FMath::Clamp((A * A + D * D - C * C) / (2.0 * A * D), -1.0, 1.0);
        const FVector Joint = Root + (Axis * CosA + Side * FMath::Sqrt(1.0 - CosA * CosA)) * A, End = Root + Axis * D;
        const FVector BindUpper = (RefB - RefA).GetSafeNormal(), BindLower = (RefC - RefB).GetSafeNormal();
        const FQuat Lower = Basis(End - Joint, Side) * Basis(BindLower, BindPole).Inverse();
        Turn(B.Upper, Basis(Joint - Root, Side) * Basis(BindUpper, BindPole).Inverse());
        if (bHand)
        {
            // The roll of the hand is shared along the forearm, as the two bones in it do.
            FQuat Swing, Twist;
            (Lower.Inverse() * EndTurn).ToSwingTwist(BindLower, Swing, Twist);
            const double Roll = FMath::Clamp(FRotator::NormalizeAxis(FMath::RadiansToDegrees(Twist.GetTwistAngle(BindLower))), -110.0, 110.0);
            auto Rolled = [&](double Share) { return Lower * FQuat(BindLower, FMath::DegreesToRadians(Roll * Share)); };
            Turn(B.Mid, Rolled(0.25));
            for (int32 I = 0; I < 2; ++I) { if (MetaBody->GetBoneIndex(B.Twist[I]) != INDEX_NONE) { Turn(B.Twist[I], Rolled(I == 0 ? 0.5 : 0.8)); } }
        }
        else { Turn(B.Mid, Lower); }
        Turn(B.End, EndTurn);
        if (!bHand) { continue; }
        // The thumb closes round the grip from the other side, towards the fingers.
        const FVector Fingers = Dir(T.Along), Palm = Dir(T.Palm), Outer = FVector::CrossProduct(Palm, Fingers) * (Y > 0.f ? 1.0 : -1.0);
        for (int32 K = 1; K <= 2; ++K)
        {
            const FString Name = FString::Printf(TEXT("thumb_0%d%s"), K, S), Next = FString::Printf(TEXT("thumb_0%d%s"), K + 1, S);
            if (MetaBody->GetBoneIndex(*Name) == INDEX_NONE || MetaBody->GetBoneIndex(*Next) == INDEX_NONE) { break; }
            MetaBody->ResetBoneTransformByName(*Name);
            const FTransform Now = MetaBody->GetBoneTransformByName(*Name, EBoneSpaces::ComponentSpace);
            const FVector Points = (MetaBody->GetBoneLocationByName(*Next, EBoneSpaces::ComponentSpace) - Now.GetLocation()).GetSafeNormal();
            const FVector Wish = (K == 1 ? Fingers * 0.6 + Palm * 0.7 + Outer * 0.5 : Fingers + Palm * 0.5).GetSafeNormal();
            const FQuat Bend = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenNormals(Points, Wish), K == 1 ? 0.6 : 0.8);
            MetaBody->SetBoneRotationByName(*Name, (Bend * Now.GetRotation()).Rotator(), EBoneSpaces::ComponentSpace);
        }
    }
}

bool UTerraHumanComponent::HoldPoint(int32 Limb, FVector& Result) const
{
    if (!MetaBody || Limb < 0 || Limb > 3) { return false; }
    const FLimb& B = Limbs[Limb];
    if (MetaBody->GetBoneIndex(B.End) == INDEX_NONE || MetaBody->GetBoneIndex(B.Tip) == INDEX_NONE) { return false; }
    const TCHAR* S = (Limb & 1) == 0 ? TEXT("_l") : TEXT("_r");
    FVector Along, Out, Offset;
    EndFrame(Limb, SeatBone(B.End).GetLocation(), SeatBone(B.Tip).GetLocation(), SeatBone(*(FString(TEXT("index_01")) + S)).GetLocation(), SeatBone(*(FString(TEXT("pinky_01")) + S)).GetLocation(),
             SeatBone(*(FString(TEXT("thumb_02")) + S)).GetLocation(), Along, Out, Offset);
    const FTransform Now = MetaBody->GetBoneTransformByName(B.End, EBoneSpaces::ComponentSpace);
    const FQuat Turned = Now.GetRotation() * SeatBone(B.End).GetRotation().Inverse();
    Result = MetaBody->GetComponentTransform().TransformPosition(Now.GetLocation() + Turned.RotateVector(Offset));
    return true;
}
