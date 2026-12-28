// Anatomy, clothes and work gear. All sizes are for a 1.78 m adult; the model is scaled at the end.
#include "TerraHumanShape.h"

namespace TerraHuman
{
namespace
{
using F3 = FVector3f;

struct FProportions
{
    bool bFemale;
    float Limb;      // limb radius factor
    float Girth;     // torso factor
    float Shoulder, Hip, Waist;
    float Belly;
    F3 ArmDir[2], Sh[2], El[2], Wr[2], HipJ[2], Knee[2], Ankle[2];
};

constexpr float EyeRadius = 0.0152f;

FProportions Measure(const FTerraCharacterLook& L)
{
    FProportions P;
    P.bFemale = L.Body == 1;
    const float Heft = FMath::Clamp(L.Build, 0.f, 1.f);
    P.Girth = FMath::Lerp(0.9f, 1.18f, Heft);
    P.Limb = FMath::Lerp(0.87f, 1.2f, Heft) * (P.bFemale ? 0.91f : 1.f);
    P.Shoulder = P.bFemale ? 0.87f : 1.f;
    P.Hip = P.bFemale ? 1.09f : 1.f;
    P.Waist = P.bFemale ? 0.86f : 1.f;
    P.Belly = FMath::Max(0.f, Heft - 0.45f);
    for (int32 S = 0; S < 2; ++S)
    {
        const float Y = S == 0 ? -1.f : 1.f;
        P.ArmDir[S] = F3(0.03f, Y * 0.52f, -0.854f).GetSafeNormal(); // A pose
        P.Sh[S] = F3(-0.012f, Y * 0.182f * P.Shoulder, 1.432f);
        P.El[S] = P.Sh[S] + P.ArmDir[S] * 0.295f;
        P.Wr[S] = P.El[S] + P.ArmDir[S] * 0.262f;
        P.HipJ[S] = F3(0.f, Y * 0.095f * P.Hip, 0.93f);
        P.Knee[S] = F3(0.005f, Y * 0.108f, 0.505f);
        P.Ankle[S] = F3(-0.012f, Y * 0.115f, 0.085f);
    }
    return P;
}

// Hand frame: D along the fingers, N from the palm (towards the body), X towards the thumb.
void HandFrame(const FProportions& P, int32 S, F3& D, F3& N, F3& X)
{
    D = P.ArmDir[S];
    X = F3(1.f, 0.f, 0.f);
    X = (X - D * F3::DotProduct(X, D)).GetSafeNormal();
    N = F3::CrossProduct(D, X).GetSafeNormal();
    if ((N.Y > 0.f) != (S == 0)) { N = -N; }
}

void SetBones(const FProportions& P, FModel& M)
{
    auto B = [&M](int32 I, int32 Parent, const F3& Pos) { M.Bones[I].Parent = Parent; M.Bones[I].Pos = Pos; };
    B(Pelvis, INDEX_NONE, F3(0, 0, 0.98f));
    B(Spine, Pelvis, F3(0, 0, 1.09f));
    B(Chest, Spine, F3(0, 0, 1.26f));
    B(Neck, Chest, F3(-0.005f, 0, 1.49f));
    B(Head, Neck, F3(0.008f, 0, 1.60f));
    for (int32 S = 0; S < 2; ++S)
    {
        const int32 O = S * ArmStride;
        const float Y = S == 0 ? -1.f : 1.f;
        F3 D, N, X;
        HandFrame(P, S, D, N, X);
        B(ClavL + O, Chest, F3(0.f, Y * 0.035f, 1.44f));
        B(UpperArmL + O, ClavL + O, P.Sh[S]);
        B(ForeArmL + O, UpperArmL + O, P.El[S]);
        B(HandL + O, ForeArmL + O, P.Wr[S]);
        B(Fing1L + O, HandL + O, P.Wr[S] + D * 0.092f);
        B(Fing2L + O, Fing1L + O, P.Wr[S] + D * 0.134f);
        B(ThumbL + O, HandL + O, P.Wr[S] + D * 0.028f + X * 0.03f);
        B(ThighL + S * LegStride, Pelvis, P.HipJ[S]);
        B(ShinL + S * LegStride, ThighL + S * LegStride, P.Knee[S]);
        B(FootL + S * LegStride, ShinL + S * LegStride, P.Ankle[S]);
        B(EyeL + S, Head, F3(0.0730f, Y * 0.0330f, 1.6820f));
        B(LidL + S, Head, F3(0.0730f, Y * 0.0330f, 1.6820f));
    }
}

// Torso, neck, arms (to the wrist) and legs (to the ankle).
FField BodyField(const FProportions& P)
{
    FField F;
    const float G = P.Girth, L = P.Limb;
    F.Ball(F3(0.0f, 0, 0.975f), F3(0.102f * G, 0.160f * P.Hip * G, 0.105f), Pelvis, 0.05f);
    F.Ball(F3(0.004f, 0, 1.105f), F3(0.090f * G * G, 0.130f * P.Waist * G, 0.130f), Spine, 0.06f);
    F.Ball(F3(-0.004f, 0, 1.30f), F3(0.110f * G, 0.156f * P.Shoulder * G, 0.175f), Chest, 0.05f);
    if (P.Belly > 0.f)
    {
        F.Ball(F3(0.035f + 0.06f * P.Belly, 0, 1.085f), F3(0.075f + 0.1f * P.Belly, 0.115f + 0.08f * P.Belly, 0.11f), Spine, 0.06f);
    }
    for (int32 S = 0; S < 2; ++S)
    {
        const int32 O = S * ArmStride, Lo = S * LegStride;
        const float Y = S == 0 ? -1.f : 1.f;
        // Buttocks, chest, trapezius and shoulder.
        F.Ball(F3(-0.052f, Y * 0.066f * P.Hip, 0.935f), F3(0.075f * G, 0.080f * G * P.Hip, 0.088f), Pelvis, 0.035f);
        if (P.bFemale) { F.Ball(F3(0.085f * G, Y * 0.068f, 1.305f), F3(0.052f, 0.060f, 0.056f) * G, Chest, 0.035f); }
        else { F.Ball(F3(0.046f * G, Y * 0.072f, 1.355f), F3(0.047f, 0.082f, 0.072f) * G, Chest, 0.045f); } // flat, broad chest
        F.Cone(F3(-0.022f, Y * 0.018f, 1.532f), F3(-0.015f, Y * 0.15f * P.Shoulder, 1.446f), 0.044f * L, 0.042f * L, ClavL + O, 0.045f);
        F.Ball(P.Sh[S] + F3(0, Y * 0.004f, -0.008f), F3(0.047f, 0.047f, 0.060f) * L, UpperArmL + O, 0.035f);
        // Arm.
        const F3 Mid = FMath::Lerp(P.Sh[S], P.El[S], 0.52f);
        F.Cone(P.Sh[S], P.El[S], 0.047f * L, 0.034f * L, UpperArmL + O, 0.025f);
        F.Ball(Mid + F3(0.010f, 0, 0), F3(0.039f, 0.036f, 0.072f) * L, UpperArmL + O, 0.025f);
        F.Cone(P.El[S], FMath::Lerp(P.El[S], P.Wr[S], 0.3f), 0.035f * L, 0.043f * L, ForeArmL + O, 0.02f);
        F.Cone(FMath::Lerp(P.El[S], P.Wr[S], 0.3f), P.Wr[S], 0.043f * L, 0.026f * L, ForeArmL + O, 0.012f);
        // Leg.
        F.Cone(P.HipJ[S], P.Knee[S], 0.086f * L * (P.bFemale ? 1.08f : 1.f), 0.050f * L, ThighL + Lo, 0.03f);
        F.Ball(P.Knee[S] + F3(0.014f, 0, 0.01f), F3(0.042f, 0.045f, 0.052f) * L, ShinL + Lo, 0.02f);
        F.Cone(P.Knee[S], P.Ankle[S], 0.049f * L, 0.034f * L, ShinL + Lo, 0.02f);
        F.Ball(F3(-0.020f, Y * 0.112f, 0.37f), F3(0.046f, 0.047f, 0.115f) * L, ShinL + Lo, 0.025f);
    }
    F.Cone(F3(-0.008f, 0, 1.45f), F3(0.010f, 0, 1.60f), 0.060f * (P.bFemale ? 0.80f : 1.08f) * P.Girth,
           0.050f * (P.bFemale ? 0.80f : 1.08f), Neck, 0.02f);
    return F;
}

FField HeadField(const FProportions& P)
{
    // Stylised: few, large, smooth forms. Creases are left to the light.
    FField F;
    const bool bF = P.bFemale;
    F.Ball(F3(-0.004f, 0, 1.702f), F3(0.100f, 0.078f, 0.092f), Head, 0.02f);       // cranium
    F.Ball(F3(0.024f, 0, 1.652f), F3(0.064f, bF ? 0.058f : 0.062f, 0.070f), Head, 0.03f);  // face
    if (bF) { F.Ball(F3(0.071f, 0, 1.603f), F3(0.0155f, 0.0170f, 0.0140f), Head, 0.022f); }   // small chin
    else { F.Ball(F3(0.073f, 0, 1.599f), F3(0.021f, 0.034f, 0.021f), Head, 0.018f); }          // broad chin
    F.Cone(F3(-0.008f, 0, 1.45f), F3(0.010f, 0, 1.60f), 0.060f * (bF ? 0.80f : 1.08f) * P.Girth,
           0.050f * (bF ? 0.80f : 1.08f), Neck, 0.02f); // the same as in BodyField
    for (const float Y : { -1.f, 1.f })
    {
        if (bF) // a soft V from the ear to the chin
        {
            F.Cone(F3(0.066f, Y * 0.008f, 1.607f), F3(0.006f, Y * 0.040f, 1.642f), 0.010f, 0.012f, Head, 0.024f);
        }
        else // square jaw with a clear corner
        {
            F.Cone(F3(0.068f, Y * 0.020f, 1.602f), F3(0.014f, Y * 0.050f, 1.620f), 0.014f, 0.017f, Head, 0.028f);
            F.Cone(F3(0.014f, Y * 0.050f, 1.620f), F3(0.000f, Y * 0.055f, 1.650f), 0.017f, 0.014f, Head, 0.028f);
            F.Ball(F3(0.034f, Y * 0.034f, 1.630f), F3(0.032f, 0.022f, 0.026f), Head, 0.03f); // no hollow under the cheek
        }
        F.Ball(F3(0.058f, Y * 0.034f, bF ? 1.655f : 1.652f), F3(0.028f, bF ? 0.026f : 0.024f, 0.024f), Head, 0.028f);   // cheek
        F.Ball(F3(0.058f, Y * 0.031f, 1.684f), F3(0.031f, 0.027f, 0.024f), Head, 0.018f);   // around the eye
        F.Cone(F3(bF ? 0.085f : 0.090f, Y * 0.006f, 1.704f), F3(bF ? 0.071f : 0.075f, Y * 0.052f, 1.702f),
               bF ? 0.0080f : 0.0118f, bF ? 0.0070f : 0.0095f, Head, 0.016f); // brow ridge
        F.Ball(F3(0.043f, Y * 0.045f, 1.703f), F3(0.031f, 0.023f, 0.030f), Head, 0.028f); // temple, filled
    }
    for (const float Y : { -1.f, 1.f })
    {
        F.Ball(F3(0.093f, Y * 0.0330f, 1.6815f), F3(0.024f, 0.0170f, bF ? 0.0118f : 0.0098f), Head, 0.005f, true); // eye opening
    }
    // Nose.
    if (bF)
    {
        F.Cone(F3(0.086f, 0, 1.682f), F3(0.0975f, 0, 1.655f), 0.0038f, 0.0046f, Head, 0.011f);
        F.Ball(F3(0.0970f, 0, 1.6530f), F3(0.0070f, 0.0072f, 0.0066f), Head, 0.008f);
    }
    else
    {
        F.Cone(F3(0.088f, 0, 1.690f), F3(0.1035f, 0, 1.652f), 0.0060f, 0.0072f, Head, 0.012f);
        F.Ball(F3(0.1020f, 0, 1.6490f), F3(0.0105f, 0.0112f, 0.0095f), Head, 0.009f);
    }
    for (const float Y : { -1.f, 1.f })
    {
        F.Ball(F3(bF ? 0.091f : 0.0930f, Y * (bF ? 0.0075f : 0.0115f), 1.6488f), bF ? F3(0.0050f, 0.0048f, 0.0044f) : F3(0.0072f, 0.0072f, 0.0062f), Head, 0.007f);
    }
    // Lips.
    const float Full = bF ? 0.80f : 0.75f;
    for (const float Y : { -1.f, 1.f })
    {
        F.Cone(F3(bF ? 0.0870f : 0.0900f, 0, 1.6240f), F3(0.0805f, Y * (bF ? 0.0185f : 0.025f), 1.6232f), 0.0040f * Full, 0.0022f, Head, 0.007f);
        F.Cone(F3(bF ? 0.0860f : 0.0888f, 0, 1.6155f), F3(0.0805f, Y * (bF ? 0.0165f : 0.022f), 1.6212f), 0.0050f * Full, 0.0022f, Head, 0.007f);
    }
    // Ears.
    for (const float Y : { -1.f, 1.f })
    {
        F.Ball(F3(-0.004f, Y * 0.0795f, 1.669f), F3(0.020f, 0.0105f, 0.030f), Head, 0.008f);
        F.Ball(F3(0.001f, Y * 0.0872f, 1.672f), F3(0.0105f, 0.0062f, 0.018f), Head, 0.004f, true);
    }
    return F;
}

// Point of the face surface near Q, a little above the skin.
F3 OnSkin(const FField& Skull, F3 Q, float Lift = 0.0006f)
{
    for (int32 K = 0; K < 4; ++K)
    {
        const F3 G(Skull.Eval(Q + F3(.002f, 0, 0)) - Skull.Eval(Q - F3(.002f, 0, 0)),
                   Skull.Eval(Q + F3(0, .002f, 0)) - Skull.Eval(Q - F3(0, .002f, 0)),
                   Skull.Eval(Q + F3(0, 0, .002f)) - Skull.Eval(Q - F3(0, 0, .002f)));
        Q = Q - G.GetSafeNormal(1e-8f, F3(1, 0, 0)) * (Skull.Eval(Q) - Lift);
    }
    return Q;
}

// Front of the face at (Y, Z), coming from outside.
F3 FrontOfFace(const FField& Skull, float Y, float Z, float Lift)
{
    float X = 0.140f;
    while (X > 0.05f && Skull.Eval(F3(X, Y, Z)) > Lift) { X -= 0.0004f; }
    return F3(X, Y, Z);
}

FField HandField(const FProportions& P, int32 S)
{
    FField F;
    const int32 O = S * ArmStride;
    F3 D, N, X;
    HandFrame(P, S, D, N, X);
    const float T = P.bFemale ? 0.9f : 1.f;
    const F3 W = P.Wr[S];
    F.Cone(W - D * 0.045f, W + D * 0.015f, 0.0303f * P.Limb, 0.024f * T, HandL + O, 0.012f);
    for (int32 I = 0; I < 4; ++I)
    {
        static const float Len[4] = { 0.074f, 0.083f, 0.078f, 0.062f };
        const float Across = 0.031f - 0.0205f * I;
        const F3 Knuckle = W + D * 0.092f + X * (Across * T);
        const F3 Mid = Knuckle + D * (Len[I] * 0.52f * T);
        const F3 Tip = Knuckle + D * (Len[I] * T);
        // Metacarpal, then two finger segments.
        F.Cone(W + D * 0.012f + X * (Across * 0.6f * T), Knuckle, 0.0165f * T, 0.0108f * T, HandL + O, 0.012f);
        F.Ball(Knuckle - N * 0.004f, F3(0.0092f, 0.0092f, 0.0092f) * T, HandL + O, 0.006f);
        F.Ball(Mid - N * 0.0012f, F3(0.0093f, 0.0093f, 0.0093f) * T, Fing1L + O, 0.003f);
        F.Cone(Knuckle, Mid, 0.0099f * T, 0.0088f * T, Fing1L + O, 0.0035f);
        F.Cone(Mid, Tip, 0.0088f * T, 0.0074f * T, Fing2L + O, 0.003f);
    }
    const F3 Base = W + D * 0.028f + X * 0.028f + N * 0.006f;
    const F3 Joint = Base + (D * 0.7f + X * 0.65f + N * 0.2f).GetSafeNormal() * 0.042f;
    const F3 Tip = Joint + (D * 0.92f + X * 0.3f).GetSafeNormal() * 0.034f;
    F.Cone(W + D * 0.01f, Base, 0.019f * T, 0.017f * T, HandL + O, 0.012f);
    F.Cone(Base, Joint, 0.0145f * T, 0.0112f * T, ThumbL + O, 0.008f);
    F.Cone(Joint, Tip, 0.0112f * T, 0.0085f * T, ThumbL + O, 0.004f);
    return F;
}

FField BootField(const FProportions& P, int32 S)
{
    FField F;
    const int32 Foot = FootL + S * LegStride, Shin = ShinL + S * LegStride;
    const float Y = P.Ankle[S].Y, T = P.bFemale ? 0.93f : 1.f;
    F.Cone(F3(-0.012f, Y, 0.215f), F3(-0.012f, Y, 0.165f), 0.049f * P.Limb, 0.047f * P.Limb, Shin, 0.015f);
    F.Cone(F3(-0.012f, Y, 0.165f), F3(-0.005f, Y, 0.065f), 0.047f * P.Limb, 0.055f, Foot, 0.025f);
    F.Ball(F3(-0.035f, Y, 0.048f), F3(0.060f, 0.052f, 0.052f) * T, Foot, 0.03f);      // heel
    F.Cone(F3(-0.02f, Y, 0.055f), F3(0.125f * T, Y, 0.040f), 0.052f * T, 0.042f, Foot, 0.03f);
    F.Ball(F3(0.128f * T, Y, 0.040f), F3(0.062f, 0.056f, 0.038f) * T, Foot, 0.02f);  // toe cap
    return F;
}

float Band(float Z, float Lo, float Hi) { return FMath::Max(Lo - Z, Z - Hi); }

// Distance along the arm from the shoulder and whether the point belongs to an arm.
bool OnArm(const FProportions& P, const F3& Q, float& Along)
{
    const int32 S = Q.Y < 0.f ? 0 : 1;
    Along = F3::DotProduct(Q - P.Sh[S], P.ArmDir[S]);
    const float Off = (Q - P.Sh[S] - P.ArmDir[S] * FMath::Max(Along, 0.f)).Size();
    // Below the armpit the arm is well clear of the ribs.
    return Along > 0.035f && Off < 0.095f && FMath::Abs(Q.Y) > 0.15f * P.Shoulder;
}

// Cloth gathers where the body bends: elbows, knees, groin, waist, armpits and over the boots.
float Wrinkle(const FProportions& P, const F3& Q, bool bSleeves)
{
    const int32 S = Q.Y < 0.f ? 0 : 1;
    const float Y = S == 0 ? -1.f : 1.f;
    const float Warp = 1.7f * FMath::Sin(Q.X * 48.f + Q.Y * 63.f) + 0.7f * FMath::Sin(Q.Y * 57.f - Q.Z * 23.f);
    auto Ripple = [&](const F3& Centre, const F3& Along, float Radius, float Wave, float Height)
    {
        const F3 Off = Q - Centre;
        const float Fade = FMath::Exp(-Off.SizeSquared() / (Radius * Radius));
        return Fade < 0.02f ? 0.f : Height * Fade * FMath::Sin(F3::DotProduct(Off, Along) * (2.f * UE_PI / Wave) + Warp);
    };
    float W = 0.f;
    if (bSleeves) { W += Ripple(P.El[S], P.ArmDir[S], 0.085f, 0.043f, 0.0042f); }
    W += Ripple(P.Sh[S] + F3(0.f, -Y * 0.03f, -0.10f), F3(0.f, Y * 0.6f, 0.8f), 0.085f, 0.055f, 0.0036f);
    W += Ripple(P.Knee[S] + F3(-0.035f, 0.f, -0.01f), F3(0.25f, 0.f, 0.97f), 0.070f, 0.052f, 0.0046f);
    W += Ripple(F3(0.07f, Y * 0.055f, 0.90f), F3(0.f, -Y * 0.55f, 0.84f), 0.11f, 0.052f, 0.0038f);
    W += Ripple(F3(0.02f, Y * 0.11f, 1.075f), F3(0.f, 0.f, 1.f), 0.10f, 0.050f, 0.0032f);
    W += Ripple(F3(P.Ankle[S].X, P.Ankle[S].Y, 0.215f), F3(0.2f, 0.f, 0.98f), 0.060f, 0.048f, 0.0050f);
    return W * 0.75f;
}

// Negative where a garment with sleeves of length `Sleeve` reaches, from WaistZ up to the collar.
float TopClip(const FProportions& P, const F3& Q, float Sleeve, float WaistZ, float NeckR)
{
    float Along = 0.f;
    if (OnArm(P, Q, Along))
    {
        if (Sleeve <= 0.f) { return Along - 0.035f + 0.005f; }
        return Along - Sleeve;
    }
    float D = Band(Q.Z, WaistZ, 1.545f);
    const float Neck = FVector2f(Q.X - 0.004f, Q.Y).Size() - NeckR;
    if (Q.Z > 1.450f) { D = FMath::Max(D, -Neck); }
    return D;
}

float MouthZ(float Y) { return 1.6197f + 0.0046f * FMath::Square(Y / 0.025f); } // a light smile

// Hairline of the scalp: high on the forehead, low on the nape.
float HairLine(const F3& Q, float Sides)
{
    float Line = 1.690f + 0.58f * Q.X;
    const float Side = FMath::Clamp((FMath::Abs(Q.Y) - 0.05f) / 0.02f, 0.f, 1.f);
    Line += Sides * Side * (Q.X < 0.03f ? 1.f : 0.f);
    return Line;
}

// Negative on the part of the face that grows a beard.
float BeardArea(const F3& Q, bool bLong)
{
    const float Centre = 1.f - FMath::SmoothStep(0.012f, 0.032f, FMath::Abs(Q.Y));
    const float Cheek = FMath::SmoothStep(0.030f, 0.066f, FMath::Abs(Q.Y));
    float D = Q.Z - (1.638f - 0.20f * FMath::Max(0.f, Q.X - 0.02f) * Centre + 0.022f * Cheek);
    D = FMath::Max(D, (bLong ? 1.545f : 1.578f) - Q.Z);
    D = FMath::Max(D, 0.005f - Q.X);
    const FVector3f Mouth((Q.X - 0.092f) / 0.022f, Q.Y / 0.028f, (Q.Z - 1.620f) / 0.0125f);
    return FMath::Max(D, -(Mouth.Size() - 1.f) * 0.0125f);
}

// Eyelids are shells just outside the eyeball, described where they MEET (eye closed) and then turned back up by
// the blink angle: turning the bone by that angle gives exactly the closed shape, with no gap at the corners.
constexpr float BlinkAngle = 0.95f, LidAz = 1.55f;
float LidMeet(float Az) { return -0.52f + 0.085f * Az * Az; } // where the two lids meet, falling to the middle

F3 LidPoint(float Az, float El, float Radius, float Turn)
{
    const F3 D(FMath::Cos(El) * FMath::Cos(Az), FMath::Cos(El) * FMath::Sin(Az), FMath::Sin(El));
    const float C = FMath::Cos(Turn), S = FMath::Sin(Turn);
    return F3(D.X * C - D.Z * S, D.Y, D.X * S + D.Z * C) * Radius; // Turn > 0 lifts the front
}

// Turn = BlinkAngle for the upper lid (bone LidL/R) and 0 for the fixed lower lid.
void AddLid(FModel& M, const F3& Centre, float Radius, bool bUpper, int32 Bone)
{
    FPart& Part = M.Parts[SecSkin];
    constexpr int32 NA = 16, NE = 11;
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 First = Part.Pos.Num();
        for (int32 E = 0; E <= NE; ++E)
        {
            for (int32 A = 0; A <= NA; ++A)
            {
                const float Az = FMath::Lerp(-LidAz, LidAz, float(A) / NA);
                const float El = bUpper ? FMath::Lerp(LidMeet(Az), 1.25f, float(E) / NE)
                                        : FMath::Lerp(-1.40f, LidMeet(Az) + 0.035f, float(E) / NE);
                const F3 Q = LidPoint(Az, El, Radius, bUpper ? BlinkAngle : 0.f);
                AddVertex(Part, Centre + Q, Q.GetSafeNormal() * (Side == 0 ? 1.f : -1.f), uint8(Bone), uint8(Bone), 1.f);
            }
        }
        for (int32 E = 0; E < NE; ++E)
        {
            for (int32 A = 0; A < NA; ++A)
            {
                const int32 I = First + E * (NA + 1) + A;
                AddTri(Part, I, I + 1, I + NA + 2);
                AddTri(Part, I, I + NA + 2, I + NA + 1);
            }
        }
    }
}

void BuildHead(const FProportions& P, FModel& M)
{
    const FField Face = HeadField(P);
    // The lower end of the neck dips under the body skin, so its cut edge never shows as a line on the throat.
    Polygonise(M, Face, [&Face](const F3& Q)
        {
            const float Tuck = 0.0035f * (1.f - FMath::SmoothStep(1.538f, 1.556f, float(Q.Z)));
            return FMath::Max(Face.Eval(Q) + Tuck, 1.530f - float(Q.Z));
        },
        F3(-0.125f, -0.105f, 1.52f), F3(0.14f, 0.105f, 1.81f), 0.0038f, SecSkin);
    const float Full = P.bFemale ? 0.86f : 0.72f;
    const float Half = P.bFemale ? 0.0205f : 0.0255f; // half width of the mouth
    CutSection(M, SecSkin, SecLips, [Full, Half](const F3& C)
        {
            const float U = C.Y / Half, Taper = FMath::Max(0.f, 1.f - U * U);
            const float Cupid = 0.0018f * FMath::Exp(-FMath::Square(C.Y / 0.004f));
            const float Top = MouthZ(C.Y) + (0.0088f * Full - Cupid) * Taper, Bottom = MouthZ(C.Y) - 0.0100f * Full * Taper;
            return FMath::Max3((FMath::Abs(U) - 1.f) * 0.02f, FMath::Max(Bottom - C.Z, C.Z - Top), 0.074f - C.X);
        });
    // The line between the lips, turned up at the corners.
    TArray<F3> Mouth;
    for (int32 I = 0; I <= 8; ++I)
    {
        const float Y = FMath::Lerp(-Half, Half, I / 8.f);
        Mouth.Add(FrontOfFace(Face, Y, MouthZ(Y), 0.0001f));
    }
    const int32 LineStart = M.Parts[SecLips].Pos.Num();
    AddLock(M, SecLips, Mouth, 0.0002f, P.bFemale ? 0.0008f : 0.0011f, 0.0002f, F3(1, 0, 0), 0.6f, Head, 4.f);
    for (int32 I = LineStart; I < M.Parts[SecLips].Pos.Num(); ++I) { M.Parts[SecLips].UV1[I].X = 2.f; }

    // Eyes: one ball each (the iris is painted by its material), lids and a lash line.
    for (int32 S = 0; S < 2; ++S)
    {
        const F3 C = M.Bones[EyeL + S].Pos;
        const float Out = S == 0 ? -1.f : 1.f;
        AddSphereCap(M, SecSclera, C, EyeRadius, -1.45f, 1.45f, 1.8f, EyeL + S);
        AddLid(M, C, EyeRadius + 0.0017f, true, LidL + S);
        AddLid(M, C, EyeRadius + 0.0009f, false, Head);
        TArray<F3> Lash, Under;
        for (int32 I = 0; I <= 10; ++I)
        {
            const float Az = FMath::Lerp(-1.10f, 1.10f, I / 10.f) * Out; // inner to outer
            // The lash line is the lower edge of the upper lid, so it travels with it.
            Lash.Add(C + LidPoint(Az, LidMeet(Az), EyeRadius + 0.0021f, BlinkAngle) + F3(0, 0, P.bFemale && I == 10 ? 0.0022f : 0.f));
            Under.Add(C + LidPoint(Az, LidMeet(Az) + 0.01f, EyeRadius + 0.0012f, 0.f));
        }
        const float Thick = P.bFemale ? 0.0021f : 0.0016f; // thick enough to read as a closed eye at 2-3 m
        AddLock(M, SecHair, Lash, 0.0004f, Thick, Thick * 0.7f, F3(1, 0, 0), 0.8f, LidL + S, 4.f);
        AddLock(M, SecDark, Under, 0.0002f, 0.00035f, 0.0002f, F3(1, 0, 0), 0.8f, Head, 4.f);
    }
}

void BuildHair(const FTerraCharacterLook& L, const FProportions& P, FModel& M)
{
    const FField Skull = HeadField(P);
    const int32 Style = L.Hair % 6;
    const bool bHat = L.Helmet == 1 || L.Helmet == 2;

    // Eyebrows: one shaped, soft wedge each.
    const float Brow = P.bFemale ? 0.0018f : 0.0037f;
    for (const float Y : { -1.f, 1.f })
    {
        TArray<F3> Arch;
        // Level or gently arched: an inner end that drops reads as anger.
        const float Male[5] = { 1.7072f, 1.7104f, 1.7128f, 1.7122f, 1.7068f }, Female[5] = { 1.7100f, 1.7132f, 1.7152f, 1.7142f, 1.7085f };
        const float* Zs = P.bFemale ? Female : Male;
        for (int32 I = 0; I < 5; ++I)
        {
            Arch.Add(OnSkin(Skull, F3(0.098f - 0.0012f * I * I, Y * (0.0125f + 0.0100f * I), Zs[I]), Brow * 0.25f));
        }
        AddLock(M, SecHair, Arch, Brow * 0.8f, Brow * 0.92f, 0.0002f, F3(1, 0, 0.15f), 0.55f, Head, 4.f);
    }
    if (L.Helmet == 3 || Style == 0) { return; } // shaved heads are painted, see PaintStubble

    static const float Thick[6] = { 0.f, 0.0085f, 0.0135f, 0.0140f, 0.0080f, 0.0085f };
    const bool bLong = Style == 2 || Style == 3;
    const float Bottom = Style == 3 ? 1.525f : 1.612f; // where long hair ends
    const float SideStart = Style == 3 ? 1.45f : 1.80f; // the shorter cut stays behind the ears
    const float T = bHat ? FMath::Min(Thick[Style], 0.0045f) : Thick[Style];
    FField Extra;
    if (bLong) // one falling mass round the sides and the back
    {
        for (int32 I = 0; I <= 12; ++I)
        {
            const float A = FMath::Lerp(SideStart, 2.f * UE_PI - SideStart, I / 12.f), Cs = FMath::Cos(A), Sn = FMath::Sin(A);
            const float In = bHat ? 0.84f : 1.f, Slim = bHat ? 0.65f : 1.f; // tucked under a hat
            Extra.Cone(F3(Cs * 0.080f, Sn * 0.070f, 1.715f), F3(Cs * 0.090f - 0.006f, Sn * 0.088f * In, (1.715f + Bottom) * 0.5f), 0.020f * Slim, 0.018f * Slim, Head, 0.025f);
            Extra.Cone(F3(Cs * 0.090f - 0.006f, Sn * 0.088f * In, (1.715f + Bottom) * 0.5f), F3(Cs * 0.074f - 0.010f, Sn * 0.080f * In, Bottom + 0.014f), 0.018f * Slim, 0.012f * Slim, Head, 0.025f);
        }
    }
    if (Style == 5 && !bHat)
    {
        FRandomStream Rnd(17);
        for (int32 I = 0; I < 110; ++I)
        {
            const F3 Dir = F3(Rnd.FRandRange(-1.f, 1.f), Rnd.FRandRange(-1.f, 1.f), Rnd.FRandRange(-0.5f, 1.f)).GetSafeNormal();
            const F3 C = F3(-0.004f, 0, 1.702f) + F3(Dir.X * 0.112f, Dir.Y * 0.092f, Dir.Z * 0.104f);
            if (C.Z < 1.683f + 0.60f * C.X) { continue; }
            const float R = Rnd.FRandRange(0.014f, 0.020f);
            Extra.Ball(C, F3(R, R, R), Head, 0.004f);
        }
    }
    // Longer styles cover more of the sides.
    const float Sides = (Style == 2 || Style == 3) ? -0.035f : 0.f;
    auto Field = [&](const F3& Q)
    {
        // Broad combed ridges that run from the parting back and down.
        const float Comb = FMath::Sin(Q.Y * 210.f + 2.2f * FMath::Sin(Q.X * 38.f + Q.Z * 24.f));
        const float Line = HairLine(Q, Sides) + 0.0016f * FMath::Sin(Q.Y * 390.f + Q.X * 120.f);
        // Thins to nothing at the hairline: no wall there to cast a dark band.
        const float Grown = FMath::SmoothStep(0.f, 0.024f, Q.Z - Line);
        float D = Skull.Eval(Q) - FMath::Lerp(-0.0025f, T * (1.f + 0.16f * Comb), Grown);
        D = FMath::Max(D, Line - Q.Z);
        if (Style != 2 && Style != 3)
        {
            const float Ear = (Q - F3(0.f, Q.Y < 0.f ? -0.082f : 0.082f, 1.672f)).Size() - 0.035f;
            D = FMath::Max(D, -Ear);
        }
        if (Extra.Prims.Num() > 0)
        {
            // Long hair falls below the hairline, behind the face.
            const float E = FMath::Max3(Extra.Eval(Q), -(Skull.Eval(Q) - 0.001f), bLong ? Q.X - 0.022f : Line - Q.Z);
            const float H = FMath::Max(0.018f - FMath::Abs(D - E), 0.f) / 0.018f;
            D = FMath::Min(D, E) - H * H * 0.0045f; // blended into the scalp layer
        }
        if (bHat) { D = FMath::Max(D, Q.Z - 1.731f); } // ends inside the hat
        return D;
    };
    FField Weights;
    Weights.Ball(F3(0, 0, 1.70f), F3(0.1f, 0.08f, 0.1f), Head);
    Polygonise(M, Weights, Field, F3(-0.15f, -0.13f, 1.46f), F3(0.14f, 0.13f, 1.84f), 0.0050f, SecHair);

    // Locks give each style its silhouette. R = root radius, along the path it swells and ends in a point.
    auto Lock = [&](const TArray<F3>& Path, float R, float Tag)
    {
        AddLock(M, SecHair, Path, R * 0.6f, R, 0.0008f, F3(0.6f, 0, 0.8f), 0.55f, Head, 2.f + Tag);
    };
    if (!bHat && Style == 1) // short crop with a swept quiff
    {
        for (int32 I = 0; I < 6; ++I)
        {
            const float Y = -0.040f + 0.015f * I, Lift = 0.006f * FMath::Sin(UE_PI * I / 5.f);
            Lock({ F3(0.078f, Y, 1.742f - 0.004f * FMath::Abs(I - 2)), F3(0.078f, Y + 0.012f, 1.772f + Lift),
                   F3(0.038f, Y + 0.022f, 1.800f + Lift), F3(-0.012f, Y + 0.020f, 1.796f) }, 0.0155f, 0.13f * I);
        }
    }
    if (!bHat && (Style == 2 || Style == 4)) // side-swept fringe
    {
        for (int32 I = 0; I < 4; ++I)
        {
            const float Lift = 0.004f * I;
            Lock({ F3(0.064f - 0.012f * I, -0.040f, 1.782f + Lift), F3(0.100f - 0.008f * I, -0.004f + 0.006f * I, 1.768f + Lift),
                   F3(0.086f - 0.012f * I, 0.042f + 0.005f * I, 1.742f), F3(0.052f - 0.012f * I, 0.073f, 1.712f - Lift) }, 0.0135f, 0.17f * I);
        }
    }
    if (bLong) // two layers of locks lying on the mass, following it from the crown down
    {
        for (int32 Layer = 0; Layer < 2; ++Layer)
        {
            const int32 Count = 13 - Layer;
            for (int32 I = 0; I < Count; ++I)
            {
                const float A = FMath::Lerp(SideStart - 0.03f, 2.f * UE_PI - SideStart + 0.03f, (I + 0.5f * Layer) / (Count - 1 + 0.5f * Layer));
                const float Jitter = FMath::Frac(I * 0.618f + Layer * 0.31f);
                const float Top = Layer == 0 ? 1.765f : 1.740f;
                const float End = Layer == 0 ? Bottom + 0.004f + 0.022f * Jitter : FMath::Lerp(Top, Bottom, 0.62f) + 0.020f * Jitter;
                const F3 Radial(FMath::Cos(A), FMath::Sin(A), 0.f);
                TArray<F3> Path;
                for (int32 K = 0; K <= 5; ++K)
                {
                    const float U = K / 5.f, Z = FMath::Lerp(bHat ? 1.726f : Top, End, U);
                    const float Ang = A + 0.10f * FMath::Sin(U * UE_PI) * (FMath::Sin(A) > 0.f ? 1.f : -1.f);
                    const F3 Dir(FMath::Cos(Ang), FMath::Sin(Ang), 0.f);
                    float Rad = 0.16f;
                    while (Rad > 0.02f && Field(Dir * Rad + F3(0, 0, Z)) > 0.f) { Rad -= 0.001f; }
                    if (Rad <= 0.02f) { Rad = 0.078f; }
                    Path.Add(Dir * (Rad - 0.002f - (K == 5 ? 0.006f : 0.f)) + F3(0, 0, Z));
                }
                AddLock(M, SecHair, Path, 0.004f, (bHat ? 0.0075f : 0.0105f) - 0.001f * Layer, 0.0008f, Radial, 0.55f, Head, 2.f + Jitter);
            }
        }
    }
    if (Style == 4) // pony tail
    {
        const float Z = bHat ? 1.690f : 1.722f;
        AddTube(M, SecDark, { F3(-0.100f, 0, Z), F3(-0.118f, 0, Z - 0.006f) }, 0.022f, Head, 10);
        for (const float Y : { -1.f, 0.f, 1.f })
        {
            AddLock(M, SecHair, { F3(-0.108f, Y * 0.008f, Z), F3(-0.152f, Y * 0.022f, Z - 0.025f), F3(-0.162f, Y * 0.028f, Z - 0.11f),
                                  F3(-0.138f, Y * 0.016f, Z - 0.23f) }, 0.014f, 0.024f, 0.001f, F3(-1, 0, 0), 0.75f, Head, 2.3f + 0.2f * Y);
        }
    }
}

void BuildBeard(const FTerraCharacterLook& L, const FProportions& P, FModel& M)
{
    const int32 Style = L.Beard % 4;
    if (Style < 2 || L.Helmet == 3) { return; } // stubble is painted, see PaintStubble
    const FField Skull = HeadField(P);
    const float T = Style == 2 ? 0.0055f : 0.0105f;
    auto Field = [&](const F3& Q)
    {
        const float Comb = FMath::Sin(Q.Y * 330.f + 1.5f * FMath::Sin(Q.Z * 70.f));
        // Thin along the cheek line, full below it.
        const float Full = FMath::Clamp(-BeardArea(Q, Style == 3) / 0.014f, 0.15f, 1.f);
        float D = Skull.Eval(Q) - T * Full * (1.f + 0.13f * Comb);
        if (Style == 3)
        {
            const FVector3f E((Q.X - 0.060f) / 0.040f, Q.Y / 0.046f, (Q.Z - 1.578f) / 0.040f);
            D = FMath::Min(D, (E.Size() - 1.f) * 0.04f);
        }
        return FMath::Max(D, BeardArea(Q, Style == 3)); // the lips stay clear
    };
    FField Weights;
    Weights.Ball(F3(0, 0, 1.65f), F3(0.1f, 0.08f, 0.1f), Head);
    Polygonise(M, Weights, Field, F3(-0.02f, -0.095f, 1.53f), F3(0.135f, 0.095f, 1.68f), 0.0043f, SecHair);
    // Moustache.
    for (const float Y : { -1.f, 1.f })
    {
        AddLock(M, SecHair, { FrontOfFace(Skull, 0.001f * Y, 1.6355f, 0.003f), FrontOfFace(Skull, Y * 0.014f, 1.6335f, 0.0035f),
                              FrontOfFace(Skull, Y * 0.030f, 1.6200f, 0.002f) }, 0.004f, 0.0050f, 0.0006f, F3(1, 0, 0), 0.6f, Head, 2.4f);
    }
}

// Shaved head and short beard: a mask on the skin (UV1.x below zero), no extra geometry.
void PaintStubble(const FTerraCharacterLook& L, FModel& M)
{
    FPart& Skin = M.Parts[SecSkin];
    for (int32 I = 0; I < Skin.Pos.Num(); ++I)
    {
        const F3 Q = Skin.Pos[I];
        if (Q.Z < 1.56f || Skin.B0[I] != Head) { continue; }
        float D = 1.f;
        if (L.Hair % 6 == 0)
        {
            const float Ear = (Q - F3(0.f, Q.Y < 0.f ? -0.082f : 0.082f, 1.672f)).Size() - 0.035f;
            D = FMath::Max(HairLine(Q, 0.f) - Q.Z, -Ear);
        }
        if (L.Beard % 4 == 1) { D = FMath::Min(D, BeardArea(Q, false)); }
        const float Amount = FMath::Clamp(0.5f - D / 0.008f, 0.f, 1.f);
        if (Amount > 0.f) { Skin.UV1[I].X = -Amount; }
    }
}

void BuildHands(const FTerraCharacterLook& L, const FProportions& P, FModel& M)
{
    const int32 Gloves = L.Gloves % 3;
    for (int32 S = 0; S < 2; ++S)
    {
        const FField Hand = HandField(P, S);
        F3 D, N, X;
        HandFrame(P, S, D, N, X);
        const F3 W = P.Wr[S];
        const float Offset = Gloves == 0 ? 0.f : (Gloves == 1 ? 0.0030f : 0.0022f);
        const float Cuff = Gloves == 2 ? -0.065f : -0.050f;
        auto Field = [&](const F3& Q)
        {
            float F = Hand.Eval(Q) - Offset;
            if (Gloves != 0)
            {
                const float Along = F3::DotProduct(Q - W, D);
                const float Wrist = (Q - W - D * Along).Size() - (0.035f * P.Limb - 0.06f * Along);
                F = FMath::Min(F, FMath::Max(Wrist, Band(Along, Cuff, 0.01f)));
            }
            return F;
        };
        const F3 A = W - D * 0.09f, B = W + D * 0.2f;
        const F3 Lo = A.ComponentMin(B) - F3(0.085f, 0.06f, 0.05f), Hi = A.ComponentMax(B) + F3(0.085f, 0.06f, 0.05f);
        Polygonise(M, Hand, Field, Lo, Hi, 0.0040f, Gloves == 0 ? SecSkin : SecGloves);
        if (Gloves == 0)
        {
            // Nails on the back of the last finger segments.
            const float T = P.bFemale ? 0.9f : 1.f;
            static const float Len[4] = { 0.074f, 0.083f, 0.078f, 0.062f };
            for (int32 I = 0; I < 4; ++I)
            {
                const F3 Tip = W + D * 0.092f + X * ((0.031f - 0.0205f * I) * T) + D * (Len[I] * T);
                AddNail(M, Tip - D * 0.008f - N * (0.0078f * T), D, -N, 0.0068f * T, 0.0052f * T, Fing2L + S * ArmStride);
            }
            const F3 Base = W + D * 0.028f + X * 0.028f + N * 0.006f;
            const F3 Joint = Base + (D * 0.7f + X * 0.65f + N * 0.2f).GetSafeNormal() * 0.042f;
            const F3 ThumbDir = (D * 0.92f + X * 0.3f).GetSafeNormal();
            const F3 Back = (X * 0.8f - N * 0.6f - ThumbDir * F3::DotProduct(X * 0.8f - N * 0.6f, ThumbDir)).GetSafeNormal();
            AddNail(M, Joint + ThumbDir * 0.025f + Back * (0.0084f * T), ThumbDir, Back, 0.0075f * T, 0.0062f * T, ThumbL + S * ArmStride);
        }
    }
    // Glove panels with clean edges: cuff, coated palm or strap, knuckle guard.
    auto Frame = [&P](const F3& C, float& Along, float& Palm)
    {
        const int32 S = C.Y < 0.f ? 0 : 1;
        F3 D, N, X;
        HandFrame(P, S, D, N, X);
        Along = F3::DotProduct(C - P.Wr[S], D);
        Palm = F3::DotProduct(C - P.Wr[S], N);
    };
    if (Gloves == 1)
    {
        CutSection(M, SecGloves, SecDark, [&Frame](const F3& C)
            {
                float Along, Palm;
                Frame(C, Along, Palm);
                return FMath::Min(Along, FMath::Max(0.006f - Palm, 0.03f - Along));
            });
    }
    if (Gloves == 2)
    {
        CutSection(M, SecGloves, SecDark, [&Frame](const F3& C)
            {
                float Along, Palm;
                Frame(C, Along, Palm);
                const float Strap = Band(Along, -0.012f, -0.002f);
                const float Guard = FMath::Max(Band(Along, 0.083f, 0.102f), Palm + 0.006f);
                return FMath::Min(Strap, Guard);
            });
    }
}

void BuildClothes(const FTerraCharacterLook& L, const FProportions& P, FModel& M)
{
    const FField Body = BodyField(P);
    const int32 Jacket = L.Jacket % 4, Trousers = L.Trousers % 3;
    const bool bOveralls = Jacket == 3, bShorts = Trousers == 2 && !bOveralls;
    const F3 Lo(-0.24f, -0.62f, 0.02f), Hi(0.27f, 0.62f, 1.62f);

    // Skin that shows: arms below the sleeves, neck and, with shorts, the legs.
    const float Sleeve = Jacket >= 2 ? 0.535f : (Jacket == 1 ? 0.20f : 0.17f);
    Polygonise(M, Body, [&](const F3& Q)
        {
            float Along = 0.f;
            float Show = 1.f;
            if (OnArm(P, Q, Along)) { Show = FMath::Max(Sleeve - 0.015f - Along, Along - (L.Gloves % 3 == 0 ? 0.530f : 0.512f)); } // the hand mesh takes over
            else if (Q.Z > 1.43f) { Show = 1.43f - Q.Z; } // runs under the neckline
            if (bShorts) { Show = FMath::Min(Show, Band(Q.Z, 0.19f, 0.60f)); }
            return FMath::Max3(Body.Eval(Q) + 0.0022f * FMath::SmoothStep(1.540f, 1.556f, float(Q.Z)), Show, float(Q.Z) - 1.57f);
        },
        Lo, Hi, 0.0115f, SecSkin);

    // Upper garment.
    const float Offset = Jacket == 2 ? 0.020f : (Jacket == 3 ? 0.013f : 0.007f);
    const float Waist = Jacket == 2 ? 0.945f : 1.02f;
    Polygonise(M, Body, [&](const F3& Q)
        {
            const float Fold = (Jacket >= 2 ? 0.0011f : 0.0005f) * FMath::Sin(Q.Z * 75.f + Q.Y * 25.f) * FMath::Sin(Q.Y * 35.f + Q.X * 45.f);
            // Never closer than 4 mm to the body, or the skin shows through the folds.
            const float D = Body.Eval(Q) - FMath::Max(Offset + Fold + Wrinkle(P, Q, Jacket >= 2) * (Jacket == 1 ? 0.6f : 1.f), 0.004f);
            return FMath::Max(D, TopClip(P, Q, Sleeve, bOveralls ? 0.99f : Waist, 0.064f * P.Girth + 0.005f));
        },
        Lo, Hi, 0.0105f, Jacket == 1 ? SecUnder : SecTop); // shirt under the vest
    if (Jacket >= 2) // zip
    {
        CutSection(M, SecTop, SecDark, [](const F3& C)
            { return FMath::Max3(0.05f - C.X, FMath::Abs(C.Y) - 0.0075f, 1.0f - C.Z); });
    }
    if (Jacket >= 2) // collar
    {
        TArray<F3> Ring;
        for (int32 I = 0; I <= 16; ++I)
        {
            const float A = FMath::Lerp(0.35f, 2.f * UE_PI - 0.35f, I / 16.f);
            const float R = 0.066f * P.Girth + 0.006f;
            Ring.Add(F3(0.002f + R * FMath::Cos(A), R * FMath::Sin(A), 1.500f - 0.015f * FMath::Cos(A)));
        }
        AddTube(M, SecTop, Ring, Jacket == 2 ? 0.014f : 0.009f, Neck, 8);
    }
    if (Jacket == 1) // hi-vis vest with reflective bands
    {
        Polygonise(M, Body, [&](const F3& Q)
            {
                float D = Body.Eval(Q) - 0.019f;
                D = FMath::Max(D, Band(Q.Z, 1.015f, 1.50f));
                D = FMath::Max(D, FMath::Abs(Q.Y) - 0.168f * P.Shoulder * P.Girth);
                D = FMath::Max(D, FVector2f(Q.X - 0.004f, Q.Y).Size() < 0.075f && Q.Z > 1.44f ? 0.075f - FVector2f(Q.X - 0.004f, Q.Y).Size() : -1.f);
                if (Q.X > 0.03f && Q.Z > 1.36f) { D = FMath::Max(D, (Q.Z - 1.36f) * 0.55f - FMath::Abs(Q.Y)); } // V neck
                return D;
            },
            Lo, Hi, 0.0095f, SecTop);
        CutSection(M, SecTop, SecReflective, [](const F3& C)
            {
                const float Bands = FMath::Min(Band(C.Z, 1.095f, 1.145f), Band(C.Z, 1.200f, 1.245f));
                const float Straps = FMath::Max(1.245f - C.Z, FMath::Abs(FMath::Abs(C.Y) - 0.100f) - 0.022f);
                return FMath::Min(Bands, Straps);
            });
        CutSection(M, SecTop, SecDark, [](const F3& C) { return FMath::Max(0.07f - C.X, FMath::Abs(C.Y) - 0.006f); });
        // The shirt under the vest is never seen: drop it, so it cannot poke through.
        FPart& Shirt = M.Parts[SecUnder];
        const auto Covered = [&P](const F3& Q)
        {
            if (Q.Z < 1.035f || Q.Z > 1.47f || FMath::Abs(Q.Y) > 0.168f * P.Shoulder * P.Girth - 0.02f) { return false; }
            if (FVector2f(Q.X - 0.004f, Q.Y).Size() < 0.09f && Q.Z > 1.42f) { return false; }
            return !(Q.X > 0.02f && Q.Z > 1.34f && FMath::Abs(Q.Y) < (Q.Z - 1.34f) * 0.55f + 0.015f);
        };
        TArray<int32> Kept;
        for (int32 T = 0; T + 2 < Shirt.Tri.Num(); T += 3)
        {
            const int32 A = Shirt.Tri[T], B = Shirt.Tri[T + 1], C = Shirt.Tri[T + 2];
            if (!(Covered(Shirt.Pos[A]) && Covered(Shirt.Pos[B]) && Covered(Shirt.Pos[C]))) { Kept.Add(A); Kept.Add(B); Kept.Add(C); }
        }
        Shirt.Tri = MoveTemp(Kept);
    }

    // Trousers (overalls use the upper garment colour and keep the trouser colour for pockets).
    FField Cloth = Body;
    Cloth.Prims.RemoveAll([](const FPrim& Prim) { return Prim.Bone >= ClavL && Prim.Bone <= ThumbR; });
    const float TOff = Trousers == 1 ? 0.017f : 0.010f;
    const float Hem = bShorts ? 0.555f : 0.155f;
    Polygonise(M, Body, [&](const F3& Q)
        {
            const float Gather = Wrinkle(P, Q, false) - 0.0005f * FMath::Sin(Q.Z * 70.f + Q.X * 30.f) * FMath::Sin(Q.Y * 40.f);
            // Flat at the waist, where the upper garment lies over it.
            const float Loose = FMath::Clamp((1.04f - Q.Z) / 0.08f, 0.f, 1.f);
            float D = Cloth.Eval(Q) - FMath::Max(FMath::Min(TOff + (bOveralls ? 0.002f : 0.f) + Gather * Loose, Q.Z > 0.98f ? 0.011f : 1.f), 0.005f);
            // Below the knee the leg of the trousers hangs straight.
            const int32 S = Q.Y < 0.f ? 0 : 1;
            if (!bShorts && Q.Z < 0.50f)
            {
                const float Tube = FVector2f(Q.X - P.Ankle[S].X, Q.Y - P.Ankle[S].Y).Size() - (Trousers == 1 ? 0.066f : 0.058f) * P.Limb;
                D = FMath::Min(D, FMath::Max(Tube, Q.Z - 0.50f));
            }
            return FMath::Max(D, Band(Q.Z, Hem, bOveralls ? 1.01f : 1.065f));
        },
        F3(-0.24f, -0.29f, 0.14f), F3(0.24f, 0.29f, 1.09f), 0.0105f, SecTrousers);
    if (!bOveralls) // belt
    {
        CutSection(M, SecTrousers, SecDark, [](const F3& C) { return 1.028f - C.Z; });
    }
    if (Trousers == 0) // pocket stitching
    {
        CutSection(M, SecTrousers, SecUnder, [](const F3& C)
            { return FMath::Max3(-C.X, 0.93f - C.Z, FMath::Abs(FMath::Abs(C.Y) - 0.11f) - 0.004f); });
    }
    if (Trousers == 1) // knee pads
    {
        CutSection(M, SecTrousers, SecDark, [](const F3& C) { return FMath::Max(0.04f - C.X, Band(C.Z, 0.455f, 0.565f)); });
    }
    if (bOveralls)
    {
        CutSection(M, SecTrousers, SecTop, [](const F3&) { return -1.f; });
    }
    if (Trousers == 1 || bOveralls) // cargo pockets
    {
        for (int32 S = 0; S < 2; ++S)
        {
            const float Y = S == 0 ? -1.f : 1.f;
            const float Off = 0.064f * P.Limb + TOff - 0.010f;
            FField Pocket;
            Pocket.Box(F3(0.0f, Y * (0.103f + Off), 0.66f), F3(0.050f, 0.016f, 0.075f), 0.012f, ThighL + S * LegStride);
            const F3 C(0.0f, Y * (0.103f + Off), 0.66f);
            Polygonise(M, Pocket, [&Pocket](const F3& Q) { return Pocket.Eval(Q); }, C - F3(0.08f, 0.05f, 0.1f), C + F3(0.08f, 0.05f, 0.1f), 0.010f, SecTrousers);
        }
    }

    // Boots and soles.
    for (int32 S = 0; S < 2; ++S)
    {
        const FField Boot = BootField(P, S);
        const F3 C(0.04f, P.Ankle[S].Y, 0.11f);
        Polygonise(M, Boot, [&Boot](const F3& Q)
            {
                const float Sole = FMath::Max(Boot.Eval(Q) - 0.008f, Band(Q.Z, 0.0f, 0.028f));
                return FMath::Min(FMath::Max(Boot.Eval(Q), 0.018f - Q.Z), Sole);
            },
            C - F3(0.17f, 0.085f, 0.125f), C + F3(0.17f, 0.085f, 0.135f), 0.0075f, SecBoots);
        for (int32 Lace = 0; Lace < 4; ++Lace)
        {
            const float X = 0.040f + 0.018f * Lace, Z = 0.112f - 0.012f * Lace;
            AddTube(M, SecDark, { F3(X, C.Y - 0.028f, Z - 0.008f), F3(X + 0.006f, C.Y, Z + 0.004f), F3(X, C.Y + 0.028f, Z - 0.008f) },
                    0.0035f, FootL + S * LegStride, 5);
        }
    }
}

void CutBoots(FModel& M)
{
    CutSection(M, SecBoots, SecDark, [](const F3& Q) { return FMath::Min(Q.Z - 0.028f, 0.2f - Q.Z); });
}

// A grid swept round the head: column A of Cols (closed), Profile gives the points of one column from one end to
// the other. Normals come from the grid itself, so rims shade smoothly.
void AddSweep(FModel& M, ESection Section, int32 Cols, TFunctionRef<void(float, TArray<F3>&)> Profile)
{
    TArray<F3> Grid, Column;
    int32 Rows = 0;
    for (int32 A = 0; A < Cols; ++A)
    {
        Column.Reset();
        Profile(2.f * UE_PI * A / Cols, Column);
        Rows = Column.Num();
        Grid.Append(Column);
    }
    FPart& Part = M.Parts[Section];
    const int32 First = Part.Pos.Num();
    for (int32 A = 0; A < Cols; ++A)
    {
        for (int32 R = 0; R < Rows; ++R)
        {
            const F3 Around = Grid[((A + 1) % Cols) * Rows + R] - Grid[((A + Cols - 1) % Cols) * Rows + R];
            const F3 Along = Grid[A * Rows + FMath::Min(R + 1, Rows - 1)] - Grid[A * Rows + FMath::Max(R - 1, 0)];
            const F3 N = F3::CrossProduct(Along, Around).GetSafeNormal(1e-12f, F3(0, 0, R < Rows / 2 ? 1.f : -1.f));
            AddVertex(Part, Grid[A * Rows + R], N, Head, Head, 1.f);
        }
    }
    for (int32 A = 0; A < Cols; ++A)
    {
        for (int32 R = 0; R + 1 < Rows; ++R)
        {
            const int32 I = First + A * Rows + R, J = First + ((A + 1) % Cols) * Rows + R;
            AddTri(Part, I, J, J + 1);
            AddTri(Part, I, J + 1, I + 1);
        }
    }
}

// Closed hat shell with a thick rounded rim and a brim. RimZ and Brim (width) go by the angle from the front.
void AddHat(FModel& M, const F3& C, const F3& R, float Thick, TFunctionRef<float(float)> RimZ, TFunctionRef<float(float)> Brim,
            float Droop, float BrimThick)
{
    constexpr int32 Cols = 56, Steps = 12;
    auto Dome = [&](float A, float Elev, float Inset)
    {
        const F3 Rad = R - F3(Inset);
        return C + F3(Rad.X * FMath::Cos(Elev) * FMath::Cos(A), Rad.Y * FMath::Cos(Elev) * FMath::Sin(A), Rad.Z * FMath::Sin(Elev));
    };
    auto RimElev = [&](float A) { return FMath::Asin(FMath::Clamp((RimZ(A) - C.Z) / R.Z, -0.9f, 0.9f)); };
    AddSweep(M, SecHelmet, Cols, [&](float A, TArray<F3>& Out) // outer crown, rim, inner crown
    {
        const float E = RimElev(A);
        for (int32 I = 0; I <= Steps; ++I) { Out.Add(Dome(A, FMath::Lerp(UE_HALF_PI, E, float(I) / Steps), 0.f)); }
        Out.Add(Dome(A, E, Thick * 0.5f) - F3(0, 0, Thick * 0.5f));
        for (int32 I = 0; I <= Steps; ++I) { Out.Add(Dome(A, FMath::Lerp(E, UE_HALF_PI, float(I) / Steps), Thick)); }
    });
    AddSweep(M, SecHelmet, Cols, [&](float A, TArray<F3>& Out) // brim: top, rounded edge, underside, closed at the crown
    {
        const F3 Root = Dome(A, RimElev(A), Thick * 0.5f);
        const F3 Dir = F3(FMath::Cos(A) / R.X, FMath::Sin(A) / R.Y, 0.f).GetSafeNormal();
        const float W = Brim(A);
        const float T = FMath::Lerp(Thick * 0.6f, BrimThick, FMath::Clamp(W / 0.012f, 0.f, 1.f));
        auto Point = [&](float U, float Up)
        {
            return Root + Dir * (W * U) + F3(0, 0, Up - Droop * U * U * FMath::Clamp(W / 0.04f, 0.f, 1.f));
        };
        const F3 Lift(0, 0, 0);
        for (int32 I = 0; I <= 5; ++I) { Out.Add(Point(I / 5.f, T) + Lift); }
        Out.Add(Point(1.f, T * 0.5f) + Dir * (T * 0.5f));
        for (int32 I = 5; I >= 0; --I) { Out.Add(Point(I / 5.f, 0.f)); }
        Out.Add(Root + F3(0, 0, T * 0.5f) - Dir * (Thick * 0.4f));
        const F3 Start = Out[0];
        Out.Add(Start);
    });
}

void BuildHeadGear(const FTerraCharacterLook& L, FModel& M)
{
    const int32 Helmet = L.Helmet % 4, Glasses = L.Glasses % 3;
    FField H;
    H.Ball(F3(0, 0, 1.70f), F3(0.1f, 0.08f, 0.1f), Head);
    auto Make = [&](TFunctionRef<float(const F3&)> F, ESection S, float Cell)
    {
        Polygonise(M, H, F, F3(-0.19f, -0.17f, 1.55f), F3(0.23f, 0.17f, 1.87f), Cell, S);
    };
    auto Ellipsoid = [](const F3& Q, const F3& C, const F3& R)
    {
        FPrim P;
        P.Type = FPrim::Ellipsoid; P.A = C; P.R = R;
        return P.Distance(Q);
    };

    if (Helmet == 1) // hard hat: shell, brim all round and crest
    {
        const F3 C(0.f, 0, 1.726f), R(0.124f, 0.106f, 0.096f);
        AddHat(M, C, R, 0.006f, [](float) { return 1.733f; },
               [](float A) { return 0.014f + 0.018f * FMath::Square(FMath::Max(0.f, FMath::Cos(A))); }, 0.004f, 0.007f);
        TArray<F3> Crest;
        for (int32 I = 0; I <= 12; ++I)
        {
            const float E = FMath::Lerp(0.30f, UE_PI - 0.30f, I / 12.f);
            Crest.Add(C + F3(R.X * FMath::Cos(E), 0.f, R.Z * FMath::Sin(E)));
        }
        AddTube(M, SecHelmet, Crest, 0.009f, Head, 10);
        AddTube(M, SecDark, { F3(0.05f, -0.079f, 1.722f), F3(0.058f, -0.066f, 1.625f), F3(0.082f, -0.028f, 1.580f), F3(0.092f, 0, 1.573f),
                              F3(0.082f, 0.028f, 1.580f), F3(0.058f, 0.066f, 1.625f), F3(0.05f, 0.079f, 1.722f) }, 0.0032f, Head, 5);
    }
    else if (Helmet == 2) // cap
    {
        const F3 C(-0.003f, 0, 1.722f), R(0.114f, 0.092f, 0.081f);
        AddHat(M, C, R, 0.005f, [](float A) { return 1.732f + 0.012f * FMath::Max(0.f, -FMath::Cos(A)); },
               [](float A) { return 0.058f * FMath::SmoothStep(0.30f, 1.0f, FMath::Cos(A)); }, 0.010f, 0.0065f);
        AddSphereCap(M, SecHelmet, F3(-0.003f, 0, 1.800f), 0.0085f, -0.1f, 1.57f, UE_PI, Head);
    }
    else if (Helmet == 3) // motocross
    {
        auto Shell = [&](const F3& Q)
        {
            float D = Ellipsoid(Q, F3(0.002f, 0, 1.695f), F3(0.146f, 0.126f, 0.135f));
            const float Chin = Ellipsoid(Q, F3(0.095f, 0, 1.610f), F3(0.085f, 0.078f, 0.040f));
            D = FMath::Min(D, Chin);
            D = FMath::Max(D, -Ellipsoid(Q, F3(0.02f, 0, 1.68f), F3(0.118f, 0.102f, 0.108f))); // hollow
            const float Port = FMath::Max3(0.045f - Q.X, Band(Q.Z, 1.650f, 1.730f), FMath::Abs(Q.Y) - 0.082f);
            D = FMath::Max(D, -Port);
            return FMath::Max(D, 1.566f - 0.25f * FMath::Max(0.f, -Q.X) - Q.Z);
        };
        Make(Shell, SecHelmet, 0.0065f);
        Make([&](const F3& Q)
            {
                const float Peak = Ellipsoid(Q, F3(0.140f, 0, 1.800f + 0.35f * (Q.X - 0.14f)), F3(0.085f, 0.085f, 0.0105f));
                return FMath::Max(Peak, 0.085f - Q.X);
            }, SecHelmet, 0.0055f);
        AddTube(M, SecDark, { F3(0.170f, -0.040f, 1.612f), F3(0.182f, 0, 1.610f), F3(0.170f, 0.040f, 1.612f) }, 0.010f, Head, 8); // vent
        AddTube(M, SecDark, { F3(0.125f, -0.075f, 1.653f), F3(0.142f, 0, 1.650f), F3(0.125f, 0.075f, 1.653f) }, 0.006f, Head, 6); // port trim
        // Goggles over the port, strap round the shell.
        const int32 LensStart = M.Parts[SecLens].Pos.Num();
        AddSphereCap(M, SecLens, F3(0.055f, 0, 1.688f), 0.083f, -0.22f, 0.22f, 0.80f, Head, true);
        // Rounded ends and a notch for the nose.
        auto GoggleZ = [](float Y, float Z)
        {
            const float U = FMath::Square(FMath::Square(Y / 0.062f));
            float Out = 1.688f + (Z - 1.688f) * FMath::Sqrt(FMath::Max(0.12f, 1.f - 0.8f * U));
            if (Z < 1.688f) { Out += 0.012f * FMath::Exp(-FMath::Square(Y / 0.013f)); }
            return Out;
        };
        FPart& Lens = M.Parts[SecLens];
        for (int32 I = LensStart; I < Lens.Pos.Num(); ++I) { Lens.Pos[I].Z = GoggleZ(Lens.Pos[I].Y, Lens.Pos[I].Z); }
        TArray<F3> Frame;
        for (int32 Half = 0; Half < 2; ++Half)
        {
            for (int32 I = 0; I <= 14; ++I)
            {
                const float Az = FMath::Lerp(-0.80f, 0.80f, I / 14.f) * (Half ? -1.f : 1.f);
                const float El = Half ? -0.22f : 0.22f;
                const float Y = 0.0835f * FMath::Cos(El) * FMath::Sin(Az);
                Frame.Add(F3(0.055f + 0.0835f * FMath::Cos(El) * FMath::Cos(Az), Y, GoggleZ(Y, 1.688f + 0.083f * FMath::Sin(El))));
            }
        }
        const F3 Start = Frame[0];
        Frame.Add(Start);
        AddTube(M, SecDark, Frame, 0.0042f, Head, 6);
        for (const float Y : { -1.f, 1.f })
        {
            TArray<F3> Strap;
            for (int32 I = 0; I <= 10; ++I)
            {
                const float A = FMath::Lerp(0.72f, 3.05f, I / 10.f);
                Strap.Add(F3(0.002f + 0.147f * FMath::Cos(A), Y * 0.127f * FMath::Sin(A), 1.694f));
            }
            AddTube(M, SecDark, Strap, 0.008f, Head, 6);
        }
    }

    if (Glasses != 0 && Helmet != 3)
    {
        const bool bSun = Glasses == 2;
        const float RY = bSun ? 0.026f : 0.025f, RZ = bSun ? 0.0180f : 0.0165f;
        for (const float Y : { -1.f, 1.f })
        {
            TArray<F3> Rim;
            for (int32 I = 0; I <= 18; ++I)
            {
                const float A = 2.f * UE_PI * I / 18.f;
                const float DY = RY * FMath::Cos(A);
                Rim.Add(F3(0.1045f - 0.010f * FMath::Square((Y * 0.033f + DY) / 0.06f), Y * 0.033f + DY, 1.681f + RZ * FMath::Sin(A)));
            }
            AddTube(M, bSun ? SecDark : SecReflective, Rim, bSun ? 0.0024f : 0.0016f, Head, 5);
            AddTube(M, SecDark, { F3(0.0955f, Y * 0.058f, 1.686f), F3(0.05f, Y * 0.083f, 1.688f), F3(-0.005f, Y * 0.090f, 1.695f), F3(-0.025f, Y * 0.085f, 1.665f) }, 0.0022f, Head, 5);
            if (bSun) // tinted lens
            {
                FPart& Part = M.Parts[SecDark];
                const int32 First = Part.Pos.Num();
                AddSphereDisc(M, SecDark, F3(0.1035f - 0.06f, Y * 0.033f, 1.681f), 0.06f, 0.40f, Head);
                for (int32 I = First; I < Part.Pos.Num(); ++I) // squash the disc into the rim
                {
                    Part.Pos[I].Z = 1.681f + (Part.Pos[I].Z - 1.681f) * (RZ / 0.0235f);
                }
            }
        }
        AddTube(M, SecDark, { F3(0.1045f, -0.009f, 1.686f), F3(0.112f, 0, 1.691f), F3(0.1045f, 0.009f, 1.686f) }, 0.0022f, Head, 5);
    }
}
// A slightly larger head, as in animated films: everything carried by the head grows about the top of the neck.
void EnlargeHead(FModel& M)
{
    const F3 Pivot(0.f, 0.f, 1.575f);
    constexpr float Grow = 0.08f;
    for (FPart& Part : M.Parts)
    {
        for (int32 I = 0; I < Part.Pos.Num(); ++I)
        {
            const float W = (Part.B0[I] == Head || Part.B0[I] >= EyeL ? Part.W0[I] : 0.f) +
                            (Part.B1[I] == Head || Part.B1[I] >= EyeL ? 1.f - Part.W0[I] : 0.f);
            Part.Pos[I] += (Part.Pos[I] - Pivot) * (Grow * W);
        }
    }
    for (int32 B = EyeL; B <= LidR; ++B) { M.Bones[B].Pos += (M.Bones[B].Pos - Pivot) * Grow; }
}
} // namespace

