// Front end and wheels of the motocross bike: bars, clamps, upside-down fork, front mudguard, spoked wheels with knobbly tyres.
// Bars and Legs are in the space of the steering head: origin in its middle, Z up along the raked axis, X ahead.
#include "Vehicles/TerraBikeShapes.h"

using terra::EPart;
using namespace terra::bike;

namespace TerraParts
{
namespace Moto
{
constexpr float LegY = 0.108f; // of the fork legs

// Tread block with a chamfered top. Half: along the tyre, across it, height above the carcass.
static void Knob(FTerraMesh& M, const V3& Foot, const V3& Half, const FQuat4f& Rot)
{
    const auto At = [&](float Sx, float Sy, float K, float Z) { return Foot + Rot.RotateVector(V3(Sx * Half.X * K, Sy * Half.Y * K, Z * Half.Z)); };
    TArray<V3> G;
    const float Rows[4][2] = { { 1.22f, -0.35f }, { 1.02f, 0.12f }, { 0.94f, 0.86f }, { 0.80f, 1.f } }; // width, height
    for (const auto& R : Rows)
    {
        for (int32 C = 0; C <= 4; ++C) { const int32 K = C % 4; G.Add(At(K == 0 || K == 3 ? -1.f : 1.f, K < 2 ? -1.f : 1.f, R[0], R[1])); }
    }
    for (int32 C = 0; C <= 4; ++C) { G.Add(At(0.f, 0.f, 0.f, 1.f)); }
    M.Skin(G, 5, Foot);
}

void Tyre(FTerraMesh& M, FTerraMesh& D, int32 Which)
{
    const bool bRear = Which == 1;
    const float R = kRadius[Which], Rc = kRound[Which], High = bRear ? 0.0165f : 0.0135f, Low = Rc - High, Cz = R - Rc, Rf = bRear ? 0.249f : 0.274f;
    // Carcass: bead on the rim, bulging wall with two moulded ribs, round crown under the knobs.
    M.Mat = ETerraMat::Rubber;
    TArray<V2> Half = bRear ? TArray<V2>{ V2(0.024f, Rf - 0.004f), V2(0.031f, Rf + 0.004f), V2(0.041f, Rf + 0.010f), V2(0.043f, Rf + 0.0105f), V2(0.0435f, Rf + 0.0135f), V2(0.0490f, Rf + 0.017f), V2(0.0525f, Rf + 0.024f) }
                            : TArray<V2>{ V2(0.018f, Rf - 0.004f), V2(0.024f, Rf + 0.003f), V2(0.030f, Rf + 0.008f), V2(0.0315f, Rf + 0.0085f), V2(0.032f, Rf + 0.011f), V2(0.0350f, Rf + 0.016f), V2(0.0370f, Rf + 0.023f) };
    for (float A : { 78.f, 62.f, 46.f, 30.f, 15.f }) { const float K = FMath::DegreesToRadians(A); Half.Add(V2(FMath::Sin(K) * Low, Cz + FMath::Cos(K) * Low)); }
    TArray<V2> P;
    for (const V2& Q : Half) { P.Add(V2(-Q.X, Q.Y)); }
    P.Add(V2(0.f, Cz + Low));
    for (int32 I = Half.Num() - 1; I >= 0; --I) { P.Add(Half[I]); }
    M.Lathe(P, 72);
    // Blocks: pairs in the middle, half-side blocks between them, shoulder blocks at the edge.
    struct FBlock { float Angle, Long, Wide; };
    const TArray<FBlock> Even = bRear ? TArray<FBlock>{ { 0.205f, 0.0085f, 0.0105f }, { 0.93f, 0.0125f, 0.0090f } } : TArray<FBlock>{ { 0.215f, 0.0075f, 0.0078f }, { 1.00f, 0.0105f, 0.0068f } };
    const TArray<FBlock> Odd = bRear ? TArray<FBlock>{ { 0.f, 0.0080f, 0.0105f }, { 0.55f, 0.0095f, 0.0115f } } : TArray<FBlock>{ { 0.f, 0.0070f, 0.0100f }, { 0.60f, 0.0085f, 0.0085f } };
    const int32 N = bRear ? 40 : 44;
    for (int32 I = 0; I < N; ++I)
    {
        const FQuat4f Around(V3(0.f, 1.f, 0.f), -2.f * UE_PI * (float(I) + 0.5f) / float(N)); // turns Z towards X
        for (const FBlock& B : (I & 1) ? Odd : Even)
        {
            for (float S : { -1.f, 1.f })
            {
                if (B.Angle == 0.f && S < 0.f) { continue; }
                const V3 Foot(0.f, S * FMath::Sin(B.Angle) * Low, Cz + FMath::Cos(B.Angle) * Low);
                Knob(M, Around.RotateVector(Foot), V3(B.Long, B.Wide, High), Around * FQuat4f(V3(1.f, 0.f, 0.f), -S * B.Angle));
            }
        }
    }
    // Rim: flanges, well, spoke ring.
    const float W = bRear ? 0.028f : 0.021f;
    M.Mat = ETerraMat::Frame;
    M.Lathe({ V2(-W, Rf - 0.013f), V2(-W, Rf + 0.003f), V2(-W + 0.004f, Rf + 0.004f), V2(-W + 0.006f, Rf - 0.004f), V2(W - 0.006f, Rf - 0.004f), V2(W - 0.004f, Rf + 0.004f), V2(W, Rf + 0.003f), V2(W, Rf - 0.013f),
              V2(W * 0.72f, Rf - 0.017f), V2(W * 0.45f, Rf - 0.024f), V2(-W * 0.45f, Rf - 0.024f), V2(-W * 0.72f, Rf - 0.017f), V2(-W, Rf - 0.013f) }, 72);
    // Hub: narrow waist between two spoke flanges, anodised.
    const float Fy = bRear ? 0.034f : 0.030f, Fr = bRear ? 0.036f : 0.028f;
    M.Mat = ETerraMat::BrakeLamp;
    M.Lathe({ V2(-Fy - 0.016f, 0.f), V2(-Fy - 0.016f, Fr * 0.72f), V2(-Fy - 0.006f, Fr * 0.76f), V2(-Fy - 0.004f, Fr), V2(-Fy + 0.003f, Fr), V2(-Fy + 0.008f, Fr * 0.70f), V2(-Fy * 0.4f, Fr * 0.56f), V2(Fy * 0.4f, Fr * 0.56f), V2(Fy - 0.008f, Fr * 0.70f),
              V2(Fy - 0.003f, Fr), V2(Fy + 0.004f, Fr), V2(Fy + 0.006f, Fr * 0.76f), V2(Fy + 0.016f, Fr * 0.72f), V2(Fy + 0.016f, 0.f) }, 36);
    // 36 crossed spokes with their nipples.
    for (int32 I = 0; I < 36; ++I)
    {
        const float A = 2.f * UE_PI * float(I) / 36.f, B = A + ((I & 2) ? 0.95f : -0.95f), S = (I & 1) ? 1.f : -1.f;
        const V3 In(FMath::Cos(B) * (Fr - 0.004f), S * (Fy + ((I & 2) ? 0.003f : -0.003f)), FMath::Sin(B) * (Fr - 0.004f)), Out(FMath::Cos(A) * (Rf - 0.021f), S * W * 0.18f, FMath::Sin(A) * (Rf - 0.021f)), Dir = (Out - In).GetSafeNormal();
        M.Mat = ETerraMat::Chrome;
        M.Cylinder(In, Out, 0.0020f, 6, 0.f);
        D.Mat = ETerraMat::Chrome;
        D.Cylinder(Out - Dir * 0.013f, Out + Dir * 0.002f, 0.0034f, 6, 0.0006f);
    }
    // Rim lock and valve.
    D.Mat = ETerraMat::Chrome;
    D.Cylinder(V3(0.f, 0.f, Rf - 0.055f), V3(0.f, 0.f, Rf - 0.018f), 0.0035f, 8, 0.f);
    D.Cylinder(V3(0.f, 0.f, Rf - 0.030f), V3(0.f, 0.f, Rf - 0.022f), 0.0075f, 6, 0.001f);
    D.Cylinder(V3(0.f, 0.f, -Rf + 0.050f), V3(0.f, 0.f, -Rf + 0.018f), 0.0028f, 8, 0.f);
    // Wave disc on its carrier: left in front, right behind.
    const float Yd = bRear ? 0.062f : -0.062f, Ro = bRear ? 0.120f : 0.135f, Ri = Ro - 0.034f;
    TArray<V3> Disc;
    for (int32 I = 0; I <= 144; ++I)
    {
        const float A = 2.f * UE_PI * float(I % 144) / 144.f, Wave = 0.0032f * FMath::Cos(12.f * A);
        for (float Rr : { Ri + Wave, 0.5f * (Ri + Ro), Ro + Wave }) { Disc.Add(V3(FMath::Cos(A) * Rr, Yd, FMath::Sin(A) * Rr)); }
    }
    M.Mat = ETerraMat::Chrome;
    M.Sheet(Disc, 3, 0.0034f);
    for (int32 I = 0; I < 6; ++I)
    {
        const float A = 2.f * UE_PI * float(I) / 6.f;
        const V3 In(FMath::Cos(A - 0.25f) * 0.020f, Yd, FMath::Sin(A - 0.25f) * 0.020f), Out(FMath::Cos(A) * (Ri + 0.006f), Yd, FMath::Sin(A) * (Ri + 0.006f));
        M.Mat = ETerraMat::Chrome;
        M.Strut(In, Out, V3(0.f, 1.f, 0.f), 0.0062f, 0.0016f, 0.0005f);
        D.Mat = ETerraMat::Steel;
        D.Cylinder(V3(FMath::Cos(A) * 0.031f, Yd - 0.004f, FMath::Sin(A) * 0.031f), V3(FMath::Cos(A) * 0.031f, Yd + 0.004f, FMath::Sin(A) * 0.031f), 0.0042f, 6, 0.0008f);
    }
    D.Mat = ETerraMat::Interior;
    for (int32 I = 0; I < 48; ++I) // drillings
    {
        const float A = 2.f * UE_PI * float(I) / 48.f, Rr = Ri + 0.009f + 0.0085f * float(I % 3);
        D.Cylinder(V3(FMath::Cos(A) * Rr, Yd - 0.00205f, FMath::Sin(A) * Rr), V3(FMath::Cos(A) * Rr, Yd + 0.00205f, FMath::Sin(A) * Rr), 0.0028f, 8, 0.f);
    }
    if (bRear) // sprocket with lightening holes
    {
        TArray<V3> G;
        for (int32 I = 0; I <= 196; ++I)
        {
            const float A = 2.f * UE_PI * float(I % 196) / 196.f, Tooth = (I & 3) == 0 ? 0.0055f : ((I & 3) == 2 ? -0.0045f : 0.f);
            for (float Rr : { 0.088f + 0.003f * FMath::Cos(8.f * A), 0.106f, RearCog + Tooth }) { G.Add(V3(FMath::Cos(A) * Rr, ChainY, FMath::Sin(A) * Rr)); }
        }
        M.Mat = ETerraMat::BrakeLamp;
        M.Sheet(G, 3, 0.0052f);
        for (int32 I = 0; I < 8; ++I) { const float A = 2.f * UE_PI * float(I) / 8.f; M.Strut(V3(FMath::Cos(A + 0.22f) * 0.036f, ChainY, FMath::Sin(A + 0.22f) * 0.036f), V3(FMath::Cos(A) * 0.092f, ChainY, FMath::Sin(A) * 0.092f), V3(0.f, 1.f, 0.f), 0.0085f, 0.0026f, 0.0008f); }
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.f, -0.082f, 0.f), V3(0.f, -0.046f, 0.f), 0.045f, 28, 0.004f);
        D.Mat = ETerraMat::Steel;
        D.Bolts(V3(0.f, ChainY - 0.0026f, 0.f), 0.039f, 6, 0.0050f, -1.f);
    }
    // Earth caked between the blocks and along the walls.
    for (float S : { -1.f, 1.f })
    {
        M.Mud([&](float U, float T, V3& Q, V3& Nn, float& B) {
            const float A = 2.f * UE_PI * U, K = FMath::Lerp(1.45f, 0.35f, T);
            const V3 Radial(FMath::Cos(A), 0.f, FMath::Sin(A));
            Nn = Radial * FMath::Cos(K) + V3(0.f, S * FMath::Sin(K), 0.f);
            Q = Radial * Cz + Nn * Low;
            B = 0.02f; }, 110, 8, 0.0055f);
    }
}

