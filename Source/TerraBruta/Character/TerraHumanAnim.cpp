// Gait, poses, two-bone IK, hands, breathing, blinking and look-at.
#include "TerraHumanAnim.h"

using namespace TerraHuman;

namespace
{
const FVector3f HumanFwd(1, 0, 0), HumanRight(0, 1, 0), HumanUp(0, 0, 1);

FQuat4f RotX(float A) { return FQuat4f(HumanFwd, A); }
FQuat4f RotY(float A) { return FQuat4f(HumanRight, A); } // positive: up leans forward, hanging limbs swing back
FQuat4f RotZ(float A) { return FQuat4f(HumanUp, A); } // positive: turns right
float Ease(float Value, float Target, float Speed, float Dt) { return Value + (Target - Value) * (1.f - FMath::Exp(-Speed * Dt)); }

struct FRig
{
    const FModel& M;
    FQuat4f Local[BoneCount];
    FTerraPoseResult& Out;

    FRig(const FModel& Model, FTerraPoseResult& Result) : M(Model), Out(Result)
    {
        for (FQuat4f& Q : Local) { Q = FQuat4f::Identity; }
    }
    // Forward kinematics of bones [First, BoneCount); parents come before children.
    void Solve(int32 First, int32 Last)
    {
        for (int32 I = First; I <= Last; ++I)
        {
            const int32 P = M.Bones[I].Parent;
            if (P == INDEX_NONE) { continue; }
            Out.Rot[I] = Out.Rot[P] * Local[I];
            Out.Pos[I] = Out.Pos[P] + Out.Rot[P].RotateVector(M.Bones[I].Pos - M.Bones[P].Pos);
        }
    }
    // Two-bone IK from Upper through Mid to End; Pole is where the middle joint points.
    void Reach(int32 Upper, int32 Mid, int32 End, const FVector3f& Target, const FVector3f& Pole, const FVector3f& BindPole)
    {
        const FVector3f Root = Out.Pos[Upper];
        const FVector3f BindA = M.Bones[Mid].Pos - M.Bones[Upper].Pos, BindB = M.Bones[End].Pos - M.Bones[Mid].Pos;
        const float A = BindA.Size(), B = BindB.Size();
        const FVector3f To = Target - Root;
        const float D = FMath::Clamp(To.Size(), FMath::Abs(A - B) + 0.01f, (A + B) * 0.999f);
        const FVector3f Axis = To.GetSafeNormal(1e-6f, -HumanUp);
        const FVector3f Side = (Pole - Axis * FVector3f::DotProduct(Pole, Axis)).GetSafeNormal(1e-6f, HumanFwd);
        const float CosA = FMath::Clamp((A * A + D * D - B * B) / (2.f * A * D), -1.f, 1.f);
        const FVector3f Joint = Root + (Axis * CosA + Side * FMath::Sqrt(1.f - CosA * CosA)) * A;
        const FVector3f EndPos = Root + Axis * D;
        auto Basis = [](const FVector3f& Dir, const FVector3f& Up) { return FRotationMatrix44f::MakeFromXZ(Dir, Up).ToQuat(); };
        const FVector3f DirA = (Joint - Root).GetSafeNormal(), DirB = (EndPos - Joint).GetSafeNormal();
        Out.Rot[Upper] = Basis(DirA, Side) * Basis(BindA.GetSafeNormal(), BindPole).Inverse();
        Out.Rot[Mid] = Basis(DirB, Side) * Basis(BindB.GetSafeNormal(), BindPole).Inverse();
        Out.Pos[Mid] = Joint;
        Out.Pos[End] = EndPos;
        Out.Rot[End] = Out.Rot[Mid];
    }
};
} // namespace