void Build(const FTerraCharacterLook& Look, FModel& Out)
{
    Out = FModel();
    const FProportions P = Measure(Look);
    SetBones(P, Out);
    BuildHead(P, Out);
    BuildHair(Look, P, Out);
    BuildBeard(Look, P, Out);
    BuildHands(Look, P, Out);
    BuildClothes(Look, P, Out);
    CutBoots(Out);
    BuildHeadGear(Look, Out);
    Finalize(Out);
    PaintStubble(Look, Out);
    EnlargeHead(Out);

    Out.Scale = FMath::Clamp(Look.Height, 1.5f, 2.1f) / 1.78f;
    for (FBone& B : Out.Bones) { B.Pos *= Out.Scale; }
    for (FPart& Part : Out.Parts)
    {
        for (F3& Q : Part.Pos) { Q *= Out.Scale; }
    }
    BuildLods(Out);
}

uint32 ShapeHash(const FTerraCharacterLook& L)
{
    uint32 H = GetTypeHash(0); // height only scales the model, see Rescale
    for (const int32 Value : { int32(L.Body), FMath::RoundToInt(L.Build * 50.f), int32(L.Hair), int32(L.Beard), int32(L.Helmet),
                               int32(L.Jacket), int32(L.Trousers), int32(L.Gloves), int32(L.Glasses) })
    {
        H = HashCombine(H, GetTypeHash(Value));
    }
    return H;
}
void Rescale(FModel& M, float Height)
{
    const float Wanted = FMath::Clamp(Height, 1.5f, 2.1f) / 1.78f;
    const float Ratio = Wanted / M.Scale;
    M.Scale = Wanted;
    for (FBone& B : M.Bones) { B.Pos *= Ratio; }
    for (FPart& Part : M.Parts)
    {
        for (F3& Q : Part.Pos) { Q *= Ratio; }
    }
    BuildLods(M);
}
} // namespace TerraHuman