static void Clamp(FTerraMesh& M, FTerraMesh& D, float Z, float Thick, bool bTop)
{
    M.Mat = ETerraMat::Frame;
    TArray<V2> P = { V2(0.066f, -0.072f), V2(0.036f, -0.045f), V2(0.036f, 0.045f), V2(0.066f, 0.072f), V2(0.068f, 0.142f), V2(-0.014f, 0.142f), V2(-0.022f, 0.088f), V2(-0.034f, 0.032f), V2(-0.034f, -0.032f), V2(-0.022f, -0.088f), V2(-0.014f, -0.142f), V2(0.068f, -0.142f) };
    Flat(M, Rounded(P, 0.020f), Z - Thick, Z + Thick, 0.0045f);
    D.Mat = ETerraMat::Steel;
    for (float S : { -1.f, 1.f }) // pinch bolts
    {
        for (float X : bTop ? TArray<float>{ -0.004f } : TArray<float>{ -0.004f, 0.052f }) { D.Cylinder(V3(X, S * 0.146f, Z), V3(X, S * 0.139f, Z), 0.0062f, 6, 0.001f); }
    }
}

void Bars(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    Clamp(M, D, -0.100f, 0.0165f, false);
    Clamp(M, D, 0.100f, 0.0130f, true);
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(0.f, 0.f, 0.112f), V3(0.f, 0.f, 0.124f), 0.0165f, 6, 0.002f); // stem nut
    M.Cylinder(V3(0.f, 0.f, -0.10f), V3(0.f, 0.f, 0.112f), 0.0135f, 18, 0.f);
    for (float S : { -1.f, 1.f })
    {
        // Outer tubes: anodised, thicker between the clamps, dust seal at the lower end, cap with adjuster on top.
        M.Mat = ETerraMat::BrakeLamp;
        const FTerraMesh::FScope At(M, V3(kOffset, S * LegY, 0.f), FRotator3f(0.f, 0.f, -90.f));
        const FTerraMesh::FScope AtD(D, V3(kOffset, S * LegY, 0.f), FRotator3f(0.f, 0.f, -90.f)); // local Y runs up the leg
        M.Lathe({ V2(-0.405f, 0.0235f), V2(-0.405f, 0.0290f), V2(-0.398f, 0.0300f), V2(-0.345f, 0.0300f), V2(-0.335f, 0.0285f), V2(-0.150f, 0.0285f), V2(-0.135f, 0.0300f), V2(0.128f, 0.0300f), V2(0.131f, 0.0290f), V2(0.131f, 0.f) }, 32);
        M.Mat = ETerraMat::Rubber;
        M.Lathe({ V2(-0.420f, 0.0236f), V2(-0.420f, 0.0275f), V2(-0.405f, 0.0290f), V2(-0.404f, 0.0236f) }, 28);
        M.Mat = ETerraMat::Frame;
        M.Lathe({ V2(0.131f, 0.0270f), V2(0.138f, 0.0262f), V2(0.139f, 0.0160f), V2(0.139f, 0.f) }, 24);
        D.Mat = ETerraMat::Steel;
        D.Lathe({ V2(0.138f, 0.0105f), V2(0.146f, 0.0098f), V2(0.147f, 0.f) }, 6);
    }
    // Bar mounts: risers with split clamps, tapered bar, pad with the small screen.
    M.Mat = ETerraMat::Frame;
    for (float S : { -1.f, 1.f })
    {
        const FTerraMesh::FScope At(M, V3(-0.004f, S * 0.042f, 0.f));
        M.Prism(Rounded({ V2(-0.021f, 0.110f), V2(0.021f, 0.110f), V2(0.019f, 0.182f), V2(-0.019f, 0.182f) }, 0.010f), -0.014f, 0.014f, 0.003f);
        D.Mat = ETerraMat::Steel;
        for (float X : { -0.014f, 0.014f }) { D.Cylinder(V3(X - 0.004f, S * 0.042f, 0.181f), V3(X - 0.004f, S * 0.042f, 0.187f), 0.0045f, 8, 0.001f); }
    }
    // Height 1.27 m at the ends, 0.82 m wide, swept back 5 cm.
    const TArray<V3> Way = { V3(-0.056f, -0.410f, 0.262f), V3(-0.030f, -0.300f, 0.268f), V3(-0.016f, -0.235f, 0.262f), V3(-0.004f, -0.160f, 0.205f), V3(-0.004f, -0.080f, 0.166f), V3(-0.004f, 0.f, 0.163f), V3(-0.004f, 0.080f, 0.166f), V3(-0.004f, 0.160f, 0.205f), V3(-0.016f, 0.235f, 0.262f), V3(-0.030f, 0.300f, 0.268f), V3(-0.056f, 0.410f, 0.262f) };
    const TArray<V3> Thick = { V3(0.0112f, 0.0112f, 2.f), V3(0.0112f, 0.0112f, 2.f), V3(0.0112f, 0.0112f, 2.f), V3(0.0125f, 0.0125f, 2.f), V3(0.0143f, 0.0143f, 2.f), V3(0.0143f, 0.0143f, 2.f), V3(0.0143f, 0.0143f, 2.f), V3(0.0125f, 0.0125f, 2.f), V3(0.0112f, 0.0112f, 2.f), V3(0.0112f, 0.0112f, 2.f), V3(0.0112f, 0.0112f, 2.f) };
    M.Mat = ETerraMat::Frame;
    Sweep(M, Way, Thick, 60, 18, V3(1.f, 0.f, 0.f));
    M.Mat = ETerraMat::Interior;
    Sweep(M, { V3(-0.004f, -0.088f, 0.192f), V3(-0.004f, -0.070f, 0.196f), V3(-0.004f, 0.070f, 0.196f), V3(-0.004f, 0.088f, 0.192f) }, { V3(0.030f, 0.020f, 3.2f), V3(0.036f, 0.026f, 3.4f), V3(0.036f, 0.026f, 3.4f), V3(0.030f, 0.020f, 3.2f) }, 14, 26, V3(0.f, 0.f, 1.f));
    // Screen in a housing on the pad, facing the rider.
    {
        const FTerraMesh::FScope At(M, V3(-0.010f, 0.f, 0.222f), FRotator3f(28.f, 0.f, 0.f));
        Flat(M, Oval(0.033f, 0.054f, 0.010f), -0.012f, 0.004f, 0.003f);
    }
    for (int32 I = 0; I < 2; ++I)
    {
        const float S = I == 0 ? -1.f : 1.f;
        const auto On = [&](float Y) { float T = 0.95f; for (int32 K = 0; K < 24; ++K) { const V3 P = Curve(Way, T); T = FMath::Clamp(T - (P.Y - Y) * 0.9f, 0.5f, 1.f); } V3 P = Curve(Way, T); P.Y *= S; return P; }; // point of the bar at a distance from the middle
        const V3 A = On(0.285f), B = On(0.408f), Dir = (B - A).GetSafeNormal();
        // Grip: donut, half waffle ribs, end flange.
        M.Mat = ETerraMat::Rubber;
        TArray<V3> G, Z;
        for (int32 K = 0; K <= 24; ++K) { G.Add(FMath::Lerp(A, B, float(K) / 24.f)); const float Rr = 0.0152f + ((K & 1) ? 0.0010f : 0.f); Z.Add(V3(Rr, Rr, 2.f)); }
        Sweep(M, G, Z, 48, 18, V3(1.f, 0.f, 0.f));
        M.Cylinder(A - Dir * 0.004f, A + Dir * 0.004f, 0.0255f, 24, 0.0018f);
        M.Cylinder(B - Dir * 0.002f, B + Dir * 0.004f, 0.0200f, 24, 0.0015f);
        // Perch of the lever, with the switch beside it.
        const V3 Perch = On(0.222f), Ahead = (V3(1.f, 0.f, -0.18f) - Dir * V3(1.f, 0.f, -0.18f).Dot(Dir)).GetSafeNormal();
        M.Mat = ETerraMat::Steel;
        M.Cylinder(Perch - Dir * 0.012f, Perch + Dir * 0.012f, 0.0185f, 20, 0.002f);
        const V3 Pin = Perch + Ahead * 0.038f + Dir * 0.008f;
        Sweep(M, { Perch + Ahead * 0.008f, Perch + Ahead * 0.024f + Dir * 0.003f, Pin }, { V3(0.010f, 0.012f, 3.f), V3(0.009f, 0.012f, 3.f), V3(0.0085f, 0.012f, 3.f) }, 6, 14, Dir);
        if (S > 0.f) // master cylinder with its reservoir and the throttle housing with two cables
        {
            Sweep(M, { Perch + Ahead * 0.030f - Dir * 0.050f, Perch + Ahead * 0.034f - Dir * 0.002f }, { V3(0.0105f, 0.0105f, 2.4f), V3(0.0110f, 0.0110f, 2.4f) }, 4, 16, Ahead);
            const FTerraMesh::FScope At(M, Perch + Ahead * 0.030f - Dir * 0.030f, FRotator3f(-12.f, 8.f, 0.f));
            Flat(M, Oval(0.016f, 0.027f, 0.007f), 0.002f, 0.026f, 0.002f);
            M.Mat = ETerraMat::Interior;
            Flat(M, Oval(0.0175f, 0.0285f, 0.007f), 0.0255f, 0.031f, 0.0015f);
        }
        M.Mat = ETerraMat::Interior;
        if (S > 0.f)
        {
            M.Cylinder(A - Dir * 0.034f, A - Dir * 0.005f, 0.0225f, 22, 0.004f);
            Sweep(M, { A - Dir * 0.020f + V3(0.f, 0.f, -0.018f), A - Dir * 0.026f + V3(0.022f, 0.f, -0.030f) }, { V3(0.009f, 0.011f, 3.f), V3(0.006f, 0.009f, 3.f) }, 4, 12);
        }
        else
        {
            M.Cylinder(A - Dir * 0.030f, A - Dir * 0.014f, 0.0165f, 20, 0.002f); // stop button
            M.Mat = ETerraMat::Accent;
            M.Cylinder(A - Dir * 0.022f + V3(-0.012f, 0.f, 0.008f), A - Dir * 0.022f + V3(-0.019f, 0.f, 0.013f), 0.0055f, 14, 0.001f);
        }
        // The lever itself: slim forged blade with a ball end; the brake lever follows the brake.
        TUniquePtr<FTerraLever>& L = V.Levers.Add_GetRef(MakeUnique<FTerraLever>());
        L->Frame = EPart::Handlebar;
        L->Pivot = Pin;
        if (S > 0.f) { L->Turns.Add({ ETerraGive::Brake, V3(0.f, 0.f, 1.f), 13.f }); }
        L->Mesh.Fine = 1.2f;
        L->Mesh.GroundZ = 1.2f;
        L->Mesh.Mat = ETerraMat::Chrome;
        const V3 Tip = B - Dir * 0.004f + V3(0.050f, 0.f, -0.010f) - Pin;
        Sweep(L->Mesh, { V3::ZeroVector, Dir * 0.018f + V3(0.010f, 0.f, 0.f), Tip * 0.34f + V3(0.007f, 0.f, 0.f), Tip * 0.72f, Tip }, { V3(0.0085f, 0.0060f, 2.6f), V3(0.0072f, 0.0052f, 2.6f), V3(0.0058f, 0.0042f, 2.4f), V3(0.0060f, 0.0042f, 2.4f), V3(0.0072f, 0.0066f, 2.f) }, 26, 12, V3(0.f, 0.f, 1.f));
        L->Mesh.Mat = ETerraMat::Steel;
        L->Mesh.Cylinder(V3(0.f, 0.f, -0.013f), V3(0.f, 0.f, 0.013f), 0.0045f, 8, 0.001f);
        // Cables and hoses gather behind the number plate and go down beside the steering head, where turning hardly moves them.
        D.Mat = ETerraMat::Rubber;
        if (S > 0.f)
        {
            const V3 C0 = A - Dir * 0.026f + V3(0.022f, 0.f, -0.030f);
            for (float K : { 0.f, 0.009f }) { Pipe(D, { C0, C0 + V3(0.022f, -0.030f, -0.022f), V3(0.052f, 0.105f - K, 0.150f), V3(0.066f, 0.040f - K, 0.080f), V3(0.052f, 0.010f - K, 0.010f), V3(0.040f, 0.008f - K, -0.060f) }, 0.0030f, 7, 30); }
            Pipe(D, { Perch + Ahead * 0.030f - Dir * 0.052f, Perch + Ahead * 0.046f - Dir * 0.085f, V3(0.060f, 0.080f, 0.140f), V3(0.068f, -0.020f, 0.070f), V3(0.060f, -0.076f, -0.040f), V3(0.058f, -0.100f, -0.120f) }, 0.0034f, 7, 30); // brake hose, on to the fork
        }
        else { Pipe(D, { Pin - Dir * 0.020f, Pin - Dir * 0.060f + V3(0.010f, 0.f, 0.f), V3(0.058f, -0.090f, 0.150f), V3(0.066f, -0.030f, 0.080f), V3(0.050f, -0.004f, 0.f), V3(0.040f, -0.004f, -0.060f) }, 0.0034f, 7, 30); }
    }
    // Number plate in front of the tubes, with a small lamp strip let into its lower part.
    const TArray<V3> Edge = { V3(0.060f, 0.080f, 0.192f), V3(0.072f, 0.112f, 0.160f), V3(0.082f, 0.122f, 0.060f), V3(0.087f, 0.108f, -0.030f), V3(0.082f, 0.070f, -0.098f) }; // x of the middle, half width, z
    const auto Board = [&](float U, float T) { const V3 E = Curve(Edge, T); return V3(E.X - 0.050f * FMath::Pow(FMath::Abs(U), 2.6f) + 0.004f * FMath::Max(0.f, 1.f - 6.f * FMath::Abs(FMath::Abs(U) - 0.62f)), U * E.Y, E.Z); };
    TArray<V3> G;
    for (int32 R = 0; R <= 22; ++R) { for (int32 C = 0; C <= 26; ++C) { G.Add(Board(float(C) / 13.f - 1.f, float(R) / 22.f)); } }
    M.Mat = ETerraMat::Accent;
    M.Sheet(G, 27, 0.0028f);
    const auto Film = [&](float U0, float U1, float T0, float T1, float Lift, ETerraMat Mat) { G.Reset(); for (int32 R = 0; R <= 6; ++R) { for (int32 C = 0; C <= 8; ++C) { G.Add(Board(FMath::Lerp(U0, U1, float(C) / 8.f), FMath::Lerp(T0, T1, float(R) / 6.f)) + V3(Lift, 0.f, 0.f)); } } M.Mat = Mat; M.Skin(G, 9, V3(-1.f, 0.f, 0.f)); };
    Film(-0.86f, 0.86f, 0.70f, 0.96f, 0.0024f, ETerraMat::Paint);
    Film(-0.86f, 0.86f, 0.03f, 0.09f, 0.0024f, ETerraMat::Paint);
    {
        // The number, read from ahead: to the reader's right is -Y.
        const TCHAR* Text = TEXT("41");
        const float K = 0.0145f, Half = 0.95f * K;
        for (int32 I = 0; I < 2; ++I)
        {
            const TCHAR* P = Strokes(Text[I]);
            bool bPen = false;
            V2 Last = V2::ZeroVector;
            for (; *P; ++P)
            {
                if (*P == ' ') { bPen = false; continue; }
                const V2 Q((float(I) - 1.f) * 6.2f * K + 1.1f * K + float(P[0] - '0') * K, (float(P[1] - '0') - 3.f) * K);
                ++P;
                if (bPen)
                {
                    const V2 Dd = (Q - Last).GetSafeNormal(), N(-Dd.Y, Dd.X), A = Last - Dd * (Half * 0.85f), B = Q + Dd * (Half * 0.85f);
                    G.Reset();
                    for (int32 R = 0; R <= 5; ++R) { for (float E : { -1.f, 1.f }) { const V2 W = FMath::Lerp(A, B, float(R) / 5.f) + N * (E * Half); const float T = 0.39f - W.Y / 0.262f; G.Add(Board(-W.X / 0.119f, T) + V3(0.0026f, 0.f, 0.f)); } }
                    M.Mat = ETerraMat::Interior;
                    M.Skin(G, 2, V3(-1.f, 0.f, 0.f));
                }
                Last = Q;
                bPen = true;
            }
        }
    }
    M.Mat = ETerraMat::Interior;
    M.Box(V3(0.084f, 0.f, -0.054f), V3(0.012f, 0.056f, 0.016f), 0.006f);
    M.Mat = ETerraMat::Lamp;
    for (float Y : { -0.036f, -0.012f, 0.012f, 0.036f }) { M.Cylinder(V3(0.094f, Y, -0.054f), V3(0.0985f, Y, -0.054f), 0.0095f, 16, 0.002f); }
    V.Lamps.Add({ EPart::Handlebar, V3(0.12f, 0.f, -0.05f), -32.f, 0.f, 4.f, 44.f });
    // Front mudguard under the lower clamp, high enough for the whole travel: long, ridged, turned down at its sides.
    const TArray<V3> Spine = { V3(0.335f, 0.050f, 0.762f), V3(0.388f, 0.060f, 0.834f), V3(0.468f, 0.066f, 0.893f), V3(0.570f, 0.068f, 0.931f), V3(0.690f, 0.086f, 0.950f), V3(0.830f, 0.094f, 0.944f), V3(0.970f, 0.078f, 0.921f), V3(1.040f, 0.050f, 0.905f), V3(1.062f, 0.012f, 0.900f) }; // x, half width, z of the crown, at rest
    const TArray<V3> Fall = { V3(0.022f, 0.f, 0.f), V3(0.026f, 0.f, 0.f), V3(0.026f, 0.f, 0.f), V3(0.024f, 0.004f, 0.f), V3(0.034f, 0.010f, 0.f), V3(0.036f, 0.012f, 0.f), V3(0.026f, 0.009f, 0.f), V3(0.012f, 0.003f, 0.f), V3(0.003f, 0.f, 0.f) }; // drop of the sides, height of the two ridges
    const auto Wing = [&](float U, float T)
    {
        const V3 E = Curve(Spine, T), F = Curve(Fall, T);
        const float Ridge = F.Y * FMath::Max(0.f, 1.f - FMath::Abs(FMath::Abs(U) - 0.52f) * 5.f);
        return ToHead(V3(E.X, E.Y * FMath::Sin(U * UE_HALF_PI), E.Z - F.X * FMath::Pow(FMath::Abs(U), 3.f) + Ridge));
    };
    G.Reset();
    for (int32 R = 0; R <= 46; ++R) { for (int32 C = 0; C <= 26; ++C) { G.Add(Wing(float(C) / 13.f - 1.f, float(R) / 46.f)); } }
    M.Mat = ETerraMat::Paint;
    M.Sheet(G, 27, 0.0030f);
    G.Reset();
    for (int32 R = 0; R <= 20; ++R) { for (int32 C = 0; C <= 8; ++C) { const float T = FMath::Lerp(0.60f, 0.95f, float(R) / 20.f), W = 0.36f * FMath::Min(1.f, 1.6f * float(R) / 20.f + 0.05f); G.Add(Wing((float(C) / 4.f - 1.f) * W, T) + ToHead(V3(0.f, 0.f, 0.0024f)) - ToHead(V3::ZeroVector)); } }
    M.Mat = ETerraMat::Accent;
    M.Skin(G, 9, ToHead(V3(0.8f, 0.f, 0.3f)));
    M.Mat = ETerraMat::Interior;
    M.Box(V3(0.026f, 0.f, -0.1185f), V3(0.030f, 0.044f, 0.0060f), 0.002f); // carrier under the clamp
    D.Mat = ETerraMat::Steel;
    for (float X : { 0.75f, 0.42f }) { for (float S : { -1.f, 1.f }) { const V3 P = Wing(S * 0.42f, 0.42f + 0.05f * X); D.Cylinder(P + V3(0.f, 0.f, -0.006f), P + V3(0.f, 0.f, -0.001f), 0.0060f, 6, 0.001f); } }
    M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = Wing(1.7f * U - 0.85f, FMath::Lerp(0.05f, 0.62f, T)); N = (Q - V3(kOffset, 0.f, -0.55f)).GetSafeNormal() * -1.f; Q += N * 0.002f; B = 0.02f; }, 16, 34, 0.004f);

    for (int32 I = 0; I < 2; ++I)
    {
        const float S = I == 0 ? -1.f : 1.f;
        FTerraGrip& H = V.Hands[I];
        H.bUsed = true;
        H.Frame = EPart::Handlebar;
        H.Pos = V3(-0.0425f, S * 0.347f, 0.266f);  // middle of the rubber grip
        H.Along = V3(0.68f, -S * 0.20f, -0.70f);   // forward over the bar, in its raked space
        H.Palm = V3(-0.70f, 0.f, -0.70f);
    }
    { FTerraScreen& Sc = V.Screens.AddDefaulted_GetRef(); Sc.Frame = EPart::Handlebar; Sc.Page = 2; Sc.Centre = V3(-0.0125f, 0.f, 0.2272f); Sc.Tilt = 62.f; Sc.Half = FVector2f(0.046f, 0.026f); }
}

