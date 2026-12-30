// Mobile jaw crusher: apron feeder with hopper, jaw box with flywheels, power pack, crawler tracks, discharge belt.
#include "Game/TerraPlaceableParts.h"
#include "Vehicles/TerraVehicleParts.h"

namespace TerraYard
{
void FBelt::OnLoop(float S, V3& Point, float& PitchDeg, float& TroughShare) const
{
    const float L = Length(), Arc = UE_PI * Drum;
    S = FMath::Fmod(S, Loop());
    if (S < 0.f) { S += Loop(); }
    TroughShare = 0.f;
    if (S < L) { Point = At(S, 0.f, 0.f); PitchDeg = Pitch(); TroughShare = Edge(S); return; }
    S -= L;
    const auto Round = [&](float Along, float A, float Turn) // A: angle from the top, clockwise
    {
        const V3 N = Up() * FMath::Cos(A) + Dir() * FMath::Sin(A);
        Point = At(Along, 0.f, -Drum) + N * Drum;
        PitchDeg = Pitch() - FMath::RadiansToDegrees(Turn);
    };
    if (S < Arc) { Round(L, S / Drum, S / Drum); return; }
    S -= Arc;
    if (S < L) { Point = At(L - S, 0.f, -2.f * Drum); PitchDeg = Pitch() - 180.f; return; }
    S -= L;
    Round(0.f, UE_PI + S / Drum, UE_PI + S / Drum);
}

namespace
{

// Rolled steel beam: two flanges and a web.
void IBeam(FTerraMesh& M, const V3& A, const V3& B, const V3& Up, float High, float Wide)
{
    const V3 D = (B - A).GetSafeNormal(), U = (Up - D * Up.Dot(D)).GetSafeNormal(), S = D.Cross(U);
    const float T = 0.012f, H = 0.5f * High;
    M.Strut(A + U * (H - T), B + U * (H - T), U, 0.5f * Wide, T, 0.004f);
    M.Strut(A - U * (H - T), B - U * (H - T), -U, 0.5f * Wide, T, 0.004f);
    M.Strut(A, B, S, H - 2.f * T, 0.008f, 0.f);
}
// Jack leg that reaches below the ground, so that uneven ground shows no gap.
void Leg(FTerraMesh& M, const V3& Top, const V3& Foot, const V3& Out, float Half)
{
    const ETerraMat Old = M.Mat;
    const V3 D = (Foot - Top).GetSafeNormal(), Knee = Top + D * FMath::Max(0.12f, (Foot - Top).Size() - 0.26f);
    M.Strut(Top, Knee, Out, Half, Half, 0.010f);
    M.Mat = ETerraMat::Steel;
    M.Strut(Knee - D * 0.02f, Foot + D * 0.8f, Out, Half * 0.72f, Half * 0.72f, 0.005f);
    M.Mat = ETerraMat::Frame;
    M.Pin(Knee - D * 0.05f, Half + 0.018f, 0.012f);
    M.Box(V3(Foot.X, Foot.Y, 0.014f), V3(0.15f, 0.15f, 0.014f), 0.006f);
    M.Mat = Old;
}
// Steel liner with the polish and the brown film of passing rock, on a plate A B (foot) C (over B) E (over A).
void Liner(FTerraMesh& M, const V3& A, const V3& B, const V3& C, const V3& E, const V3& In, float Off)
{
    constexpr int32 Cols = 15, Rows = 7;
    TArray<V3> G;
    for (int32 R = 0; R < Rows; ++R)
    {
        for (int32 K = 0; K < Cols; ++K)
        {
            const float P = float(K) / float(Cols - 1), Q = float(R) / float(Rows - 1);
            G.Add(FMath::Lerp(FMath::Lerp(A, B, P), FMath::Lerp(E, C, P), Q) + In * Off);
        }
    }
    M.Mat = ETerraMat::Steel;
    M.bWorn = true;
    M.Smear = [](const FVector& Q) { return 0.45f + 0.8f * float(FMath::PerlinNoise3D(FVector(Q.X * 1.3, Q.Y * 1.3, Q.Z * 2.7))) + 0.25f * float(FMath::PerlinNoise3D(Q * 6.0)); };
    M.Sheet(G, Cols, 0.007f);
    M.bWorn = false;
}
// Bolted wear plates in a row inside a wall, with countersunk heads.
void WearPlates(FTerraMesh& M, FTerraMesh& D, const V3& A, const V3& B, const V3& C, const V3& E, const V3& In, int32 Count)
{
    for (int32 I = 0; I < Count; ++I)
    {
        const float U0 = (float(I) + 0.03f) / float(Count), U1 = (float(I) + 0.97f) / float(Count);
        const auto P = [&](float U, float V) { return FMath::Lerp(FMath::Lerp(A, B, U), FMath::Lerp(E, C, U), V) + In * 0.020f; };
        M.Mat = ETerraMat::Steel;
        M.Slab({P(U0, 0.06f), P(U1, 0.06f), P(U1, 0.90f), P(U0, 0.90f)}, In, 0.014f, 0.005f);
        D.Mat = ETerraMat::Frame;
        for (float U : {0.18f, 0.82f}) { for (float V : {0.20f, 0.76f}) { const V3 Q = P(FMath::Lerp(U0, U1, U), V); D.Cylinder(Q, Q + In * 0.006f, 0.017f, 6, 0.002f); } }
    }
}
void Bearing(FTerraMesh& M, const V3& C, float R)
{
    const ETerraMat Old = M.Mat;
    M.Mat = ETerraMat::Frame;
    M.Box(C - V3(0.f, 0.f, R * 0.75f), V3(R * 1.7f, 0.028f, R * 0.32f), 0.006f);
    M.Cylinder(C - V3(0.f, 0.032f, 0.f), C + V3(0.f, 0.032f, 0.f), R, 20, 0.008f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(C - V3(0.f, 0.045f, 0.f), C + V3(0.f, 0.045f, 0.f), R * 0.42f, 14, 0.003f);
    M.Mat = Old;
}
// Finned electric motor along Y, terminal box on top.
void Motor(FTerraMesh& M, const V3& C, float R, float Half, float Side)
{
    const ETerraMat Old = M.Mat;
    M.Mat = ETerraMat::Accent;
    M.Cylinder(C - V3(0.f, Half, 0.f), C + V3(0.f, Half, 0.f), R * 0.86f, 28, 0.01f);
    for (int32 I = 0; I < 22; ++I)
    {
        const float A = UE_TWO_PI * float(I) / 22.f;
        if (FMath::Sin(A) < -0.85f) { continue; }
        const V3 N(FMath::Cos(A), 0.f, FMath::Sin(A));
        M.Strut(C + N * (R * 0.92f) - V3(0.f, Half * 0.8f, 0.f), C + N * (R * 0.92f) + V3(0.f, Half * 0.8f, 0.f), N.Cross(V3(0, 1, 0)), R * 0.09f, 0.004f, 0.f);
    }
    M.Mat = ETerraMat::Frame;
    M.Cylinder(C + V3(0.f, -Side * Half, 0.f), C + V3(0.f, -Side * (Half + R * 0.45f), 0.f), R * 0.95f, 28, 0.02f);
    for (float X : {-0.7f, 0.7f}) { M.Box(C + V3(X * R, 0.f, -R * 0.98f), V3(R * 0.2f, Half * 0.7f, R * 0.12f), 0.004f); }
    M.Box(C + V3(0.f, 0.f, R * 1.08f), V3(R * 0.42f, R * 0.42f, R * 0.22f), 0.012f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(C + V3(0.f, Side * Half, 0.f), C + V3(0.f, Side * (Half + R * 0.6f), 0.f), R * 0.16f, 14, 0.003f);
    M.Mat = Old;
}
// Warning stripes on a plate from A to B: slanted bars let into each other, yellow paint and black.
void Stripes(FTerraMesh& M, const V3& A, const V3& B, const V3& Up, const V3& Out, float High)
{
    const float L = (B - A).Size(), Lean = High, Step = 0.115f;
    const V3 D = (B - A) / L;
    M.Mat = ETerraMat::Paint;
    M.Slab({A, B, B + Up * High, A + Up * High}, Out, 0.014f, 0.003f);
    M.Mat = ETerraMat::Rubber;
    const V3 O = Out * 0.0035f;
    for (float X = -Lean; X < L; X += 2.f * Step)
    {
        // The slanted bar, cut off at both ends of the plate.
        TArray<V2> Q;
        const V2 P[4] = {V2(X, 0.f), V2(X + Step, 0.f), V2(X + Step + Lean, High), V2(X + Lean, High)};
        TArray<V2> Cut(P, 4);
        for (int32 End = 0; End < 2; ++End)
        {
            Q.Reset();
            const auto Inside = [&](const V2& V) { return End ? L - 0.004f - V.X : V.X - 0.004f; };
            for (int32 I = 0; I < Cut.Num(); ++I)
            {
                const V2 C = Cut[I], N = Cut[(I + 1) % Cut.Num()];
                const float Ca = Inside(C), Na = Inside(N);
                if (Ca >= 0.f) { Q.Add(C); }
                if ((Ca >= 0.f) != (Na >= 0.f)) { Q.Add(FMath::Lerp(C, N, Ca / (Ca - Na))); }
            }
            Cut = Q;
        }
        if (Cut.Num() < 3) { continue; }
        TArray<V3> Bar;
        for (const V2& V : Cut) { Bar.Add(A + D * V.X + Up * FMath::Clamp(V.Y, 0.004f, High - 0.004f) + O); }
        M.Slab(Bar, Out, 0.004f, 0.f);
    }
}
// Troughed belt with thickness.
void Belt(FTerraMesh& M, const FBelt& B)
{
    constexpr int32 Across = 13;
    const float L = B.Length();
    const auto Lay = [&](bool bTop)
    {
        TArray<V3> G;
        const int32 N = FMath::CeilToInt32(L / 0.18f);
        for (int32 I = 0; I <= N; ++I)
        {
            const float S = L * float(I) / float(N);
            for (int32 K = 0; K < Across; ++K)
            {
                const float Y = B.Half * (2.f * float(K) / float(Across - 1) - 1.f), Q = FMath::Max(0.f, FMath::Abs(Y) / B.Half - 0.36f) / 0.64f;
                G.Add(B.At(S, Y, bTop ? B.Trough * B.Edge(S) * Q - 0.006f : -2.f * B.Drum + 0.006f));
            }
        }
        M.Sheet(G, Across, 0.012f);
    };
    M.Mat = ETerraMat::Rubber;
    Lay(true);
    Lay(false);
    for (float X : {0.f, L}) { M.Cylinder(B.At(X, -B.Half, -B.Drum), B.At(X, B.Half, -B.Drum), B.Drum - 0.001f, 40, 0.004f); }
}
void BeltFrame(FTerraMesh& M, FTerraMesh& D, const FBelt& B)
{
    const float L = B.Length(), Y = B.Half + 0.13f, Rail = -B.Drum - 0.01f;
    const FTerraMesh::FScope In(M, B.Tail, FRotator3f(B.Pitch(), 0.f, 0.f)), InD(D, B.Tail, FRotator3f(B.Pitch(), 0.f, 0.f));
    for (float S : {-1.f, 1.f})
    {
        const V3 Out(0.f, S, 0.f);
        M.Mat = ETerraMat::Paint;
        M.Strut(V3(-0.28f, S * Y, Rail), V3(L + 0.20f, S * Y, Rail), Out, 0.080f, 0.007f, 0.f);
        for (float Z : {-0.077f, 0.077f}) { M.Strut(V3(-0.28f, S * (Y + 0.028f), Rail + Z), V3(L + 0.20f, S * (Y + 0.028f), Rail + Z), V3(0, 0, 1), 0.032f, 0.006f, 0.003f); }
        for (float X : {0.f, L})
        {
            M.Mat = ETerraMat::Paint;
            M.Slab({V3(X - 0.16f, S * (Y - 0.02f), -B.Drum - 0.11f), V3(X + 0.16f, S * (Y - 0.02f), -B.Drum - 0.11f), V3(X + 0.13f, S * (Y - 0.02f), -B.Drum + 0.11f), V3(X - 0.13f, S * (Y - 0.02f), -B.Drum + 0.11f)}, Out, 0.016f, 0.004f);
            Bearing(M, V3(X, S * (Y + 0.05f), -B.Drum), 0.058f);
        }
    }
    for (float X = 0.5f; X < L - 0.4f; X += B.Station)
    {
        // Three rollers on brackets hold the trough, one below carries the way back.
        M.Mat = ETerraMat::Frame;
        M.Strut(V3(X, -Y, -0.125f), V3(X, Y, -0.125f), V3(0, 0, 1), 0.030f, 0.007f, 0.002f);
        const float R = 0.045f, Rise = B.Trough * B.Edge(X);
        M.Mat = ETerraMat::Steel;
        M.Cylinder(V3(X, -0.125f, -R - 0.013f), V3(X, 0.125f, -R - 0.013f), R, 18, 0.005f);
        for (float S : {-1.f, 1.f})
        {
            M.Cylinder(V3(X, S * 0.145f, -R - 0.012f), V3(X, S * B.Half, Rise - R - 0.012f), R, 18, 0.005f);
            D.Mat = ETerraMat::Frame;
            D.Strut(V3(X, S * (B.Half + 0.03f), -0.12f), V3(X, S * (B.Half + 0.03f), Rise - 0.02f), V3(1, 0, 0), 0.020f, 0.006f, 0.002f);
        }
        M.Cylinder(V3(X + 0.3f, -B.Half, -2.f * B.Drum - R), V3(X + 0.3f, B.Half, -2.f * B.Drum - R), R, 16, 0.004f);
    }
}

void HouseMesh(FTerraMesh& M, FTerraMesh& D)
{
    const FTerraMesh::FScope Sm(M, House), Sd(D, House);
    for (float S : {-1.f, 1.f})
    {
        const V3 Out(0, S, 0);
        M.Mat = ETerraMat::Paint;
        M.Prism({V2(-1.42f, 0.70f), V2(-1.42f, 1.72f), V2(-1.16f, 1.86f), V2(-0.36f, 1.86f), V2(-0.18f, 2.02f), V2(0.36f, 2.02f), V2(0.56f, 1.80f), V2(0.84f, 1.10f), V2(0.84f, 0.70f)}, S * 0.50f, S * 0.565f, 0.016f);
        for (float X : {-1.36f, -0.92f, -0.48f, 0.74f}) { M.Strut(V3(X, S * 0.60f, 0.72f), V3(X, S * 0.60f, X > 0.f ? 1.20f : 1.80f), Out, 0.026f, 0.050f, 0.012f); }
        for (float Z : {0.86f, 1.28f}) { M.Strut(V3(-1.40f, S * 0.595f, Z), V3(0.80f, S * 0.595f, Z), Out, 0.024f, 0.040f, 0.012f); }
        for (float X : {-1.31f, -0.87f, -0.43f}) { D.Weld(V3(X, S * 0.568f, 0.90f), V3(X, S * 0.568f, 1.24f), 0.006f); }
        // Main bearing housing with bolted cap and grease lines.
        M.Cylinder(V3(JawPivot.X, S * 0.55f, JawPivot.Z), V3(JawPivot.X, S * 0.70f, JawPivot.Z), 0.235f, 36, 0.018f);
        M.Mat = ETerraMat::Steel;
        M.Cylinder(V3(JawPivot.X, S * 0.66f, JawPivot.Z), V3(JawPivot.X, S * 0.80f, JawPivot.Z), 0.062f, 24, 0.005f);
        D.Mat = ETerraMat::Steel;
        D.Bolts(V3(JawPivot.X, S * 0.705f, JawPivot.Z), 0.185f, 10, 0.017f, S);
        for (float X : {-1.14f, -0.70f, 0.60f}) { for (float Z : {0.78f, 1.07f, 1.50f}) { if (X > 0.f && Z > 1.2f) { continue; } D.Cylinder(V3(X, S * 0.56f, Z), V3(X, S * 0.585f, Z), 0.021f, 6, 0.003f); } }
        D.Mat = ETerraMat::Rubber;
        D.Hose(V3(JawPivot.X - 0.05f, S * 0.71f, JawPivot.Z - 0.12f), V3(-0.70f, S * 0.66f, 1.30f), V3(0.f, S * 0.05f, -0.10f), 0.011f);
    }
    M.Mat = ETerraMat::Paint;
    M.Box(V3(-1.36f, 0.f, 1.20f), V3(0.055f, 0.51f, 0.50f), 0.016f);
    for (float Y : {-0.28f, 0.f, 0.28f}) { M.Strut(V3(-1.45f, Y, 0.74f), V3(-1.45f, Y, 1.68f), V3(-1, 0, 0), 0.026f, 0.055f, 0.012f); }
    M.Box(V3(0.72f, 0.f, 0.98f), V3(0.10f, 0.51f, 0.24f), 0.024f);
    // Fixed jaw with upright teeth.
    M.Mat = ETerraMat::Steel;
    const V3 Jt(-1.22f, 0.f, 1.72f), Jf(-0.90f, 0.f, 0.74f), Jn(0.951f, 0.f, 0.310f);
    M.Strut(Jt, Jf, Jn, 0.48f, 0.030f, 0.006f);
    for (int32 I = 0; I < 11; ++I) { const float Y = -0.44f + 0.088f * I; M.Strut(Jt + Jn * 0.045f + V3(0, Y, 0), Jf + Jn * 0.045f + V3(0, Y, 0), Jn, 0.030f, 0.030f, 0.016f); }
    // Tension rods with springs behind the swing jaw.
    for (float Y : {-0.3f, 0.3f})
    {
        M.Cylinder(V3(-0.35f, Y, 0.86f), V3(1.12f, Y, 0.80f), 0.018f, 12, 0.002f);
        TArray<V3> Coil;
        for (int32 I = 0; I <= 72; ++I) { const float A = UE_TWO_PI * float(I) / 12.f; Coil.Add(V3(0.84f + 0.24f * float(I) / 72.f, Y + 0.045f * FMath::Cos(A), 0.81f + 0.045f * FMath::Sin(A))); }
        D.Mat = ETerraMat::Steel;
        D.Tube(Coil, 0.009f, 6);
        M.Cylinder(V3(1.09f, Y, 0.80f), V3(1.11f, Y, 0.80f), 0.055f, 16, 0.003f);
    }
    // Cheeks over the mouth and a hung rubber flap that keeps stones from flying forward.
    for (float S : {-1.f, 1.f})
    {
        const V3 A(-1.24f, S * 0.535f, 1.80f), B(-0.30f, S * 0.535f, 1.86f), C(-0.20f, S * 0.60f, 2.50f), E(-1.24f, S * 0.60f, 2.50f);
        M.Mat = ETerraMat::Paint;
        M.Slab({A, B, C, E}, V3(0, S, 0), 0.016f, 0.005f);
        Liner(M, A, B, C, E, V3(0, -S, 0), 0.022f);
        M.Mat = ETerraMat::Paint;
        M.Strut(E + V3(-0.02f, S * 0.02f, 0.f), C + V3(0.03f, S * 0.02f, 0.f), V3(0, S, 0), 0.030f, 0.030f, 0.010f);
        for (float X : {-0.98f, -0.62f}) { M.Strut(V3(X, S * 0.575f, 1.84f), V3(X, S * 0.625f, 2.47f), V3(0, S, 0), 0.024f, 0.030f, 0.009f); }
    }
    M.Mat = ETerraMat::Paint;
    M.Strut(V3(-0.19f, -0.60f, 2.50f), V3(-0.19f, 0.60f, 2.50f), V3(1, 0, 0), 0.035f, 0.030f, 0.010f);
    M.Mat = ETerraMat::Rubber;
    for (int32 I = 0; I < 8; ++I) { const float Y = -0.50f + 0.143f * I; M.Slab({V3(-0.215f, Y - 0.068f, 2.12f + 0.012f * (I % 3)), V3(-0.215f, Y + 0.068f, 2.13f), V3(-0.215f, Y + 0.068f, 2.48f), V3(-0.215f, Y - 0.068f, 2.48f)}, V3(1, 0, 0), 0.010f, 0.003f); }
    // Motor on its slide, pulley and V belts.
    M.Mat = ETerraMat::Paint;
    M.Box(V3(1.32f, 0.38f, 1.02f), V3(0.36f, 0.50f, 0.020f), 0.006f);
    for (float X : {1.05f, 1.58f}) { for (float Y : {-0.06f, 0.78f}) { M.Box(V3(X, Y, 0.84f), V3(0.035f, 0.035f, 0.17f), 0.006f); } }
    Motor(M, V3(MotorAxis.X, 0.40f, MotorAxis.Z), 0.27f, 0.30f, 1.f);
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(MotorAxis.X, FlyY - 0.07f, MotorAxis.Z), V3(MotorAxis.X, FlyY + 0.07f, MotorAxis.Z), MotorPulley, 28, 0.008f);
    M.Mat = ETerraMat::Rubber;
    {
        const V2 C0(JawPivot.X, JawPivot.Z), C1(MotorAxis.X, MotorAxis.Z), Dd = (C1 - C0).GetSafeNormal(), Nn(-Dd.Y, Dd.X);
        const float Far = (C1 - C0).Size(), Sn = (FlyRadius - MotorPulley) / Far, Cs = FMath::Sqrt(1.f - Sn * Sn);
        for (float S : {-1.f, 1.f})
        {
            const V2 K = Dd * Sn + Nn * (S * Cs), P0 = C0 + K * (FlyRadius + 0.004f), P1 = C1 + K * (MotorPulley + 0.004f);
            for (float Y : {-0.038f, 0.f, 0.038f}) { M.Strut(V3(P0.X, FlyY + Y, P0.Y), V3(P1.X, FlyY + Y, P1.Y), V3(K.X, 0.f, K.Y), 0.011f, 0.007f, 0.002f); }
        }
    }
    // Guards beside both flywheels: painted frame, wire mesh, plate below with the name of the make.
    for (float S : {-1.f, 1.f})
    {
        const float Y = S * (FlyY + 0.19f), X1 = S > 0.f ? 1.62f : 0.86f, Low = 1.24f;
        const auto Top = [&](float X) { return X < 0.72f ? 2.46f : FMath::Lerp(2.44f, S > 0.f ? 1.72f : 2.16f, (X - 0.72f) / (X1 - 0.72f)); };
        M.Mat = ETerraMat::Paint;
        M.Tube({V3(-0.64f, Y, 0.90f), V3(-0.64f, Y, 2.34f), V3(-0.60f, Y, 2.42f), V3(-0.52f, Y, 2.46f), V3(0.66f, Y, 2.46f), V3(0.74f, Y, 2.42f), V3(X1 - 0.02f, Y, Top(X1) + 0.02f), V3(X1, Y, Top(X1) - 0.06f), V3(X1, Y, 0.90f)}, 0.024f, 10);
        M.Slab({V3(-0.64f, Y, 0.90f), V3(X1, Y, 0.90f), V3(X1, Y, Low), V3(-0.64f, Y, Low)}, V3(0, S, 0), 0.018f, 0.006f);
        M.Strut(V3(0.36f, Y - S * 0.01f, Low), V3(0.36f, Y - S * 0.01f, 2.45f), V3(0, S, 0), 0.018f, 0.014f, 0.004f);
        D.Mat = ETerraMat::Frame;
        for (float X = -0.58f; X < X1 - 0.04f; X += 0.060f) { D.Tube({V3(X, Y, Low), V3(X, Y, Top(X) - 0.01f)}, 0.0032f, 5); }
        for (float Z = Low + 0.06f; Z < 2.44f; Z += 0.060f)
        {
            const float End = Z < Top(X1) ? X1 : 0.72f + (2.44f - Z) / (2.44f - Top(X1)) * (X1 - 0.72f);
            D.Tube({V3(-0.63f, Y + S * 0.005f, Z), V3(End, Y + S * 0.005f, Z)}, 0.0032f, 5);
        }
        for (float X : {-0.60f, X1 - 0.04f}) { M.Strut(V3(X, S * 0.82f, 0.62f), V3(X, Y - S * 0.02f, 0.96f), V3(1, 0, 0), 0.022f, 0.022f, 0.006f); }
        TerraParts::Name(M, TEXT("TERESA 85"), V3(0.5f * (X1 - 0.64f), Y + S * 0.001f, 1.07f), S, S > 0.f ? 0.19f : 0.13f, 0.f, S > 0.f ? 0.95f : 0.64f);
    }
}

void HopperMesh(FTerraMesh& M, FTerraMesh& D)
{
    const FBelt& B = Apron;
    const float L = B.Length(), W = 0.545f;
    const float Zr = 0.98f, Zf = 2.36f, Xr = -3.62f, Xf = -0.80f; // rim of the upright walls
    for (float S : {-1.f, 1.f})
    {
        const V3 Out(0, S, 0);
        const V3 A(-3.62f, S * W, 0.10f), A1(-3.20f, S * W, 0.13f), Bq(Xf, S * W, 2.10f), C(Xf, S * W, Zf), E(Xr, S * W, Zr);
        M.Mat = ETerraMat::Paint;
        M.Slab({A, A1, Bq, C, E}, Out, 0.016f, 0.005f);
        // Flared wing on top, its rim and pressed ribs.
        const V3 F0 = E, F1 = C, U = V3(-0.03f, S * 0.40f, 0.46f), G1 = F1 + U, G0 = F0 + U + V3(-0.10f, 0.f, -0.10f * (Zf - Zr) / (Xf - Xr)), N = (F1 - F0).Cross(U).GetSafeNormal() * -S;
        M.Slab({F0, F1, G1, G0}, N, 0.016f, 0.005f);
        for (int32 I = 0; I < 7; ++I)
        {
            const float T = (float(I) + 0.45f) / 7.f;
            const V3 P0 = FMath::Lerp(F0, F1, T), P1 = FMath::Lerp(G0, G1, T), Pl = B.At(FMath::Clamp((P0.X - B.Tail.X) / B.Dir().X, 0.f, L), S * W, -0.16f);
            M.Strut(P0 + N * 0.035f, P1 + N * 0.035f, N, 0.028f, 0.034f, 0.011f);
            M.Strut(V3(P0.X, S * (W + 0.034f), FMath::Max(Pl.Z, 0.14f)), P0 + Out * 0.034f, Out, 0.028f, 0.034f, 0.011f);
            D.Mat = ETerraMat::Paint;
            D.Weld(P0 + N * 0.006f + V3(0.03f, 0, 0), P1 + N * 0.006f + V3(0.03f, 0, 0), 0.005f);
        }
        M.Strut(G0 + V3(-0.02f, 0, 0), G1 + V3(0.02f, 0, 0), V3(0, 0, 1), 0.050f, 0.028f, 0.010f);
        M.Strut(F0 + Out * 0.03f, F1 + Out * 0.03f, Out, 0.034f, 0.026f, 0.009f);
        // Edges that machines come close to.
        Stripes(M, V3(-3.655f, S * (W - 0.01f), 0.16f), V3(-3.655f, S * (W + 0.13f), 0.16f), V3(0, 0, 1), V3(-1, 0, 0), 0.80f);
        {
            const V3 Pn = V3(-1.f, 0.f, 0.f);
            Stripes(M, F0 + V3(-0.012f, 0, 0) - V3(0, 0, 0.05f), G0 + V3(-0.012f, 0, 0), V3(0, 0, 1), Pn, 0.13f);

        }
        // Inside: worn liner below, bolted wear plates on the wing.
        const V3 In = -Out;
        Liner(M, V3(-3.55f, S * W, 0.40f), V3(Xf - 0.02f, S * W, 2.18f), C + V3(-0.02f, 0, -0.01f), V3(-3.55f, S * W, 0.99f), In, 0.023f);
        WearPlates(M, D, F0 + V3(0.02f, 0, 0), F1, G1, G0 + V3(0.02f, 0, 0), -N, 5);
        // Channel along the apron with its bearings, struts down to the chassis.
        M.Mat = ETerraMat::Paint;
        M.Strut(B.At(0.05f, S * (W + 0.07f), -0.24f), B.At(L + 0.10f, S * (W + 0.07f), -0.24f), Out, 0.085f, 0.030f, 0.010f);
        for (float X : {0.f, L}) { Bearing(M, B.At(X, S * (W + 0.115f), -B.Drum), 0.070f); }
        M.Mat = ETerraMat::Paint;
        M.Strut(V3(-0.86f, S * 0.80f, 0.80f), B.At(L - 0.12f, S * 0.67f, -0.30f), Out, 0.050f, 0.045f, 0.012f);
        M.Strut(V3(-1.25f, S * 0.80f, 0.70f), B.At(1.30f, S * 0.67f, -0.30f), Out, 0.045f, 0.040f, 0.012f);
        Leg(M, B.At(0.95f, S * 0.66f, -0.28f), V3(-2.36f, S * 0.74f, 0.f), V3(1, 0, 0), 0.050f);
    }
    // Toe: a worn steel lip on the ground that leads the heap onto the first pans.
    M.Mat = ETerraMat::Steel;
    M.Prism({V2(-3.96f, -0.10f), V2(-3.95f, 0.015f), V2(-3.50f, 0.17f), V2(-3.40f, 0.17f), V2(-3.40f, -0.10f)}, -0.60f, 0.60f, 0.012f);
    M.Mat = ETerraMat::Paint;
    for (float S : {-1.f, 1.f}) { M.Prism({V2(-4.00f, -0.10f), V2(-3.98f, 0.05f), V2(-3.66f, 0.34f), V2(-3.36f, 0.34f), V2(-3.36f, -0.10f)}, S * 0.60f, S * 0.65f, 0.012f); }
    // Pan under the return side, cross ties, drive at the head.
    M.Mat = ETerraMat::Frame;
    for (float X : {0.5f, 1.3f, 2.1f}) { M.Strut(B.At(X, -W - 0.05f, -0.40f), B.At(X, W + 0.05f, -0.40f), B.Up(), 0.045f, 0.030f, 0.008f); }
    M.Cylinder(B.At(L, -W - 0.06f, -B.Drum), B.At(L, W + 0.06f, -B.Drum), 0.085f, 24, 0.006f);
    M.Cylinder(B.At(0.f, -W - 0.06f, -B.Drum), B.At(0.f, W + 0.06f, -B.Drum), 0.085f, 24, 0.006f);
    M.Mat = ETerraMat::Steel;
    for (float Y : {-0.30f, 0.30f}) { M.Strut(B.At(0.05f, Y, -0.036f), B.At(L - 0.05f, Y, -0.036f), B.Up(), 0.035f, 0.012f, 0.004f); }
    M.Mat = ETerraMat::Frame;
    M.Box(B.At(L - 0.02f, W + 0.21f, -B.Drum - 0.02f), V3(0.13f, 0.075f, 0.14f), 0.024f);
    D.Mat = ETerraMat::Rubber;
    for (float Q : {-0.03f, 0.03f}) { D.Hose(B.At(L - 0.10f + Q, W + 0.25f, -0.26f), V3(-0.80f + Q, 0.86f, 0.86f), V3(-0.12f, 0.06f, 0.f), 0.013f); }
}

void ChassisMesh(FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Paint;
    for (float S : {-1.f, 1.f})
    {
        IBeam(M, V3(-1.42f, S * 0.80f, 0.70f), V3(2.95f, S * 0.80f, 0.70f), V3(0, 0, 1), 0.23f, 0.13f);
        for (float X = -1.1f; X < 2.8f; X += 0.55f) { M.Strut(V3(X, S * 0.835f, 0.61f), V3(X, S * 0.835f, 0.79f), V3(0, S, 0), 0.009f, 0.030f, 0.f); }
        M.Mat = ETerraMat::Frame;
        for (float X : {-0.35f, 1.25f}) { M.Box(V3(X, S * 0.98f, 0.56f), V3(0.20f, 0.20f, 0.075f), 0.018f); }
        M.Mat = ETerraMat::Paint;
        TerraParts::Lamp(M, V3(2.99f, S * 0.80f, 0.90f), S * 8.f, 0.070f);
        M.Mat = ETerraMat::Paint;
    }
    M.Mat = ETerraMat::Frame;
    for (float X : {-1.36f, -0.80f}) { M.Strut(V3(X, -0.78f, 0.72f), V3(X, 0.78f, 0.72f), V3(1, 0, 0), 0.080f, 0.040f, 0.010f); }
    M.Strut(V3(2.88f, -0.78f, 0.62f), V3(2.88f, 0.78f, 0.62f), V3(1, 0, 0), 0.050f, 0.035f, 0.010f);
    // Power pack over the belt: deck, engine cover, radiator, exhaust, fuel tank beside.
    M.Mat = ETerraMat::Paint;
    M.Box(V3(2.24f, -0.42f, 1.06f), V3(0.68f, 0.43f, 0.028f), 0.008f);
    for (float X : {1.64f, 2.84f}) { for (float Y : {-0.79f, -0.06f}) { M.Strut(V3(X, Y, Y < -0.5f ? 0.80f : 0.98f), V3(X, Y, 1.05f), V3(1, 0, 0), 0.040f, 0.035f, 0.008f); } }
    for (float X : {1.64f, 2.84f}) { M.Strut(V3(X, -0.80f, 0.99f), V3(X, 0.80f, 0.99f), V3(1, 0, 0), 0.040f, 0.030f, 0.008f); M.Strut(V3(X, 0.79f, 0.80f), V3(X, 0.79f, 1.02f), V3(0, 1, 0), 0.040f, 0.035f, 0.008f); }
    TerraParts::Hood(M, V3(2.22f, -0.42f, 1.52f), V3(0.62f, 0.39f, 0.43f), 3);
    M.Mat = ETerraMat::Frame;
    M.Box(V3(2.855f, -0.42f, 1.50f), V3(0.022f, 0.35f, 0.36f), 0.010f);
    M.Grille(V3(2.885f, -0.42f, 1.50f), V2(0.31f, 0.31f), 11);
    TerraParts::Exhaust(M, V3(1.88f, -0.24f, 1.96f), 0.72f);
    TerraParts::Tank(M, V3(2.42f, 0.42f, 1.27f), V3(0.36f, 0.30f, 0.20f), 1.f);
    // Beacon on a post.
    M.Mat = ETerraMat::Frame;
    M.Tube({V3(2.62f, -0.66f, 1.94f), V3(2.62f, -0.66f, 2.36f)}, 0.016f, 10);
    M.Cylinder(V3(2.62f, -0.66f, 2.35f), V3(2.62f, -0.66f, 2.385f), 0.062f, 20, 0.006f);
    M.Mat = ETerraMat::BrakeLamp;
    M.Cylinder(V3(2.62f, -0.66f, 2.385f), V3(2.62f, -0.66f, 2.50f), 0.050f, 20, 0.018f);
    D.Mat = ETerraMat::Rubber;
    D.Hose(V3(2.0f, -0.80f, 1.04f), V3(0.9f, -0.76f, 0.86f), V3(0.f, -0.04f, -0.07f), 0.016f);
    D.Hose(V3(2.05f, -0.80f, 1.04f), V3(0.2f, -0.76f, 0.86f), V3(0.f, -0.05f, -0.09f), 0.014f);
    Stripes(M, V3(2.985f, -0.74f, 0.545f), V3(2.985f, 0.74f, 0.545f), V3(0, 0, 1), V3(1, 0, 0), 0.10f);
}

void TracksMesh(FTerraMesh& M, FTerraMesh& D)
{
    FTerraTrack T;
    T.bUsed = true;
    T.HalfLength = 1.36f; T.Radius = 0.31f; T.Side = 1.16f; T.Width = 0.44f; T.Grouser = 0.045f;
    const float Zc = T.Radius + T.Grouser, L = T.HalfLength, Loop = 4.f * L + UE_TWO_PI * T.Radius;
    const int32 Shoes = FMath::RoundToInt32(Loop / 0.17f);
    T.Pitch = Loop / float(Shoes);
    const FTerraMesh::FScope Sm(M, V3(0.45f, 0.f, 0.f)), Sd(D, V3(0.45f, 0.f, 0.f));
    for (float S : {-1.f, 1.f})
    {
        TerraParts::TrackFrame(M, D, T, S);
        for (int32 I = 0; I < Shoes; ++I)
        {
            float W = (float(I) + 0.5f) * T.Pitch;
            V3 P, N;
            const float Arc = UE_PI * T.Radius;
            if (W < 2.f * L) { P = V3(-L + W, 0.f, Zc + T.Radius); N = V3(0, 0, 1); }
            else if ((W -= 2.f * L) < Arc) { const float A = W / T.Radius; N = V3(FMath::Sin(A), 0.f, FMath::Cos(A)); P = V3(L, 0.f, Zc) + N * T.Radius; }
            else if ((W -= Arc) < 2.f * L) { P = V3(L - W, 0.f, Zc - T.Radius); N = V3(0, 0, -1); }
            else { W -= 2.f * L; const float A = UE_PI + W / T.Radius; N = V3(FMath::Sin(A), 0.f, FMath::Cos(A)); P = V3(-L, 0.f, Zc) + N * T.Radius; }
            const FTerraMesh::FScope Link(M, V3(P.X, S * T.Side, P.Z), FRotator3f(FMath::RadiansToDegrees(FMath::Atan2(-N.X, N.Z)), 0.f, 0.f));
            TerraParts::TrackShoe(M, T);
        }
    }
}

void OutletMesh(FTerraMesh& M, FTerraMesh& D)
{
    const FBelt& B = Outlet;
    const float L = B.Length();
    Belt(M, B);
    BeltFrame(M, D, B);
    for (float S : {-1.f, 1.f})
    {
        const V3 Out(0, S, 0);
        // Skirts under the jaws with rubber seals.
        M.Mat = ETerraMat::Paint;
        M.Slab({B.At(0.0f, S * 0.36f, 0.08f), B.At(1.9f, S * 0.36f, 0.10f), B.At(1.9f, S * 0.40f, 0.26f), B.At(0.0f, S * 0.40f, 0.26f)}, Out, 0.010f, 0.003f);
        M.Mat = ETerraMat::Paint;
        Leg(M, B.At(3.95f, S * 0.49f, -0.24f), V3(3.42f, S * 0.62f, 0.f), V3(1, 0, 0), 0.044f);
        M.Strut(V3(2.90f, S * 0.70f, 0.70f), B.At(3.90f, S * 0.52f, -0.18f), Out, 0.028f, 0.018f, 0.006f);
        // Cheeks of the head: the front stays open so that the fall is seen.
        M.Slab({B.At(L - 0.42f, S * 0.42f, 0.02f), B.At(L + 0.16f, S * 0.42f, -0.20f), B.At(L + 0.26f, S * 0.42f, 0.04f), B.At(L + 0.10f, S * 0.42f, 0.27f), B.At(L - 0.42f, S * 0.42f, 0.27f)}, Out, 0.012f, 0.004f);
        Stripes(M, B.At(L - 0.85f, S * 0.525f, -0.215f), B.At(L + 0.18f, S * 0.525f, -0.215f), B.Up(), Out, 0.15f);
        D.Mat = ETerraMat::Frame;
        for (float X = 1.9f; X < L - 0.6f; X += 0.8f) { D.Tube({B.At(X, S * 0.51f, -0.08f), B.At(X, S * 0.58f, -0.03f), B.At(X, S * 0.58f, 0.10f)}, 0.007f, 6); }
        D.Mat = ETerraMat::Accent;
        D.Tube({B.At(1.8f, S * 0.58f, 0.09f), B.At(3.0f, S * 0.58f, 0.075f), B.At(L - 0.4f, S * 0.58f, 0.09f)}, 0.0045f, 6);
    }
    M.Mat = ETerraMat::Paint;
    M.Strut(V3(3.42f, -0.55f, 0.45f), V3(3.42f, 0.55f, 0.45f), V3(1, 0, 0), 0.030f, 0.022f, 0.007f);
    M.Strut(B.At(L + 0.05f, -0.43f, 0.28f), B.At(L + 0.05f, 0.43f, 0.28f), B.Up(), 0.040f, 0.010f, 0.004f);
    Motor(M, B.At(L, 0.80f, -0.12f), 0.105f, 0.13f, -1.f);
    M.Mat = ETerraMat::Frame;
    M.Box(B.At(L, 0.60f, -0.13f), V3(0.10f, 0.06f, 0.11f), 0.016f);
    M.Mat = ETerraMat::Rubber;
    M.Box(B.At(L + 0.02f, 0.f, -2.f * B.Drum - 0.045f), V3(0.012f, B.Half, 0.045f), 0.003f);
}

void DeckMesh(FTerraMesh& M, FTerraMesh& D)
{
    const float X0 = -0.55f, X1 = 2.75f, Yi = 1.10f, Yo = 1.76f, Z = 1.04f;
    // Bar grating between edge channels.
    M.Mat = ETerraMat::Frame;
    for (float X = X0 + 0.04f; X < X1; X += 0.045f) { D.Mat = ETerraMat::Frame; D.Box(V3(X, -0.5f * (Yi + Yo), Z), V3(0.0035f, 0.5f * (Yo - Yi), 0.016f), 0.f); }
    for (float Y = Yi + 0.05f; Y < Yo; Y += 0.11f) { M.Box(V3(0.5f * (X0 + X1), -Y, Z + 0.004f), V3(0.5f * (X1 - X0), 0.004f, 0.012f), 0.f); }
    M.Mat = ETerraMat::Paint;
    for (float Y : {Yi, Yo}) { M.Strut(V3(X0, -Y, Z - 0.02f), V3(X1, -Y, Z - 0.02f), V3(0, -1, 0), 0.045f, 0.012f, 0.005f); }
    for (float X : {X0, X1}) { M.Strut(V3(X, -Yi, Z - 0.02f), V3(X, -Yo, Z - 0.02f), V3(X < 1.f ? -1.f : 1.f, 0, 0), 0.045f, 0.012f, 0.005f); }
    for (float X : {-0.40f, 0.70f, 1.75f, 2.65f})
    {
        M.Strut(V3(X, -0.84f, 0.74f), V3(X, -Yo + 0.03f, Z - 0.07f), V3(1, 0, 0), 0.028f, 0.020f, 0.006f);
        M.Strut(V3(X, -0.84f, Z - 0.05f), V3(X, -Yo, Z - 0.05f), V3(1, 0, 0), 0.024f, 0.020f, 0.006f);
    }
    // Rails with knee bar and toe board; the gap in the middle is for the ladder.
    const float Yr = Yo - 0.02f, La = 1.95f, Lb = 2.45f;
    M.Mat = ETerraMat::Accent;
    TerraParts::Rail(M, {V3(X0 + 0.03f, -Yi - 0.03f, Z), V3(X0 + 0.03f, -Yi - 0.03f, Z + 1.05f), V3(X0 + 0.03f, -Yr, Z + 1.05f), V3(La, -Yr, Z + 1.05f), V3(La, -Yr, Z)}, 0.018f);
    TerraParts::Rail(M, {V3(X0 + 0.03f, -Yi - 0.05f, Z + 0.52f), V3(X0 + 0.03f, -Yr, Z + 0.52f), V3(La, -Yr, Z + 0.52f)}, 0.013f);
    for (float X : {0.27f, 1.10f}) { TerraParts::Rail(M, {V3(X, -Yr, Z), V3(X, -Yr, Z + 1.04f)}, 0.016f); }
    TerraParts::Rail(M, {V3(Lb, -Yr, Z), V3(Lb, -Yr, Z + 1.05f), V3(X1 - 0.03f, -Yr, Z + 1.05f), V3(X1 - 0.03f, -Yi - 0.03f, Z + 1.05f), V3(X1 - 0.03f, -Yi - 0.03f, Z)}, 0.018f);
    M.Mat = ETerraMat::Paint;
    M.Strut(V3(X0, -Yo + 0.005f, Z + 0.07f), V3(La, -Yo + 0.005f, Z + 0.07f), V3(0, -1, 0), 0.055f, 0.005f, 0.002f);
    Stripes(M, V3(La, -Yo - 0.012f, Z - 0.065f), V3(X0, -Yo - 0.012f, Z - 0.065f), V3(0, 0, 1), V3(0, -1, 0), 0.09f);
    TerraParts::Ladder(M, V3(2.20f, -Yo - 0.26f, 0.10f), V3(2.20f, -Yo - 0.01f, Z + 0.02f), 0.23f, 4);
    M.Mat = ETerraMat::Accent;
    for (float X : {La, Lb}) { TerraParts::Rail(M, {V3(X, -Yo - 0.27f, 0.42f), V3(X, -Yo - 0.17f, Z + 0.55f), V3(X, -Yr, Z + 0.92f)}, 0.014f); }
    // Control cabinet facing the walkway.
    M.Mat = ETerraMat::Paint;
    M.Box(V3(1.32f, -1.13f, Z + 0.66f), V3(0.24f, 0.10f, 0.32f), 0.016f);
    M.Mat = ETerraMat::Frame;
    for (float X : {1.16f, 1.48f}) { M.Strut(V3(X, -1.13f, Z), V3(X, -1.13f, Z + 0.35f), V3(0, -1, 0), 0.020f, 0.020f, 0.004f); }
    M.Box(V3(1.32f, -1.235f, Z + 0.68f), V3(0.20f, 0.008f, 0.26f), 0.004f);
    M.Mat = ETerraMat::Glass;
    M.Box(V3(1.32f, -1.246f, Z + 0.80f), V3(0.13f, 0.003f, 0.08f), 0.001f);
    M.Mat = ETerraMat::BrakeLamp;
    M.Cylinder(V3(1.22f, -1.243f, Z + 0.54f), V3(1.22f, -1.285f, Z + 0.54f), 0.036f, 18, 0.010f);
    M.Mat = ETerraMat::Lamp;
    for (float X : {1.33f, 1.42f}) { M.Cylinder(V3(X, -1.243f, Z + 0.54f), V3(X, -1.262f, Z + 0.54f), 0.018f, 14, 0.005f); }
}

// Everything that stands still, in one mesh: few draw calls.
void BodyMesh(FTerraMesh& M, FTerraMesh& D)
{
    HouseMesh(M, D);
    HopperMesh(M, D);
    ChassisMesh(M, D);
    TracksMesh(M, D);
    OutletMesh(M, D);
    DeckMesh(M, D);
}

void JawMesh(FTerraMesh& M, FTerraMesh& D) // origin on the eccentric shaft
{
    M.Mat = ETerraMat::Accent;
    M.Cylinder(V3(0, -0.46f, 0), V3(0, 0.46f, 0), 0.215f, 36, 0.02f);
    M.Prism({V2(-0.06f, 0.20f), V2(-0.33f, 0.02f), V2(-0.76f, -0.98f), V2(-0.62f, -1.06f), V2(-0.40f, -0.92f), V2(0.16f, -0.14f)}, -0.44f, 0.44f, 0.02f);
    for (float Y : {-0.30f, 0.f, 0.30f}) { M.Prism({V2(0.02f, -0.18f), V2(-0.42f, -0.86f), V2(-0.32f, -0.94f), V2(0.14f, -0.30f)}, Y - 0.03f, Y + 0.03f, 0.008f); }
    M.Mat = ETerraMat::Steel;
    const V3 Top(-0.345f, 0.f, 0.03f), Foot(-0.785f, 0.f, -0.985f), N(-0.918f, 0.f, 0.397f);
    for (int32 I = 0; I < 10; ++I) { const float Y = -0.396f + 0.088f * I; M.Strut(Top + N * 0.02f + V3(0, Y, 0), Foot + N * 0.02f + V3(0, Y, 0), N, 0.030f, 0.030f, 0.016f); }
    M.Strut(Top, Foot, N, 0.44f, 0.014f, 0.004f);
    D.Mat = ETerraMat::Steel;
    for (float Y : {-0.36f, 0.36f}) { D.Cylinder(V3(-0.10f, Y, 0.18f), V3(-0.10f, Y, 0.235f), 0.024f, 6, 0.004f); }
}

void FlyWheelMesh(FTerraMesh& M, FTerraMesh& D)
{
    const float R = FlyRadius;
    M.Mat = ETerraMat::Frame;
    M.Lathe({V2(-0.085f, R - 0.11f), V2(-0.085f, R - 0.02f), V2(-0.065f, R), V2(-0.050f, R), V2(-0.038f, R - 0.02f), V2(-0.026f, R), V2(-0.012f, R), V2(0.f, R - 0.02f), V2(0.012f, R), V2(0.026f, R), V2(0.038f, R - 0.02f), V2(0.050f, R), V2(0.065f, R),
             V2(0.085f, R - 0.02f), V2(0.085f, R - 0.11f), V2(-0.085f, R - 0.11f)}, 64);
    for (int32 I = 0; I < 6; ++I)
    {
        const float A = UE_TWO_PI * float(I) / 6.f;
        const V3 Dd(FMath::Cos(A), 0.f, FMath::Sin(A));
        M.Strut(Dd * 0.10f, Dd * (R - 0.10f), V3(0, 1, 0), 0.050f, 0.028f, 0.018f);
    }
    M.Cylinder(V3(0, -0.075f, 0), V3(0, 0.075f, 0), 0.135f, 28, 0.016f);
    TArray<V2> W; // counterweight, so that the turning reads from afar
    for (int32 I = 0; I <= 8; ++I) { const float A = 0.55f + 0.98f * float(I) / 8.f; W.Add(V2(FMath::Cos(A), FMath::Sin(A)) * (R - 0.10f)); }
    for (int32 I = 8; I >= 0; --I) { const float A = 0.55f + 0.98f * float(I) / 8.f; W.Add(V2(FMath::Cos(A), FMath::Sin(A)) * (R - 0.25f)); }
    M.Mat = ETerraMat::Accent;
    M.Prism(W, -0.082f, 0.082f, 0.012f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(0, -0.10f, 0), V3(0, 0.10f, 0), 0.062f, 24, 0.006f);
    for (float S : {-1.f, 1.f}) { D.Mat = ETerraMat::Steel; D.Bolts(V3(0, S * 0.078f, 0), 0.10f, 6, 0.016f, S); }
}

void PanMesh(FTerraMesh& M, FTerraMesh& D) // one steel plate of the apron, X along the way, Z out
{
    const float P = 0.5f * Apron.Loop() / float(Pans);
    M.Mat = ETerraMat::Steel;
    M.Box(V3(0.f, 0.f, -0.010f), V3(P + 0.010f, Apron.Half, 0.010f), 0.004f);
    M.Strut(V3(-P + 0.03f, -Apron.Half + 0.01f, 0.012f), V3(-P + 0.03f, Apron.Half - 0.01f, 0.012f), V3(0, 0, 1), 0.018f, 0.022f, 0.007f);
    M.Mat = ETerraMat::Frame;
    for (float Y : {-0.30f, 0.30f}) { M.Box(V3(0.f, Y, -0.040f), V3(P * 0.9f, 0.018f, 0.022f), 0.005f); }
    D.Mat = ETerraMat::Steel;
    for (float Y : {-0.34f, -0.26f, 0.26f, 0.34f}) { D.Cylinder(V3(0.02f, Y, 0.f), V3(0.02f, Y, 0.007f), 0.016f, 6, 0.002f); }
}

void CleatMesh(FTerraMesh& M, FTerraMesh& D) // V rib of the belt, bent to its trough
{
    M.Mat = ETerraMat::Rubber;
    const auto At = [](float Y) { const float Q = FMath::Max(0.f, FMath::Abs(Y) / Outlet.Half - 0.36f) / 0.64f; return V3(0.16f - 0.75f * FMath::Abs(Y), Y, Outlet.Trough * Q + 0.004f); };
    for (float S : {-1.f, 1.f}) { M.Strut(At(0.f), At(S * 0.13f), V3(0, 0, 1), 0.012f, 0.009f, 0.004f); M.Strut(At(S * 0.13f), At(S * 0.32f), V3(0, 0, 1), 0.012f, 0.009f, 0.004f); }
    (void)D;
}

// Broken stone or clod with a radius of 1 m, scaled by the actor and drawn with the material of the grains.
void Lump(FTerraMesh& M, int32 Seed, int32 Planes, float Rough, float Core)
{
    constexpr int32 Detail = 5;
    FRandomStream R(Seed);
    struct FCut { V3 N; float D; };
    TArray<FCut> Cuts;
    for (int32 K = 0; K < Planes; ++K) { Cuts.Add({V3(R.GetUnitVector()), float(R.FRandRange(0.62f, 0.90f))}); }
    const V3 Squash(1.f, float(R.FRandRange(0.76f, 0.95f)), float(R.FRandRange(0.62f, 0.85f)));
    const FVector Off(R.FRandRange(0.f, 50.f), R.FRandRange(0.f, 50.f), R.FRandRange(0.f, 50.f));
    const auto Shape = [&](const V3& N)
    {
        float Rad = 1.f + Rough * float(FMath::PerlinNoise3D(FVector(N) * 1.7 + Off)) + 0.35f * Rough * float(FMath::PerlinNoise3D(FVector(N) * 4.3 + Off));
        for (const FCut& C : Cuts) { const float A = N.Dot(C.N); if (A > 0.05f) { Rad = FMath::Min(Rad, C.D / A); } }
        return N * Rad * Squash;
    };
    FTerraVehSection& Out = M.Sections[int32(ETerraMat::Steel)];
    for (int32 Side = 0; Side < 6; ++Side) // cube sphere
    {
        V3 N(0, 0, 0), U(0, 0, 0);
        N[Side / 2] = Side & 1 ? 1.f : -1.f;
        U[(Side / 2 + 1) % 3] = 1.f;
        const V3 W = N.Cross(U);
        const auto At = [&](int32 I, int32 J) { const auto Q = [&](int32 T) { return FMath::Tan((float(T) / Detail * 2.f - 1.f) * UE_PI * 0.25f); }; return (N + U * Q(I) + W * Q(J)).GetSafeNormal(); };
        for (int32 I = 0; I < Detail; ++I)
        {
            for (int32 J = 0; J < Detail; ++J)
            {
                const V3 D[4] = {At(I, J), At(I + 1, J), At(I + 1, J + 1), At(I, J + 1)};
                const int32 Order[2][3] = {{0, 1, 2}, {0, 2, 3}};
                for (const auto& O : Order)
                {
                    const V3 P[3] = {Shape(D[O[0]]), Shape(D[O[1]]), Shape(D[O[2]])};
                    V3 F = (P[1] - P[0]).Cross(P[2] - P[0]).GetSafeNormal();
                    if (F.Dot(P[0]) < 0.f) { F = -F; }
                    int32 Id[3];
                    for (int32 K = 0; K < 3; ++K)
                    {
                        const V3 E = D[O[K]], T = V3(E.Y, E.Z, E.X).Cross(E).GetSafeNormal() * 0.04f, B = E.Cross(T);
                        V3 S = (Shape((E + T).GetSafeNormal()) - Shape((E - T).GetSafeNormal())).Cross(Shape((E + B).GetSafeNormal()) - Shape((E - B).GetSafeNormal())).GetSafeNormal();
                        if (S.Dot(E) < 0.f) { S = -S; }
                        Id[K] = Out.Add(P[K], (S * 0.35f + F * 0.65f).GetSafeNormal(), V2(Core, 0.f), FColor(0, 0, 255, 0));
                    }
                    if ((P[1] - P[0]).Cross(P[2] - P[0]).Dot(F) > 0.f) { Swap(Id[1], Id[2]); }
                    Out.Tri.Append({Id[0], Id[1], Id[2]});
                }
            }
        }
    }
}
void Stone0(FTerraMesh& M, FTerraMesh&) { Lump(M, 11, 11, 0.16f, 0.f); }
void Stone1(FTerraMesh& M, FTerraMesh&) { Lump(M, 27, 9, 0.20f, 0.f); }
void Stone2(FTerraMesh& M, FTerraMesh&) { Lump(M, 58, 13, 0.14f, 0.f); }
void Clod0(FTerraMesh& M, FTerraMesh&) { Lump(M, 71, 5, 0.70f, 1.f); }
void Clod1(FTerraMesh& M, FTerraMesh&) { Lump(M, 93, 4, 0.85f, 1.f); }

void WasherMesh(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : {-1.f, 1.f})
    {
        const float Y = S * WashY;
        const V3 In(0.f, -S, 0.f);
        M.Mat = ETerraMat::Frame;
        M.Box(V3(0.f, Y + S * 0.12f, -0.12f), V3(1.45f, 0.36f, 0.24f), 0.025f); // footing, deep enough for uneven ground
        for (float X : {-1.05f, 1.05f})
        {
            M.Mat = ETerraMat::Paint;
            M.Strut(V3(X, Y, 0.12f), V3(X, Y, 3.25f), In, 0.06f, 0.06f, 0.010f);
            M.Strut(V3(X, Y + S * 0.05f, 1.35f), V3(X, Y + S * 0.42f, 0.12f), V3(1.f, 0.f, 0.f), 0.035f, 0.035f, 0.006f); // brace
            M.Mat = ETerraMat::Frame;
            M.Box(V3(X, Y, 0.135f), V3(0.13f, 0.13f, 0.012f), 0.004f);
            for (float A : {-0.09f, 0.09f}) { for (float B : {-0.09f, 0.09f}) { D.Mat = ETerraMat::Steel; D.Cylinder(V3(X + A, Y + B, 0.145f), V3(X + A, Y + B, 0.172f), 0.014f, 6, 0.003f); } }
            // Striped bollard in front of each post
            const float Out = X > 0.f ? 1.75f : -1.75f;
            for (int32 K = 0; K < 5; ++K) { M.Mat = K & 1 ? ETerraMat::Rubber : ETerraMat::Accent; M.Cylinder(V3(Out, Y, 0.2f * K - (K ? 0.f : 0.3f)), V3(Out, Y, 0.2f * (K + 1)), 0.085f, 20, 0.004f); }
        }
        M.Mat = ETerraMat::Paint;
        for (float Z : {0.55f, 1.85f, 3.20f}) { M.Strut(V3(-1.05f, Y, Z), V3(1.05f, Y, Z), In, 0.045f, 0.035f, 0.008f); }
        // Splash wall of folded sheet
        M.Mat = ETerraMat::Frame;
        TArray<V3> Wall;
        constexpr int32 Cols = 41;
        for (float Z : {0.30f, 3.10f}) { for (int32 K = 0; K < Cols; ++K) { const float Fold[4] = {0.f, 0.f, 0.035f, 0.035f}; Wall.Add(V3(-1.0f + 2.0f * float(K) / float(Cols - 1), Y + S * (0.075f + Fold[K & 3]), Z)); } }
        M.Sheet(Wall, Cols, 0.004f);
        // Risers with their nozzles, fed from below
        for (float X : WashX)
        {
            M.Mat = ETerraMat::Steel;
            M.Tube({V3(X, Y - S * 0.12f, 0.24f), V3(X, Y - S * 0.12f, WashTop + 0.06f)}, 0.024f, 12);
            for (int32 K = 0; K < 6; ++K)
            {
                const float Z = FMath::Lerp(0.40f, WashTop, float(K) / 5.f);
                M.Mat = ETerraMat::Chrome;
                M.Cylinder(V3(X, Y - S * 0.13f, Z), V3(X, S * (WashNozzleY + 0.02f), Z), 0.017f, 12, 0.003f);
                D.Mat = ETerraMat::Frame;
                D.Cylinder(V3(X - 0.035f, Y - S * 0.12f, Z), V3(X + 0.035f, Y - S * 0.12f, Z), 0.033f, 12, 0.003f);
            }
        }
        M.Mat = ETerraMat::Steel;
        M.Tube({V3(WashX[0], Y - S * 0.12f, 0.26f), V3(WashX[1], Y - S * 0.12f, 0.26f)}, 0.028f, 12);
    }
    // Water tank on saddles behind the right frame, pump and hose
    const V3 Tank(0.f, WashY + 1.25f, 0.98f);
    M.Mat = ETerraMat::Accent;
    {
        FTerraMesh::FScope Lie(M, Tank, FRotator3f(0.f, -90.f, 0.f));
        const float R = 0.62f, L = 1.05f;
        M.Lathe({V2(-L - 0.16f, 0.f), V2(-L - 0.13f, 0.26f), V2(-L - 0.05f, 0.48f), V2(-L, R), V2(-0.36f, R), V2(-0.33f, R + 0.018f), V2(-0.27f, R + 0.018f), V2(-0.24f, R),
            V2(0.24f, R), V2(0.27f, R + 0.018f), V2(0.33f, R + 0.018f), V2(0.36f, R), V2(L, R), V2(L + 0.05f, 0.48f), V2(L + 0.13f, 0.26f), V2(L + 0.16f, 0.f)}, 40);
    }
    M.Mat = ETerraMat::Frame;
    M.Cylinder(Tank + V3(0.f, 0.f, 0.58f), Tank + V3(0.f, 0.f, 0.70f), 0.17f, 24, 0.012f); // lid
    for (float X : {-0.72f, 0.72f})
    {
        M.Box(V3(X, Tank.Y, 0.24f), V3(0.06f, 0.56f, 0.20f), 0.01f);
        for (float A : {-1.f, 1.f}) { M.Strut(V3(X, Tank.Y + A * 0.50f, 0.30f), V3(X, Tank.Y + A * 0.60f, 0.86f), V3(1.f, 0.f, 0.f), 0.05f, 0.03f, 0.006f); }
    }
    M.Box(V3(0.f, Tank.Y, -0.06f), V3(1.55f, 0.72f, 0.14f), 0.02f);
    M.Box(V3(1.32f, Tank.Y, 0.12f), V3(0.18f, 0.42f, 0.04f), 0.006f);
    Motor(M, V3(1.32f, Tank.Y + 0.05f, 0.34f), 0.16f, 0.22f, 1.f);
    M.Hose(V3(1.32f, Tank.Y - 0.22f, 0.34f), V3(WashX[1], WashY + 0.13f, 0.30f), V3(0.10f, 0.f, -0.12f), 0.028f);
    M.Hose(V3(1.10f, Tank.Y, 0.62f), V3(1.32f, Tank.Y + 0.02f, 0.50f), V3(0.12f, 0.f, 0.05f), 0.028f);
}

// One section of concrete pipe with its bell, the thick collar that takes the end of the one before.
void PipeMesh(FTerraMesh& M, FTerraMesh&)
{
    FTerraMesh::FScope S(M, V3(0.f, 0.f, PipeInner), FRotator3f(0.f, -90.f, 0.f));
    const float L = PipeSection, I = PipeInner, O = PipeOuter, B = O + 0.09f, E = 0.014f;
    M.Mat = ETerraMat::Frame;
    M.Lathe({V2(0.f, I), V2(0.f, B - E), V2(E, B), V2(0.22f, B), V2(0.30f, O), V2(L - E, O), V2(L, O - E), V2(L, I + E), V2(L - E, I), V2(0.f, I)}, 40);
}
}

const FPiece& Piece(EPiece Id)
{
    static const FPiece All[int32(EPiece::Count)] = {
        {&BodyMesh, 0.f, false},
        {&JawMesh, 1.87f, false}, {&FlyWheelMesh, 1.87f, false}, {&PanMesh, 0.8f, false}, {&CleatMesh, 0.8f, false},
        {&Stone0, 0.f, true}, {&Stone1, 0.f, true}, {&Stone2, 0.f, true}, {&Clod0, 0.f, true}, {&Clod1, 0.f, true},
        {&PipeMesh, 0.f, false}, {&WasherMesh, 0.f, false}, {&PumpMesh, 0.f, false}, {&PumpWheelMesh, 0.9f, false}};
    return All[int32(Id)];
}

float RockDust(EPiece Id, const V3& P)
{
    const auto Near = [&P](const V3& C, float R) { return FMath::Clamp(1.f - (P - C).Size() / R, 0.f, 1.f); };
    if (Id >= EPiece::Pipe) { return 0.f; }
    if (Id == EPiece::Jaw || Id == EPiece::FlyWheel) { return Id == EPiece::Jaw ? 0.35f : 0.10f; }
    if (Id == EPiece::Pan || Id == EPiece::Cleat) { return 0.30f; }
    const float Clean = P.X > -0.5f && P.X < 3.f ? 1.f - 0.75f * FMath::Clamp((FMath::Abs(P.Y) - 0.8f) * 5.f, 0.f, 1.f) : 1.f; // guards and walkway stay readable
    // Round the mouth of the jaws, along the apron, and at both ends of the belt.
    return Clean * FMath::Max(0.75f * FMath::Max(Near(V3(-0.45f, 0.f, 2.2f), 1.6f), 0.8f * Near(V3(-3.4f, 0.f, 0.5f), 1.4f)), 0.75f * FMath::Max(Near(V3(4.2f, 0.f, 1.1f), 1.3f), Near(V3(0.1f, 0.f, 0.6f), 1.3f)));
}
}