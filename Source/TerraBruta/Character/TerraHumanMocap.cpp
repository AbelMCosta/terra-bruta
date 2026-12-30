// Captured tracks on our skeleton.
#include "TerraHumanMocap.h"

using namespace TerraHuman;

namespace
{
#if TERRA_HAS_MOCAP
#include "TerraHumanMocapData.inl"
#else
#include "TerraHumanMocapEmpty.inl"
#endif

constexpr int32 TrackBones = 19; // EBone order up to FootR, fingers skipped
const EBone TrackBone[TrackBones] = { Pelvis, Spine, Chest, Neck, Head, ClavL, UpperArmL, ForeArmL, HandL,
                                      ClavR, UpperArmR, ForeArmR, HandR, ThighL, ShinL, FootL, ThighR, ShinR, FootR };
constexpr int32 ClipIdle = 0, ClipWalk = 1, ClipJog = 9, ClipJump = 17, ClipFall = 18, ClipLand = 19;
const FVector3f Up(0, 0, 1), Fwd(1, 0, 0), Right(0, 1, 0);

FQuat4f RotY(float A) { return FQuat4f(Right, A); }
FQuat4f RotX(float A) { return FQuat4f(Fwd, A); }
FQuat4f RotZ(float A) { return FQuat4f(Up, A); }
float Ease(float Value, float Target, float Speed, float Dt) { return Value + (Target - Value) * (1.f - FMath::Exp(-Speed * Dt)); }

struct FSample
{
    FQuat4f Rot[TrackBones];
    FVector3f Pelvis; // offset from the reference pose, mannequin metres
    FVector3f Foot[2]; // mannequin metres, z above the reference ankle
    float Contact[2];
};

void Read(int32 Clip, float Cycle, FSample& S) // Cycle: 0..1 over the whole clip
{
    const FMocapClip& C = MocapClips[Clip];
    const bool bLoop = Clip <= 16 || Clip == ClipFall;
    const float F = bLoop ? FMath::Frac(Cycle) * C.Count : FMath::Clamp(Cycle, 0.f, 1.f) * (C.Count - 1);
    const int32 A = FMath::Min(int32(F), C.Count - 1), B = bLoop ? (A + 1) % C.Count : FMath::Min(A + 1, C.Count - 1);
    const float T = F - A;
    const int16 *Fa = MocapFrames[C.First + A], *Fb = MocapFrames[C.First + B];
    for (int32 I = 0; I < TrackBones; ++I)
    {
        const FQuat4f Qa(Fa[I * 4], Fa[I * 4 + 1], Fa[I * 4 + 2], Fa[I * 4 + 3]);
        const FQuat4f Qb(Fb[I * 4], Fb[I * 4 + 1], Fb[I * 4 + 2], Fb[I * 4 + 3]);
        S.Rot[I] = FQuat4f::FastLerp(Qa * (1.f / 32767.f), Qb * (1.f / 32767.f), T).GetNormalized();
    }
    auto V = [&](int32 At) { return FMath::Lerp(FVector3f(Fa[At], Fa[At + 1], Fa[At + 2]), FVector3f(Fb[At], Fb[At + 1], Fb[At + 2]), T) * 0.0001f; };
    S.Pelvis = V(76) - MocapPelvisRef;
    for (int32 K = 0; K < 2; ++K)
    {
        S.Foot[K] = V(79 + 3 * K);
        S.Foot[K].Z -= MocapFootRef[K].Z;
        S.Contact[K] = FMath::Lerp(float((Fa[85] >> K) & 1), float((Fb[85] >> K) & 1), T);
    }
}

void Blend(FSample& A, const FSample& B, float T)
{
    if (T <= 0.f) { return; }
    if (T >= 1.f) { A = B; return; }
    for (int32 I = 0; I < TrackBones; ++I) { A.Rot[I] = FQuat4f::Slerp(A.Rot[I], B.Rot[I], T); }
    A.Pelvis = FMath::Lerp(A.Pelvis, B.Pelvis, T);
    for (int32 K = 0; K < 2; ++K)
    {
        A.Foot[K] = FMath::Lerp(A.Foot[K], B.Foot[K], T);
        A.Contact[K] = FMath::Lerp(A.Contact[K], B.Contact[K], T);
    }
}

// The walk or jog of one side (0 forwards, 1 right, 2 backwards, 3 left) at a gait phase.
void Gait(int32 Base, float Phase, float Jog, FSample& S)
{
    auto One = [&](int32 First, FSample& Out)
    {
        const FMocapClip& C = MocapClips[First + 2 * Base];
        Read(First + 2 * Base, (Phase + C.Offset) / C.Cycles, Out);
    };
    if (Jog >= 1.f) { One(ClipJog, S); return; }
    One(ClipWalk, S);
    if (Jog > 0.f)
    {
        FSample J;
        One(ClipJog, J);
        Blend(S, J, Jog);
    }
}

// Turns the reference direction of a limb of theirs to point along Want.
void Point(FSample& S, int32 I, const FVector3f& Want) { S.Rot[I] = FQuat4f::FindBetweenNormals(MocapBoneDir[I], Want.GetSafeNormal()); }

// Arms hanging easily, elbows a little bent. Out spreads them, Forward and Bend bring the hands ahead.
void Arms(FSample& S, float Out, float Forward, float Bend)
{
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const float Y = Side == 0 ? -1.f : 1.f;
        const int32 I = 6 + 4 * Side;
        Point(S, I, FVector3f(Forward - 0.02f, Y * Out, -1.f));
        Point(S, I + 1, FVector3f(Forward + Bend, Y * (Out - 0.09f), -1.f));
        Point(S, I + 2, FVector3f(Forward + Bend, Y * (Out - 0.13f), -1.f));
    }
}