void Legs(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        const V3 Leg(kOffset, S * LegY, 0.f);
        M.Mat = ETerraMat::Chrome;
        M.Cylinder(Leg + V3(0.f, 0.f, -kLeg + 0.05f), Leg + V3(0.f, 0.f, -0.30f), 0.0235f, 28, 0.f); // reaches into the outer tube at full droop
        // Forged axle lug, pinch bolts, axle nut.
        M.Mat = ETerraMat::Frame;
        M.Prism(Rounded({ V2(kOffset - 0.028f, -kLeg + 0.080f), V2(kOffset + 0.028f, -kLeg + 0.080f), V2(kOffset + 0.034f, -kLeg + 0.020f), V2(kOffset + 0.028f, -kLeg - 0.026f), V2(kOffset, -kLeg - 0.040f), V2(kOffset - 0.028f, -kLeg - 0.026f), V2(kOffset - 0.034f, -kLeg + 0.020f) }, 0.018f), S * LegY - 0.024f, S * LegY + 0.024f, 0.006f);
        M.Mat = ETerraMat::Chrome;
        M.Cylinder(V3(kOffset, S * 0.130f, -kLeg), V3(kOffset, S * 0.143f, -kLeg), 0.0160f, 6, 0.002f);
        D.Mat = ETerraMat::Steel;
        for (float X : { -0.014f, 0.014f }) { D.Cylinder(V3(kOffset + X, S * LegY, -kLeg - 0.044f), V3(kOffset + X, S * LegY, -kLeg - 0.030f), 0.0048f, 6, 0.001f); }
        // Guard: a moulded shell round the front of the leg, wide over the axle.
        const TArray<V3> Line = { V3(0.004f, 0.0350f, -0.385f), V3(0.005f, 0.0360f, -0.460f), V3(0.006f, 0.0370f, -0.560f), V3(0.009f, 0.0410f, -0.660f), V3(0.010f, 0.0440f, -0.735f), V3(0.004f, 0.0400f, -0.790f) }; // x ahead of the leg, radius, z
        const auto Shield = [&](float U, float T) { const V3 E = Curve(Line, T); const float K = U * FMath::DegreesToRadians(FMath::Lerp(98.f, 112.f, T)); const float Rr = E.Y * (1.f + 0.05f * FMath::Max(0.f, 1.f - 5.f * FMath::Abs(FMath::Abs(U) - 0.45f))); return V3(kOffset + E.X + FMath::Cos(K) * Rr, S * LegY + S * FMath::Sin(K) * (K < 0.f ? FMath::Min(Rr, 0.0355f) : Rr), E.Z); };
        TArray<V3> G;
        for (int32 R = 0; R <= 30; ++R) { for (int32 C = 0; C <= 20; ++C) { G.Add(Shield(float(C) / 10.f - 1.f, float(R) / 30.f)); } }
        M.Mat = ETerraMat::Accent;
        M.Sheet(G, 21, 0.0026f);
        G.Reset();
        for (int32 R = 0; R <= 12; ++R) { for (int32 C = 0; C <= 10; ++C) { const float U = FMath::Lerp(-0.62f, 0.62f, float(C) / 10.f), T = FMath::Lerp(0.30f, 0.66f, float(R) / 12.f) + 0.07f * FMath::Abs(U); const V3 P = Shield(U, T); G.Add(P + (P - V3(kOffset, S * LegY, P.Z)).GetSafeNormal() * 0.0022f); } }
        M.Mat = ETerraMat::Paint;
        M.Skin(G, 11, V3(kOffset, S * LegY, -0.6f));
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = Shield(U * 1.5f - 0.75f, FMath::Lerp(0.98f, 0.55f, T)); N = (Q - V3(kOffset, S * LegY, Q.Z)).GetSafeNormal(); Q += N * 0.0025f; B = 0.10f - 0.8f * T; }, 14, 12, 0.004f);
    }
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(kOffset, -0.112f, -kLeg), V3(kOffset, 0.112f, -kLeg), 0.0105f, 16, 0.f); // axle
    M.Mat = ETerraMat::Frame;
    for (float S : { -1.f, 1.f }) { M.Cylinder(V3(kOffset, S * 0.050f, -kLeg), V3(kOffset, S * 0.086f, -kLeg), 0.0170f, 20, 0.002f); } // spacers
    // Two-piston caliper on its bracket behind the left leg, hose up to the clip at the top of the guard.
    M.Mat = ETerraMat::Steel;
    M.Prism(Rounded({ V2(-0.018f, -0.716f), V2(-0.030f, -0.690f), V2(-0.092f, -0.690f), V2(-0.106f, -0.655f), V2(-0.080f, -0.606f), V2(-0.030f, -0.606f), V2(-0.004f, -0.655f) }, 0.014f), -0.094f, -0.068f, 0.005f);
    M.Prism(Rounded({ V2(-0.034f, -0.684f), V2(-0.088f, -0.682f), V2(-0.098f, -0.652f), V2(-0.076f, -0.612f), V2(-0.036f, -0.612f) }, 0.012f), -0.058f, -0.044f, 0.004f);
    M.Mat = ETerraMat::BrakeLamp;
    for (float K : { 0.f, 1.f }) { M.Cylinder(V3(-0.075f + 0.030f * K, -0.099f, -0.664f + 0.022f * K), V3(-0.075f + 0.030f * K, -0.090f, -0.664f + 0.022f * K), 0.0125f, 20, 0.002f); }
    D.Mat = ETerraMat::Rubber;
    Pipe(D, { V3(-0.060f, -0.085f, -0.610f), V3(-0.045f, -0.112f, -0.560f), V3(-0.012f, -0.142f, -0.500f), V3(0.010f, -0.146f, -0.430f), V3(0.020f, -0.146f, -0.390f) }, 0.0034f, 7, 20);
    D.Mat = ETerraMat::Interior;
    for (float Z : { -0.500f, -0.400f }) { D.Cylinder(V3(0.012f, -0.146f, Z - 0.006f), V3(0.012f, -0.146f, Z + 0.006f), 0.0062f, 10, 0.001f); }
}
}
}