void FTerraHumanAnimator::Evaluate(const FModel& Model, const FTerraAnimInput& In, float Dt, FTerraPoseResult& Out)
{
    Dt = FMath::Clamp(Dt, 0.f, 0.1f);
    Time += Dt;
    const float S = Model.Scale;
    const float Speed = In.LocalVel.Size();
    const bool bSeated = In.Pose == ETerraPose::Seated;
    const bool bGround = In.Pose == ETerraPose::Ground;

    Move = Ease(Move, bGround ? FMath::Clamp(Speed / 0.9f, 0.f, 1.f) : 0.f, 9.f, Dt);
    Run = Ease(Run, FMath::Clamp((Speed - 1.8f) / 2.4f, 0.f, 1.f), 7.f, Dt);
    Crouch = Ease(Crouch, In.bCrouch && bGround ? 1.f : 0.f, 9.f, Dt);
    Air = Ease(Air, In.Pose == ETerraPose::Air ? 1.f : 0.f, 8.f, Dt);
    Slide = Ease(Slide, In.Pose == ETerraPose::Slide ? 1.f : 0.f, 8.f, Dt);
    Swim = Ease(Swim, In.Pose == ETerraPose::Swim ? 1.f : 0.f, 5.f, Dt);
    Climb = Ease(Climb, In.Pose == ETerraPose::Climb ? 1.f : 0.f, 8.f, Dt);
    if (In.LandSeverity >= 0.f) { Dip = FMath::Max(Dip, 0.25f + In.LandSeverity); }
    Dip = Ease(Dip, 0.f, 3.5f, Dt);
    if (Speed > 0.2f) { Dir = FMath::Lerp(Dir, In.LocalVel / Speed, FMath::Min(1.f, Dt * 10.f)).GetSafeNormal(); }

    const float Stride = FMath::Lerp(1.35f, 2.7f, Run) * S * (1.f - 0.35f * Crouch);
    const float Duty = FMath::Lerp(0.62f, 0.38f, Run);
    if (Speed > 0.05f) { Phase = FMath::Frac(Phase + Dt * FMath::Min(Speed, 7.f) / Stride); }
    else { Phase = FMath::Frac(Phase); }
    if (In.Pose == ETerraPose::Climb) { Phase = FMath::Frac(Phase + Dt * 0.9f); }
    if (In.Pose == ETerraPose::Swim) { Phase = FMath::Frac(Phase + Dt * (0.35f + 0.5f * FMath::Min(Speed, 1.5f))); }

    FRig R(Model, Out);
    const float Wave = 2.f * UE_PI * Phase;
    const float Breath = FMath::Sin(Time * (1.6f + 2.5f * Run * Move));

    // ---- pelvis and spine ----
    FVector3f PelvisPos = Model.Bones[Pelvis].Pos;
    float Lean = Move * (0.05f + 0.18f * Run) + In.SlopePitch * 0.35f * Move;
    Lean += Crouch * 0.42f - Slide * 0.38f + Climb * 0.55f + Dip * 0.35f + In.ClimbLean;
    const float LowGround = FMath::Min3(In.FootGround[0], In.FootGround[1], 0.f);
    const float Bob = Move * (FMath::Lerp(0.018f, 0.045f, Run) * FMath::Cos(2.f * Wave) - 0.015f - 0.03f * Run);
    PelvisPos.Z += (Bob + FMath::Max(LowGround, -0.35f) - 0.40f * Crouch - 0.22f * FMath::Min(Dip, 1.f) - 0.10f * Slide - 0.14f * Climb) * S;
    PelvisPos.X -= (0.10f * Crouch + 0.05f * Dip) * S;
    float PelvisPitch = Lean * 0.35f;
    float PelvisRoll = Move * 0.035f * FMath::Sin(Wave);
    float Twist = Move * (0.06f + 0.07f * Run) * FMath::Sin(Wave);
    if (bSeated) { PelvisPitch = In.SeatLean * 0.6f; Lean = In.SeatLean; PelvisPos = Model.Bones[Pelvis].Pos; PelvisRoll = Twist = 0.f; }
    if (Swim > 0.01f)
    {
        // Lie almost flat near the surface (the capsule keeps the feet 1.42 m under).
        PelvisPitch = FMath::Lerp(PelvisPitch, 1.25f, Swim);
        Lean = FMath::Lerp(Lean, 1.25f, Swim); // the spine stays in line with the hips
        PelvisPos = FMath::Lerp(PelvisPos, FVector3f(-0.25f, 0.f, 1.22f) * S, Swim);
    }
    if (In.Pose == ETerraPose::Mantle)
    {
        const float U = In.Mantle;
        Lean = 0.65f * FMath::Sin(UE_PI * FMath::Clamp(U, 0.f, 1.f));
        PelvisPitch = Lean * 0.4f;
    }
    Out.Rot[Pelvis] = RotZ(Twist) * RotX(PelvisRoll) * RotY(PelvisPitch);
    Out.Pos[Pelvis] = PelvisPos;
    R.Local[Spine] = RotY((Lean - PelvisPitch) * 0.5f) * RotZ(-Twist);
    R.Local[Chest] = RotY((Lean - PelvisPitch) * 0.5f + 0.012f * Breath * (1.f - Swim)) * RotZ(-Twist) * RotX(-PelvisRoll);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const float Y = Side == 0 ? -1.f : 1.f;
        R.Local[ClavL + Side * ArmStride] = RotX(Y * 0.018f * Breath);
    }

    // ---- head: look-at, limited, shared between neck and head ----
    const FVector3f Look = In.LookDir.GetSafeNormal(1e-6f, HumanFwd);
    float Yaw = FMath::Atan2(Look.Y, Look.X);
    if (FMath::Abs(Yaw) > 2.2f) { Yaw = 0.f; } // looking backwards: face forward
    HeadYaw = Ease(HeadYaw, FMath::Clamp(Yaw, -1.15f, 1.15f), 7.f, Dt);
    HeadPitch = Ease(HeadPitch, FMath::Clamp(FMath::Asin(FMath::Clamp(Look.Z, -1.f, 1.f)), -0.7f, 0.6f), 7.f, Dt);
    const float Counter = -(Lean * 0.75f + 0.9f * Swim);
    R.Local[Neck] = RotZ(HeadYaw * 0.4f) * RotY(-HeadPitch * 0.4f + Counter * 0.5f);
    R.Local[Head] = RotZ(HeadYaw * 0.6f) * RotY(-HeadPitch * 0.6f + Counter * 0.5f);
    R.Solve(Spine, Head);
    R.Solve(ClavL, ClavL);
    R.Solve(UpperArmL, UpperArmL);
    R.Solve(ClavR, ClavR);
    R.Solve(UpperArmR, UpperArmR);

    // ---- arms ----
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 O = Side * ArmStride;
        const float Y = Side == 0 ? -1.f : 1.f;
        const float Swing = FMath::Sin(Wave + (Side == 0 ? 0.f : UE_PI));
        // From the A pose down to the sides, then swing opposite to the leg.
        float Abduct = -Y * (0.40f - 0.10f * Run * Move) + Y * (0.95f * Air + 0.75f * Slide);
        float Forward = -Swing * Move * FMath::Lerp(0.34f, 0.75f, Run) + 0.02f + 0.5f * Air + 0.15f * Crouch;
        float Elbow = 0.18f + Move * (0.15f + 1.2f * Run) + Move * FMath::Max(0.f, Swing) * 0.3f + 0.6f * Crouch + 0.4f * Air;
        R.Local[UpperArmL + O] = RotY(-Forward) * RotX(Abduct);
        R.Local[ForeArmL + O] = RotY(-Elbow);
        R.Local[HandL + O] = FQuat4f::Identity;
        if (Swim > 0.01f)
        {
            // Front crawl: full circles, half a cycle apart.
            const float A = Wave + (Side == 0 ? 0.f : UE_PI);
            R.Local[UpperArmL + O] = FQuat4f::Slerp(R.Local[UpperArmL + O], RotY(-A) * RotX(-Y * 0.15f), Swim);
            R.Local[ForeArmL + O] = FQuat4f::Slerp(R.Local[ForeArmL + O], RotY(-0.35f - 0.35f * FMath::Max(0.f, FMath::Sin(A))), Swim);
        }
        R.Solve(UpperArmL + O, HandL + O);

        bool bReach = false;
        FVector3f Target = FVector3f::ZeroVector, Pole(-0.6f, Y * 0.7f, -0.3f);
        if (bSeated && (In.SeatHands[Side].bUsed || In.Pose != ETerraPose::Ground)) // climbing, a hand without a hold just hangs
        {
            const FTerraSeatTouch& T = In.SeatHands[Side];
            Target = PelvisPos + (T.bUsed ? T.Pos - T.Along * (0.075f * S) - T.Palm * (0.028f * S) : In.SeatHand * FVector3f(1.f, Y, 1.f) * S);
            Pole = FMath::Lerp(FVector3f(-0.35f, Y * 0.55f, -0.75f), FVector3f(-0.30f, Y * 0.95f, 0.30f), In.SeatElbows); // low and a little out
            bReach = true;
        }
        else if (In.Pose == ETerraPose::Mantle)
        {
            const float Risen = In.MantleHeight * FMath::SmoothStep(0.f, 1.f, FMath::Min(In.Mantle / 0.7f, 1.f));
            const float Over = FMath::SmoothStep(0.f, 1.f, (In.Mantle - 0.45f) / 0.55f);
            Target = FVector3f(FMath::Lerp(0.38f, 0.14f, Over), Y * 0.24f, FMath::Clamp(In.MantleHeight - Risen + 0.03f, 0.f, 2.2f));
            Target = FMath::Lerp(Target, FVector3f(0.05f, Y * 0.28f, 0.95f) * S, FMath::SmoothStep(0.f, 1.f, (In.Mantle - 0.8f) / 0.2f));
            bReach = true;
        }
        else if (Climb > 0.5f)
        {
            Target = FVector3f(0.46f, Y * 0.24f, 1.18f + 0.22f * Swing) * S;
            bReach = true;
        }
        if (bReach) { R.Reach(UpperArmL + O, ForeArmL + O, HandL + O, Target, Pole, -HumanFwd); }

        // Fingers: relaxed, curled around controls and ledges, open when falling.
        const FVector3f Along = (Model.Bones[Fing1L + O].Pos - Model.Bones[HandL + O].Pos).GetSafeNormal();
        const FVector3f Palm = FVector3f::CrossProduct(Along, HumanFwd).GetSafeNormal() * (Y > 0.f ? 1.f : -1.f);
        const FVector3f PalmIn = (Palm.Y * Y > 0.f) ? -Palm : Palm;
        const FVector3f Curl = FVector3f::CrossProduct(Along, PalmIn).GetSafeNormal(1e-6f, HumanFwd);
        const float Grip = bSeated ? 1.15f : (In.Pose == ETerraPose::Mantle || Climb > 0.5f ? 0.8f : 0.22f + 0.5f * Run * Move - 0.15f * Air);
        if (bSeated && In.SeatHands[Side].bUsed)
        {
            const FTerraSeatTouch& T = In.SeatHands[Side];
            Out.Rot[HandL + O] = FRotationMatrix44f::MakeFromXZ(T.Along, T.Palm).ToQuat() * FRotationMatrix44f::MakeFromXZ(Along, PalmIn).ToQuat().Inverse();
        }
        R.Local[Fing1L + O] = FQuat4f(Curl, Grip);
        R.Local[Fing2L + O] = FQuat4f(Curl, Grip * 1.1f);
        R.Local[ThumbL + O] = FQuat4f(Curl, Grip * 0.35f);
        R.Solve(Fing1L + O, ThumbL + O);
    }

    // ---- legs ----
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 O = Side * LegStride;
        const float Y = Side == 0 ? -1.f : 1.f;
        R.Solve(ThighL + O, FootL + O);
        const FVector3f BindFoot = Model.Bones[FootL + O].Pos;
        const float Ph = FMath::Frac(Phase + 0.5f * Side);
        float Along, Lift = 0.f, Pitch = 0.f;
        if (Ph < Duty)
        {
            const float U = Ph / Duty;
            Along = (0.5f - U) * Duty * Stride;
            Pitch = FMath::Max(0.f, U - 0.7f) * 1.5f - FMath::Max(0.f, 0.15f - U) * 1.6f; // toe off, heel strike
        }
        else
        {
            const float U = (Ph - Duty) / (1.f - Duty);
            Along = (-0.5f + U * U * (3.f - 2.f * U)) * Duty * Stride;
            Lift = FMath::Sin(UE_PI * U) * FMath::Lerp(0.09f, 0.32f, Run) * S;
            Pitch = FMath::Lerp(0.55f, -0.25f, U);
        }
        FVector3f Target = BindFoot;
        Target.X += Dir.X * Along * Move - 0.02f * Crouch + Y * 0.10f * Crouch;
        Target.Y += Dir.Y * Along * Move * 0.7f + Y * 0.03f * Crouch;
        Target.Z += Lift * Move + In.FootGround[Side];
        FQuat4f FootRot = FQuat4f::FindBetweenNormals(HumanUp, In.FootNormal[Side].GetSafeNormal(1e-6f, HumanUp)) * RotY(Pitch * Move);
        FVector3f Pole(1.f, Y * 0.12f, 0.f);

        if (Air > 0.01f)
        {
            const FVector3f Tuck = BindFoot + FVector3f(Side == 0 ? 0.14f : -0.12f, 0.f, Side == 0 ? 0.30f : 0.15f) * S;
            Target = FMath::Lerp(Target, Tuck, Air);
        }
        if (Slide > 0.01f) { Target = FMath::Lerp(Target, BindFoot + FVector3f(Side == 0 ? 0.38f : 0.12f, Y * 0.08f, In.FootGround[Side]) * S, Slide); }
        if (Climb > 0.5f) { Target = BindFoot + FVector3f(0.22f, Y * 0.08f, 0.12f - 0.14f * FMath::Sin(Wave + (Side == 0 ? 0.f : UE_PI))) * S; }
        if (In.Pose == ETerraPose::Mantle)
        {
            const float K = FMath::Sin(UE_PI * FMath::Clamp(In.Mantle * 1.25f - 0.25f * Side, 0.f, 1.f));
            Target = BindFoot + FVector3f(0.20f * K, 0.f, 0.48f * K) * S;
        }
        if (bSeated)
        {
            const FTerraSeatTouch& T = In.SeatFeet[Side];
            Target = PelvisPos + (T.bUsed ? T.Pos - T.Palm * BindFoot.Z : In.SeatFoot * FVector3f(1.f, Y, 1.f) * S);
            FootRot = T.bUsed ? FRotationMatrix44f::MakeFromXZ(T.Along, -T.Palm).ToQuat() : FQuat4f::Identity;
            Pole = In.Pose == ETerraPose::Ground ? FVector3f(0.6f, Y * 0.55f, 0.5f) : FVector3f(0.7f, Y * 0.25f, 0.6f); // on steps the knees turn out
        }
        if (Swim > 0.01f)
        {
            const float Kick = FMath::Sin(Wave * 3.f + (Side == 0 ? 0.f : UE_PI));
            const FVector3f Hip = Out.Pos[ThighL + O];
            const FVector3f Stroke = Hip + FVector3f(-0.82f, Y * 0.04f, -0.24f + 0.14f * Kick) * S;
            Target = FMath::Lerp(Target, Stroke, Swim);
            FootRot = FQuat4f::Slerp(FootRot, RotY(1.9f), Swim);
            Pole = FMath::Lerp(Pole, FVector3f(0.f, 0.f, -1.f), Swim);
        }
        R.Reach(ThighL + O, ShinL + O, FootL + O, Target, Pole, HumanFwd);
        Out.Rot[FootL + O] = FootRot;
    }

    // ---- eyes and blinking ----
    NextBlink -= Dt;
    if (NextBlink <= 0.f) { Blink = 0.16f; NextBlink = FMath::FRandRange(2.f, 5.5f); }
    Blink = FMath::Max(0.f, Blink - Dt);
    const float Lid = ForcedLid >= 0.f ? ForcedLid : Blink > 0.f ? FMath::Sin(UE_PI * Blink / 0.16f) : 0.f;
    NextSaccade -= Dt;
    if (NextSaccade <= 0.f) { Saccade = FMath::FRandRange(-0.18f, 0.18f); NextSaccade = FMath::FRandRange(0.4f, 2.2f); }
    const float EyeYaw = FMath::Clamp(Yaw - HeadYaw + Saccade, -0.45f, 0.45f);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        R.Local[EyeL + Side] = RotZ(EyeYaw);
        R.Local[LidL + Side] = RotY(0.95f * Lid); // the angle the lid mesh was built with
    }
    R.Solve(EyeL, LidR);
}