// Standing at ease: trunk upright (the capture's own breathing, damped), legs straight, feet about hip width.
void Stand(const FModel& M, float K, FSample& S)
{
    for (int32 I = 0; I < TrackBones; ++I) { S.Rot[I] = I < 6 || I == 9 ? FQuat4f::Slerp(FQuat4f::Identity, S.Rot[I], 0.3f) : FQuat4f::Identity; }
    Arms(S, 0.17f, 0.f, 0.13f);
    S.Pelvis = FVector3f(0.f, 0.f, -0.006f);
    for (int32 I = 0; I < 2; ++I)
    {
        const float Y = I == 0 ? -1.f : 1.f;
        const float Hip = FMath::Abs(M.Bones[ThighL + I * LegStride].Pos.Y);
        S.Foot[I] = FVector3f(M.Bones[FootL + I * LegStride].Pos.X / K, Y * FMath::Max(Hip * 1.08f, 0.095f) / K, 0.f);
        S.Contact[I] = 1.f;
        // Toes turned out a touch, as people stand.
        S.Rot[I == 0 ? 15 : 18] = FQuat4f(FVector3f(0, 0, 1), Y * 0.09f);
    }
}

// Two-bone IK: joint positions and rotations, the knee towards Pole.
void Leg(const FModel& M, int32 Upper, const FVector3f& Target, const FVector3f& Pole, FTerraPoseResult& Out)
{
    const int32 Mid = Upper + 1, End = Upper + 2;
    const FVector3f BindA = M.Bones[Mid].Pos - M.Bones[Upper].Pos, BindB = M.Bones[End].Pos - M.Bones[Mid].Pos;
    const float A = BindA.Size(), B = BindB.Size();
    const FVector3f Root = Out.Pos[Upper], To = Target - Root;
    const float D = FMath::Clamp(To.Size(), FMath::Abs(A - B) + 0.01f, (A + B) * 0.999f);
    const FVector3f Axis = To.GetSafeNormal(1e-6f, -Up);
    const FVector3f Side = (Pole - Axis * FVector3f::DotProduct(Pole, Axis)).GetSafeNormal(1e-6f, Fwd);
    const float CosA = FMath::Clamp((A * A + D * D - B * B) / (2.f * A * D), -1.f, 1.f);
    const FVector3f Joint = Root + (Axis * CosA + Side * FMath::Sqrt(1.f - CosA * CosA)) * A;
    const FVector3f EndPos = Root + Axis * D;
    Out.Pos[Mid] = Joint;
    Out.Pos[End] = EndPos;
    // Keep the twist the clip had: swing each segment from where it pointed to where it must.
    Out.Rot[Upper] = FQuat4f::FindBetweenVectors(Out.Rot[Upper].RotateVector(BindA), Joint - Root) * Out.Rot[Upper];
    Out.Rot[Mid] = FQuat4f::FindBetweenVectors(Out.Rot[Mid].RotateVector(BindB), EndPos - Joint) * Out.Rot[Mid];
}
} // namespace

void FTerraHumanMocap::Apply(const FModel& Model, const FTerraAnimInput& In, float Dt, const FTransform& Component,
                             const FTerraGroundFn& Ground, bool bFirstPerson, FTerraPoseResult& Out)
{
    Dt = FMath::Clamp(Dt, 0.f, 0.1f);
    Time += Dt;
    const bool bAir = In.Pose == ETerraPose::Air, bOnGround = In.Pose == ETerraPose::Ground && !In.bCrouch;
    const FVector Location = Component.GetLocation();
    const bool bJumpedFar = FVector::DistSquared(Location, LastLocation) > FMath::Square(120.0);
    LastLocation = Location;
    Weight = In.Pose == ETerraPose::Seated || bJumpedFar ? (bOnGround ? 1.f : 0.f) : Ease(Weight, bOnGround || bAir ? 1.f : 0.f, 10.f, Dt);
    if (bJumpedFar || Weight < 0.5f)
    {
        Feet[0] = Feet[1] = FFoot();
        bPlanted[0] = bPlanted[1] = false;
    }
    if (Weight < 0.01f) { return; }

    const float K = Model.Bones[Pelvis].Pos.Z / MocapHipHeight; // our legs to theirs

    // ---- speed, direction, gait ----
    const float Now = bOnGround || bAir ? In.LocalVel.Size() : 0.f; // kept in the air, so that a runner lands running
    Speed = Ease(Speed, Now, 12.f, Dt);
    Moving = Ease(Moving, FMath::Clamp((Now - 0.08f) / 0.55f, 0.f, 1.f), 9.f, Dt);
    if (Now > 0.15f)
    {
        const float Want = FMath::Atan2(In.LocalVel.Y, In.LocalVel.X);
        DirAngle = FMath::UnwindRadians(DirAngle + FMath::FindDeltaAngleRadians(DirAngle, Want) * (1.f - FMath::Exp(-14.f * Dt)));
    }
    if (FMath::Abs(FMath::FindDeltaAngleRadians(Base * UE_HALF_PI, DirAngle)) > 0.9f)
    {
        PrevBase = Base;
        Base = (FMath::RoundToInt(DirAngle / UE_HALF_PI) % 4 + 4) % 4;
        BaseBlend = 0.f;
    }
    BaseBlend = FMath::Min(1.f, BaseBlend + Dt / 0.22f);
    const float Warp = FMath::Clamp(FMath::FindDeltaAngleRadians(Base * UE_HALF_PI, DirAngle), -0.9f, 0.9f);

    const float Jog = FMath::SmoothStep(2.0f, 3.8f, Speed);
    const FMocapClip &Cw = MocapClips[ClipWalk + 2 * Base], &Cj = MocapClips[ClipJog + 2 * Base];
    const float Natural = FMath::Lerp(Cw.Speed, Cj.Speed, Jog) * K;
    const float Cycle = FMath::Lerp(Cw.Speed * Cw.Duration / Cw.Cycles, Cj.Speed * Cj.Duration / Cj.Cycles, Jog) * K;
    // Slower than the capture: shorter steps and a slower beat, both by the same amount.
    const float Stride = FMath::Clamp(FMath::Sqrt(Speed / Natural), 0.45f, 1.1f);
    if (Speed > 0.05f && !bAir) { Phase = FMath::Fmod(Phase + Dt * Speed / (Cycle * Stride), 6.f); }

    FSample S;
    const float IdleCycle = Time / MocapClips[ClipIdle].Duration;
    Read(ClipIdle, IdleCycle, S);
    Stand(Model, K, S);
    if (Moving > 0.001f)
    {
        FSample G;
        Gait(Base, Phase, Jog, G);
        if (BaseBlend < 1.f)
        {
            FSample P;
            Gait(PrevBase, Phase, Jog, P);
            Blend(G, P, 1.f - BaseBlend);
        }
        const FVector3f Way(FMath::Cos(Base * UE_HALF_PI), FMath::Sin(Base * UE_HALF_PI), 0.f);
        for (int32 I = 0; I < 2; ++I)
        {
            // Stride length along the way of travel, then turned towards the real direction.
            FVector3f& F = G.Foot[I];
            F -= Way * (FVector3f::DotProduct(F, Way) * (1.f - Stride));
            F.Z *= FMath::Lerp(0.5f, FMath::Lerp(1.f, Stride, 0.6f), Jog); // a walk barely lifts the rear foot
            F.Z += In.Sink * 0.9f * FMath::Clamp(F.Z / 0.05f, 0.f, 1.f); // lift the boots out of the mud
            F = RotZ(Warp).RotateVector(F);
        }
        const FQuat4f Hips = RotZ(Warp * 0.55f);
        G.Rot[0] = Hips * G.Rot[0];
        for (int32 I = 13; I < TrackBones; ++I) { G.Rot[I] = RotZ(Warp) * G.Rot[I]; }
        Blend(S, G, Moving);
    }

    // ---- jump, fall, land ----
    // Wind-up: down with the arms back, then up on the toes with the arms swinging forward. In the air the knees come up to the
    // top and the legs reach for the ground on the way down; it is met with bent knees. Nothing jumps from one frame to the next.
    const float Down = bOnGround ? FMath::SmoothStep(0.f, 0.5f, In.Gather) * (1.f - FMath::SmoothStep(0.55f, 1.f, In.Gather)) * (1.f - 0.65f * Moving) : 0.f; // a runner hardly dips
    const float Drive = bOnGround ? FMath::SmoothStep(0.6f, 1.f, In.Gather) : 0.f;
    if (bAir)
    {
        if (!bWasAir)
        {
            AirTime = 0.f;
            bJumped = In.VerticalSpeed > 0.8f;
            Leap = FMath::SmoothStep(1.2f, 3.5f, Now) * FMath::Max(0.f, In.LocalVel.X) / FMath::Max(Now, 0.1f);
            Lead = S.Foot[0].X > S.Foot[1].X ? 0 : 1;
        }
        AirTime += Dt;
    }
    if (In.LandSeverity >= 0.f) { LandTime = 0.f; LandWeight = FMath::Clamp(0.75f + In.LandSeverity, 0.f, 1.3f); }
    LandTime += Dt;
    // Down quickly, up slowly.
    const float Landed = bOnGround ? LandWeight * FMath::SmoothStep(0.f, 0.10f, LandTime) * (1.f - FMath::SmoothStep(0.14f, 0.62f, LandTime)) * (1.f - 0.55f * Moving) : 0.f;
    Squat = Ease(Squat, FMath::Max(Landed, Down), 32.f, Dt);
    const float Rising = FMath::SmoothStep(-1.2f, 1.6f, In.VerticalSpeed), Falling = FMath::SmoothStep(0.4f, 3.f, -In.VerticalSpeed);
    // A short drop off a rut keeps walking.
    const float InAir = !bAir ? 0.f : bJumped ? FMath::SmoothStep(0.f, 0.10f, AirTime) : FMath::SmoothStep(0.12f, 0.35f, AirTime);
    if (InAir > 0.f)
    {
        FSample J = S;
        Stand(Model, K, J);
        const float Tuck = FMath::SmoothStep(0.f, 0.24f, AirTime) * (1.f - 0.85f * Falling);
        for (int32 I = 0; I < 2; ++I)
        {
            const float First = I == Lead ? 1.f : 0.f;
            // From standing both knees rise, one a little before the other. At a run one leg goes ahead and the other trails.
            const FVector3f Both(0.02f + 0.05f * First, 0.f, 0.13f + 0.05f * First);
            const FVector3f Apart = I == Lead ? FVector3f(0.30f, 0.f, 0.20f) : FVector3f(-0.30f, 0.f, 0.17f);
            J.Foot[I] += FMath::Lerp(Both, Apart, Leap) * Tuck;
            // Coming down the feet reach a little ahead, the first one more.
            J.Foot[I].X += Falling * FMath::Lerp(0.05f, I == Lead ? 0.22f : -0.12f, Leap);
            // Toes still point down from the push, then come up to meet the ground.
            const float Push = 1.f - FMath::SmoothStep(0.05f, 0.30f, AirTime);
            const float Point_ = 0.55f * Push * (bJumped ? 1.f : 0.f) + Tuck * FMath::Lerp(0.22f, I == Lead ? -0.05f : 0.85f, Leap) - 0.12f * Falling;
            J.Rot[I == 0 ? 15 : 18] = RotY(Point_) * J.Rot[I == 0 ? 15 : 18];
            J.Contact[I] = 0.f;
        }
        J.Pelvis = FVector3f::ZeroVector;
        Blend(S, J, InAir);
    }
    else if (Drive > 0.f)
    {
        for (int32 I = 0; I < 2; ++I)
        {
            S.Foot[I].Z += 0.07f * Drive * (1.f - Moving);
            S.Rot[I == 0 ? 15 : 18] = RotY(0.5f * Drive * (1.f - Moving)) * S.Rot[I == 0 ? 15 : 18];
        }
    }
    Touch = bAir ? InAir : Touch * FMath::Exp(-13.f * Dt);
    for (int32 I = 0; I < 2; ++I)
    {
        FQuat4f& Turn = S.Rot[I == 0 ? 15 : 18];
        if (bAir) { AirFoot[I] = S.Foot[I]; AirTurn[I] = Turn; }
        else if (Touch > 0.01f && Moving > 0.2f)
        {
            S.Foot[I] = FMath::Lerp(S.Foot[I], AirFoot[I], Touch);
            Turn = FQuat4f::Slerp(Turn, AirTurn[I], Touch);
        }
    }
    bWasAir = bAir;
    {
        // Angles of the upper arm from hanging, forwards; the elbow adds its own.
        const float Wound = Down * (1.f - Drive), Met = FMath::Clamp(Landed, 0.f, 1.f);
        const float Busy = FMath::Clamp(FMath::Max3(FMath::Max(Down, Drive), InAir, Met), 0.f, 1.f);
        float Swing = -0.80f * Wound + 1.15f * Drive, Bend = 0.35f + 0.35f * Drive, Wide = 0.20f;
        if (bAir)
        {
            Swing = FMath::Lerp(0.40f, 1.15f, Rising);
            Bend = FMath::Lerp(0.65f, 0.80f, Rising);
            Wide = FMath::Lerp(0.55f, 0.30f, Rising) + 0.25f * FMath::SmoothStep(4.f, 8.f, -In.VerticalSpeed);
        }
        else if (Met > 0.f && In.Gather <= 0.f) { Swing = 0.10f + 0.40f * Met; Bend = 0.40f + 0.45f * Met; Wide = 0.22f + 0.22f * Met; }
        const float Quick = bAir ? 13.f : 18.f;
        for (int32 I = 0; I < 2; ++I)
        {
            // At a run the arm opposite to the first leg goes forward, the other one back.
            const float Side = bAir ? FMath::Lerp(Swing, I != Lead ? Swing * 0.95f : -0.55f * Rising + 0.2f, 0.8f * Leap) : Swing;
            ArmUp[I] = Busy > 0.01f ? Ease(ArmUp[I], Side, Quick, Dt) : 0.f;
        }
        ArmBend = Ease(ArmBend, Bend, Quick, Dt);
        ArmOut = Ease(ArmOut, Wide, Quick, Dt);
        ArmWeight = Ease(ArmWeight, Busy * (bAir ? 1.f : 1.f - 0.7f * Moving), Busy > 0.01f ? 20.f : 9.f, Dt);
        if (ArmWeight > 0.002f)
        {
            FSample J = S;
            for (int32 I = 0; I < 2; ++I)
            {
                const float Y = I == 0 ? -1.f : 1.f, A = ArmUp[I], B = A + ArmBend;
                const int32 At = 6 + 4 * I;
                Point(J, At, FVector3f(FMath::Sin(A), Y * ArmOut, -FMath::Cos(A)));
                Point(J, At + 1, FVector3f(FMath::Sin(B), Y * (ArmOut - 0.14f), -FMath::Cos(B)));
                Point(J, At + 2, FVector3f(FMath::Sin(B), Y * (ArmOut - 0.18f), -FMath::Cos(B)));
                for (int32 N = At; N < At + 3; ++N) { S.Rot[N] = FQuat4f::Slerp(S.Rot[N], J.Rot[N], ArmWeight); }
            }
        }
        AirLean = Ease(AirLean, bAir ? InAir * FMath::Lerp(0.16f, 0.10f, Rising) + 0.08f * Leap : -0.06f * Drive, 10.f, Dt);
    }
    // ---- trunk and arms ----
    FTerraPoseResult P = Out;
    const float Uphill = FMath::Clamp(In.SlopePitch, -0.6f, 0.6f);
    const float Lean = Moving * (Uphill * 0.4f + In.Sink * 1.1f + 0.07f * Jog) + In.Sink * 0.35f + 0.42f * Squat + AirLean;
    for (int32 I = 0; I < TrackBones; ++I)
    {
        const int32 B = TrackBone[I];
        FVector3f Ours(0, 0, 0);
        const bool bLimb = !MocapBoneDir[I].IsNearlyZero();
        if (bLimb)
        {
            // A limb points where theirs points, whatever the two reference poses are.
            const int32 Child = B == HandL || B == HandR ? B + 1 : B + 1;
            Ours = (Model.Bones[Child].Pos - Model.Bones[B].Pos).GetSafeNormal();
        }
        P.Rot[B] = bLimb ? S.Rot[I] * FQuat4f::FindBetweenNormals(Ours, MocapBoneDir[I]) : S.Rot[I];
    }
    P.Rot[Pelvis] = RotY(Lean * 0.25f) * P.Rot[Pelvis];
    P.Rot[Spine] = RotY(Lean * 0.6f) * P.Rot[Spine];
    for (int32 B = Chest; B <= HandR + 0; ++B)
    {
        if (B == Fing1L || B == Fing2L || B == ThumbL) { continue; }
        P.Rot[B] = RotY(Lean) * P.Rot[B];
    }
    if (bFirstPerson)
    {
        // Hands a little further forward, where the eyes can find them.
        const float Reach = 0.24f;
        for (int32 B : { int32(UpperArmL), int32(UpperArmR) }) { P.Rot[B] = RotY(-Reach) * P.Rot[B]; }
        for (int32 B : { int32(ForeArmL), int32(HandL), int32(ForeArmR), int32(HandR) }) { P.Rot[B] = RotY(-Reach - 0.3f * (1.f - Moving)) * P.Rot[B]; }
    }

    // The capture holds its chin down: keep only a little of its own head tilt.
    P.Rot[Neck] = FQuat4f::Slerp(P.Rot[Chest], P.Rot[Neck], 0.35f);
    P.Rot[Head] = FQuat4f::Slerp(P.Rot[Chest], P.Rot[Head], 0.25f);

    // The head looks where the camera looks.
    const FVector3f Look = In.LookDir.GetSafeNormal(1e-6f, Fwd);
    float Yaw = FMath::Atan2(Look.Y, Look.X);
    if (FMath::Abs(Yaw) > 2.2f) { Yaw = 0.f; }
    HeadYaw = Ease(HeadYaw, FMath::Clamp(Yaw, -1.1f, 1.1f), 7.f, Dt);
    HeadPitch = Ease(HeadPitch, // The camera behind rests looking a little down; that must not bow the head.
        FMath::Clamp(FMath::Asin(FMath::Clamp(Look.Z, -1.f, 1.f)) + (bFirstPerson ? 0.f : 0.17f), -0.6f, 0.5f), 7.f, Dt);
    P.Rot[Neck] = RotZ(HeadYaw * 0.4f) * RotY(-HeadPitch * 0.4f - Lean * 0.3f) * P.Rot[Neck];
    P.Rot[Head] = RotZ(HeadYaw * 0.9f) * RotY(-HeadPitch * 0.85f - Lean * 0.6f) * P.Rot[Head];

    // Standing: the weight moves slowly from one leg to the other.
    const float Sway = (1.f - Moving) * (FMath::Sin(Time * 0.55f) + 0.4f * FMath::Sin(Time * 0.23f + 1.3f));
    // The capture walks on bent knees; shorter steps than its own leave room to stand taller.
    S.Pelvis.Z *= FMath::Lerp(1.f, 0.4f, Moving * (1.f - 0.5f * FMath::SmoothStep(2.0f, 3.8f, Speed)));
    FVector3f Hips = Model.Bones[Pelvis].Pos + S.Pelvis * K + FVector3f(0.f, 0.016f * Sway, 0.f);

    // ---- feet: planted in the world, on the terrain ----
    const float YawNow = FMath::DegreesToRadians(float(Component.Rotator().Yaw));
    auto ToLocal = [&](const FVector& World) { return FVector3f(Component.InverseTransformPosition(World)) * 0.01f; };
    auto ToWorld = [&](const FVector3f& Local) { return Component.TransformPosition(FVector(Local) * 100.0); };
    const float YawRate = Dt > 0.f ? FMath::Abs(FMath::FindDeltaAngleRadians(LastYaw, YawNow)) / Dt : 0.f;
    LastYaw = YawNow;
    FVector3f Target[2];
    FQuat4f FootRot[2];
    float Height[2] = { 0.f, 0.f };
    bool bGroundKnown = true;
    for (int32 I = 0; I < 2; ++I)
    {
        FFoot& F = Feet[I];
        const int32 Bone = FootL + I * LegStride;
        const FVector3f Bind = Model.Bones[Bone].Pos;
        FVector3f Anim(S.Foot[I].X * K, S.Foot[I].Y * K, Bind.Z + S.Foot[I].Z * K);
        FootRot[I] = S.Rot[I == 0 ? 15 : 18];
        // Down: the ankle is where a flat sole puts it. A rising heel (push off) lets go.
        const float Along = S.Foot[I].X * K * FMath::Cos(DirAngle) + S.Foot[I].Y * K * FMath::Sin(DirAngle);
        // How fast the clip's foot goes over the ground: the body's speed plus its own way under the body.
        const float Ground_ = Dt > 0.f ? Speed + (Along - F.Along) / Dt : 0.f;
        F.Along = Along;
        const float Flying = Moving > 0.001f ? FMath::Clamp(Ground_ / FMath::Max(Speed, 0.3f), 0.f, 1.f) * Moving : 0.f;
        Anim.Z += 0.03f * Flying; // the capture skims the ground before the heel strikes: keep it clear until it has stopped
        const float Lift = S.Foot[I].Z * K;
        // It takes the ground once it is low and nearly still over it; it keeps it through the heel strike
        // and lets go when the heel rises behind the hips.
        const bool bDown = bOnGround && Ground &&
            (Moving < 0.5f ? Lift < 0.03f : F.bLocked ? Lift < 0.028f || (Along > 0.05f && Lift < 0.08f) : Flying < 0.4f && Lift < 0.03f);
        const float AnimYaw = YawNow;

        if (F.bStepping)
        {
            F.Step = FMath::Min(1.f, F.Step + Dt / (YawRate > 1.5f ? 0.15f : 0.24f));
            const float E = FMath::SmoothStep(0.f, 1.f, F.Step);
            const FVector World = FMath::Lerp(F.StepFrom, ToWorld(Anim), double(E));
            const FVector3f At = ToLocal(World);
            Anim.X = At.X;
            Anim.Y = At.Y;
            Anim.Z += 0.085f * FMath::Sin(UE_PI * F.Step);
            FootRot[I] = RotZ(FMath::FindDeltaAngleRadians(AnimYaw, F.StepYaw) * (1.f - E)) * FootRot[I];
            if (F.Step >= 1.f || !bOnGround || Moving > 0.4f)
            {
                F.bStepping = false;
                F.Residual = FVector3f::ZeroVector;
                // Set down: held from this very frame, or the turning body would drag it one frame more.
                if (bOnGround && Moving <= 0.4f) { F.bLocked = true; F.Lock = World; F.LockYaw = AnimYaw; }
            }
        }
        else if (F.bLocked)
        {
            const FVector3f Held = ToLocal(F.Lock);
            const float Drift = FVector2f(Held.X - Anim.X, Held.Y - Anim.Y).Size();
            const float Turn = FMath::FindDeltaAngleRadians(F.LockYaw, AnimYaw);
            const bool bStanding = Moving < 0.35f;
            const bool bOther = Feet[1 - I].bStepping;
            const bool bSettle = YawRate < 0.3f && (Drift > 0.045f || FMath::Abs(Turn) > 0.12f);
            if (bStanding && bOnGround && !bOther && (Drift > 0.11f || FMath::Abs(Turn) > 0.5f || bSettle))
            {
                F.bStepping = true;
                F.bLocked = false;
                F.Step = 0.f;
                F.StepFrom = F.Lock;
                F.StepYaw = F.LockYaw;
                Anim = FVector3f(Held.X, Held.Y, Anim.Z);
                FootRot[I] = RotZ(-Turn) * FootRot[I];
            }
            else if (!bDown || Drift > 0.42f || (!bStanding && FMath::Abs(Turn) > 1.3f))
            {
                F.bLocked = false;
                F.Residual = FVector3f(Held.X - Anim.X, Held.Y - Anim.Y, 0.f).GetClampedToMaxSize(0.3f);
                Anim += F.Residual;
            }
            else
            {
                Anim.X = Held.X;
                Anim.Y = Held.Y;
                FootRot[I] = RotZ(-Turn) * FootRot[I];
            }
        }
        else
        {
            F.Residual *= FMath::Exp(-14.f * Dt);
            Anim += F.Residual;
            if (bDown && Weight > 0.9f && LandTime > 0.02f)
            {
                F.bLocked = true;
                F.Lock = ToWorld(Anim);
                F.LockYaw = AnimYaw;
            }
        }
        bPlanted[I] = F.bLocked;

        FVector Normal = FVector::UpVector;
        if (!bAir && Ground && Ground(ToWorld(Anim), Height[I], Normal))
        {
            Height[I] = FMath::Clamp(Height[I], -0.4f, 0.4f);
            const FVector3f N = FVector3f(Component.InverseTransformVectorNoScale(Normal));
            FootRot[I] = FQuat4f::FindBetweenNormals(Up, N.GetSafeNormal(1e-6f, Up)) * FootRot[I];
        }
        else { bGroundKnown = false; }
        Target[I] = Anim + FVector3f(0.f, 0.f, Height[I]);
    }
    PelvisDrop = Ease(PelvisDrop, bGroundKnown ? FMath::Clamp(FMath::Min3(Height[0], Height[1], 0.f), -0.35f, 0.f) : 0.f, 12.f, Dt);
    Hips.Z += PelvisDrop - 0.21f * Squat + 0.05f * Drive * (1.f - Moving);
    Hips.X -= 0.07f * Squat;
    // Never further from a planted foot than the leg is long.
    for (int32 I = 0; I < 2; ++I)
    {
        if (bAir) { break; }
        const int32 Thigh = ThighL + I * LegStride;
        const float Length = ((Model.Bones[Thigh + 1].Pos - Model.Bones[Thigh].Pos).Size() +
                              (Model.Bones[Thigh + 2].Pos - Model.Bones[Thigh + 1].Pos).Size()) * 0.992f;
        const FVector3f Hip = Hips + P.Rot[Pelvis].RotateVector(Model.Bones[Thigh].Pos - Model.Bones[Pelvis].Pos);
        const float Flat = FVector2f(Hip.X - Target[I].X, Hip.Y - Target[I].Y).SizeSquared();
        const float Highest = Target[I].Z + FMath::Sqrt(FMath::Max(Length * Length - Flat, 0.04f));
        Hips.Z -= FMath::Clamp(Hip.Z - Highest, 0.f, 0.2f);
    }

    // ---- forward kinematics, then the legs reach their feet ----
    P.Pos[Pelvis] = Hips;
    for (int32 B = Spine; B < EyeL; ++B)
    {
        const int32 Parent = Model.Bones[B].Parent;
        if (B == Fing1L || B == Fing2L || B == ThumbL || B == Fing1R || B == Fing2R || B == ThumbR)
        {
            // Fingers keep their curl relative to the hand.
            const int32 Hand = B < ClavR ? HandL : HandR;
            const int32 From = B == Fing2L || B == Fing2R ? B - 1 : Hand;
            P.Rot[B] = P.Rot[From] * (Out.Rot[From].Inverse() * Out.Rot[B]);
        }
        P.Pos[B] = P.Pos[Parent] + P.Rot[Parent].RotateVector(Model.Bones[B].Pos - Model.Bones[Parent].Pos);
    }
    for (int32 I = 0; I < 2; ++I)
    {
        const int32 Thigh = ThighL + I * LegStride;
        const FVector3f Line = (P.Pos[Thigh + 2] - P.Pos[Thigh]).GetSafeNormal();
        const FVector3f Knee = P.Pos[Thigh + 1] - P.Pos[Thigh];
        const FVector3f Pole = FootRot[I].RotateVector(Fwd) * 0.25f + (Knee - Line * FVector3f::DotProduct(Knee, Line));
        Leg(Model, Thigh, Target[I], Pole, P);
        P.Rot[Thigh + 2] = FootRot[I];
    }
    for (int32 B = EyeL; B < BoneCount; ++B)
    {
        const int32 Parent = Model.Bones[B].Parent;
        P.Rot[B] = P.Rot[Parent] * (Out.Rot[Parent].Inverse() * Out.Rot[B]);
        P.Pos[B] = P.Pos[Parent] + P.Rot[Parent].RotateVector(Model.Bones[B].Pos - Model.Bones[Parent].Pos);
    }

    if (Weight >= 0.999f) { Out = P; return; }
    for (int32 B = 0; B < BoneCount; ++B)
    {
        Out.Rot[B] = FQuat4f::Slerp(Out.Rot[B], P.Rot[B], Weight);
        Out.Pos[B] = FMath::Lerp(Out.Pos[B], P.Pos[B], Weight);
    }
}
