// Motocross bike of the 450 class, our own make: twin-spar frame, engine, plastics, exhaust, swingarm with linkage and shock.
// Real proportions: wheelbase 1.48 m, seat 0.95 m, bars 1.27 m high and 0.82 m wide, 21 and 19 inch wheels.
// Materials of the kit stand for: Paint coloured plastic, Accent white plastic, Interior black plastic and seat cover, Frame bare aluminium,
// Steel cast magnesium, Chrome polished steel, BrakeLamp anodised parts. See MATERIALS.md.
#include "Vehicles/TerraBikeShapes.h"

using terra::EPart;

namespace TerraParts
{
namespace Moto
{
constexpr float Arm = 0.56569f; // m, swingarm from its bearing to the axle

// Shell over the centre line. Rows: x, half width, height of the crown. Shape: drop of the sides, roundness, dip of the middle.
static void Loft(FTerraMesh& M, const TArray<V3>& Rows, const TArray<V3>& Shape, int32 Steps, int32 Cols, float Thick = 0.0032f)
{
    TArray<V3> G;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const V3 R = Curve(Rows, float(I) / float(Steps)), S = Curve(Shape, float(I) / float(Steps));
        for (int32 C = 0; C < Cols; ++C)
        {
            const float T = 2.f * float(C) / float(Cols - 1) - 1.f;
            G.Add(V3(R.X, R.Y * FMath::Sin(T * UE_HALF_PI), R.Z - S.X * FMath::Pow(FMath::Abs(T), S.Y) - S.Z * (1.f - T * T)));
        }
    }
    M.Sheet(G, Cols, Thick);
}

static void Chassis(FTerraMesh& M, FTerraMesh& D)
{
    const terra::Vec3 H = terra::bike::Head();
    const V3 Head(H.x, 0.f, H.z), Axis(-FMath::Sin(terra::bike::kRake), 0.f, FMath::Cos(terra::bike::kRake));
    const V3 Foot = Head - Axis * 0.082f;
    // Steering head with its bearings, box behind it, downtube.
    M.Mat = ETerraMat::Frame;
    M.Cylinder(Foot, Head + Axis * 0.084f, 0.0290f, 30, 0.003f);
    M.Cylinder(Foot - Axis * 0.001f, Foot + Axis * 0.016f, 0.0325f, 30, 0.002f);
    M.Cylinder(Head + Axis * 0.068f, Head + Axis * 0.084f, 0.0325f, 30, 0.002f);
    Sweep(M, { V3(0.385f, 0.f, 0.972f), V3(0.330f, 0.f, 0.945f), V3(0.265f, 0.f, 0.905f) }, { V3(0.040f, 0.026f, 3.4f), V3(0.034f, 0.046f, 3.6f), V3(0.022f, 0.068f, 4.f) }, 10, 22);
    Sweep(M, { V3(0.362f, 0.f, 0.940f), V3(0.346f, 0.f, 0.872f), V3(0.316f, 0.f, 0.795f), V3(0.268f, 0.f, 0.690f), V3(0.246f, 0.f, 0.570f), V3(0.238f, 0.f, 0.460f), V3(0.216f, 0.f, 0.365f) },
          { V3(0.018f, 0.026f, 3.4f), V3(0.018f, 0.022f, 3.4f), V3(0.017f, 0.021f, 3.4f), V3(0.016f, 0.020f, 3.4f), V3(0.016f, 0.020f, 3.4f), V3(0.017f, 0.022f, 3.4f), V3(0.022f, 0.036f, 3.4f) }, 36, 20);
    M.Mat = ETerraMat::Steel;
    for (float Y : { -0.026f, 0.026f }) { M.Prism(Rounded({ V2(0.258f, 0.400f), V2(0.238f, 0.330f), V2(0.180f, 0.332f), V2(0.200f, 0.375f) }, 0.010f), Y * 1.65f - 0.003f, Y * 1.65f + 0.003f, 0.001f); }
    for (float S : { -1.f, 1.f })
    {
        // Forged spars from the head round the engine to the pivot plates; cradle under the engine; subframe.
        M.Mat = ETerraMat::Frame;
        Sweep(M, { V3(0.372f, S * 0.032f, 0.968f), V3(0.300f, S * 0.062f, 0.926f), V3(0.170f, S * 0.106f, 0.848f), V3(0.030f, S * 0.112f, 0.742f), V3(-0.090f, S * 0.107f, 0.634f), V3(-0.158f, S * 0.099f, 0.535f) },
              { V3(0.032f, 0.013f, 3.6f), V3(0.038f, 0.0135f, 3.8f), V3(0.035f, 0.0125f, 3.8f), V3(0.032f, 0.0120f, 3.8f), V3(0.035f, 0.0130f, 3.8f), V3(0.042f, 0.0140f, 3.8f) }, 44, 24);
        M.Prism(Rounded({ V2(-0.108f, 0.600f), V2(-0.200f, 0.575f), V2(-0.236f, 0.440f), V2(-0.216f, 0.325f), V2(-0.150f, 0.292f), V2(-0.112f, 0.325f), V2(-0.148f, 0.430f), V2(-0.142f, 0.510f) }, 0.024f, 6), S * 0.0985f - 0.010f, S * 0.0985f + 0.010f, 0.005f);
        Sweep(M, { V3(0.215f, S * 0.028f, 0.362f), V3(0.178f, S * 0.066f, 0.305f), V3(0.080f, S * 0.080f, 0.291f), V3(-0.070f, S * 0.082f, 0.290f), V3(-0.158f, S * 0.092f, 0.312f) },
              { V3(0.013f, 0.014f, 3.2f), V3(0.011f, 0.013f, 3.2f), V3(0.010f, 0.012f, 3.2f), V3(0.010f, 0.012f, 3.2f), V3(0.014f, 0.012f, 3.2f) }, 26, 16);
        Sweep(M, { V3(0.010f, S * 0.099f, 0.760f), V3(-0.150f, S * 0.090f, 0.812f), V3(-0.380f, S * 0.080f, 0.872f), V3(-0.660f, S * 0.054f, 0.928f) }, { V3(0.0120f, 0.0085f, 3.2f), V3(0.0120f, 0.0085f, 3.2f), V3(0.0110f, 0.0080f, 3.2f), V3(0.0090f, 0.0070f, 3.2f) }, 18, 14);
        Sweep(M, { V3(-0.165f, S * 0.096f, 0.575f), V3(-0.300f, S * 0.088f, 0.730f), V3(-0.440f, S * 0.078f, 0.884f) }, { V3(0.0100f, 0.0075f, 3.2f), V3(0.0095f, 0.0070f, 3.2f), V3(0.0095f, 0.0070f, 3.2f) }, 12, 14);
        D.Mat = ETerraMat::Frame;
        D.Weld(V3(-0.110f, S * 0.112f, 0.602f), V3(-0.198f, S * 0.110f, 0.577f), 0.0032f);
        D.Weld(V3(0.352f, S * 0.030f, 0.930f), V3(0.392f, S * 0.028f, 0.985f), 0.0032f);
        // Bearing of the swingarm, engine mounts, head stays.
        M.Mat = ETerraMat::Chrome;
        M.Cylinder(V3(-0.18f, S * 0.106f, 0.42f), V3(-0.18f, S * 0.114f, 0.42f), 0.0170f, 6, 0.002f);
        M.Cylinder(V3(-0.18f, S * 0.114f, 0.42f), V3(-0.18f, S * 0.117f, 0.42f), 0.0095f, 18, 0.001f);
        M.Mat = ETerraMat::Frame;
        M.Prism(Rounded({ V2(0.060f, 0.690f), V2(0.105f, 0.688f), V2(0.135f, 0.800f), V2(0.085f, 0.800f) }, 0.010f), S * 0.0850f - 0.003f, S * 0.0850f + 0.003f, 0.001f);
        D.Mat = ETerraMat::Chrome;
        for (const V2& Q : { V2(0.084f, 0.702f), V2(0.100f, 0.788f), V2(0.122f, 0.786f) }) { D.Cylinder(V3(Q.X, S * 0.088f, Q.Y), V3(Q.X, S * 0.095f, Q.Y), 0.0062f, 6, 0.001f); }
        for (const V2& Q : { V2(-0.172f, 0.560f), V2(-0.160f, 0.318f), V2(-0.196f, 0.345f) }) { D.Cylinder(V3(Q.X, S * 0.108f, Q.Y), V3(Q.X, S * 0.113f, Q.Y), 0.0062f, 6, 0.001f); }

        // Radiators: core with fins, tanks, cap on the right, louvred guard ahead of them.
        {
            const V3 At(0.230f, S * 0.134f, 0.735f);
            const FTerraMesh::FScope Sm(M, At, FRotator3f(16.f, S * -6.f, 0.f)), Sd(D, At, FRotator3f(16.f, S * -6.f, 0.f));
            M.Mat = ETerraMat::Interior;
            M.Box(V3::ZeroVector, V3(0.0110f, 0.044f, 0.092f), 0.001f);
            M.Mat = ETerraMat::Frame;
            for (float Z : { -1.f, 1.f }) { Sweep(M, { V3(0.f, -0.046f, Z * 0.101f), V3(0.f, 0.046f, Z * 0.101f) }, { V3(0.0140f, 0.0125f, 3.f), V3(0.0140f, 0.0125f, 3.f) }, 4, 16, V3(0.f, 0.f, 1.f)); }
            for (float Y : { -0.0455f, 0.0455f }) { M.Box(V3(0.f, Y, 0.f), V3(0.0130f, 0.0022f, 0.098f), 0.0006f); }
            D.Mat = ETerraMat::Frame;
            for (int32 I = 0; I < 23; ++I) { D.Box(V3(0.0112f, 0.f, -0.088f + 0.008f * float(I)), V3(0.0022f, 0.0432f, 0.0009f), 0.0002f); }
            M.Mat = ETerraMat::Interior;
            M.Grille(V3(0.025f, 0.f, 0.f), V2(0.047f, 0.090f), 8, 0.0090f);
            for (float Y : { -0.047f, 0.047f }) { M.Box(V3(0.023f, Y, 0.f), V3(0.0110f, 0.0030f, 0.097f), 0.001f); }
            if (S > 0.f) { M.Mat = ETerraMat::BrakeLamp; M.Cylinder(V3(-0.006f, -0.006f, 0.110f), V3(-0.006f, -0.006f, 0.128f), 0.0185f, 22, 0.003f); }
        }

        // Radiator shroud: large wing from the seat to the fork legs, lower scoop in black, our own graphics.
        FPanel Wing;
        Wing.Top = { V3(-0.065f, 0.098f, 0.925f), V3(0.070f, 0.124f, 0.948f), V3(0.190f, 0.152f, 0.945f), V3(0.300f, 0.184f, 0.912f), V3(0.398f, 0.212f, 0.848f) };
        Wing.Low = { V3(-0.045f, 0.104f, 0.858f), V3(0.050f, 0.132f, 0.792f), V3(0.140f, 0.166f, 0.712f), V3(0.225f, 0.198f, 0.640f), V3(0.310f, 0.218f, 0.600f) };
        Wing.Side = S;
        Wing.Bulge = 0.010f;
        Wing.Crease = 0.0065f;
        Wing.CreaseAt = 0.40f;
        Wing.CreaseTilt = 0.34f;
        M.Mat = ETerraMat::Paint;
        Wing.Draw(M, 42, 20);
        M.Mat = ETerraMat::Interior; // dark sweep along the lower edge
        Wing.Film(M, 34, 7, [](float A, float B) { return V2(FMath::Lerp(0.10f, 0.985f, A), FMath::Lerp(0.985f, FMath::Lerp(0.93f, 0.60f, FMath::Pow(A, 1.5f)), B)); }, 0.0020f);
        M.Mat = ETerraMat::Accent; // two light darts
        Wing.Film(M, 30, 4, [](float A, float B) { const float Mid = FMath::Lerp(0.80f, 0.50f, FMath::Pow(A, 1.4f)); return V2(FMath::Lerp(0.14f, 0.97f, A), Mid + (B - 0.5f) * 0.075f * A); }, 0.0024f);
        Wing.Film(M, 22, 3, [](float A, float B) { return V2(FMath::Lerp(0.50f, 0.95f, A), FMath::Lerp(0.115f, 0.085f, A) + (B - 0.5f) * 0.060f * A); }, 0.0024f);
        Wing.Write(M, TEXT("KAWASUJA"), 0.565f, 0.350f, 0.0345f, -12.f, 0.74f);
        M.Mat = ETerraMat::Accent;
        Wing.Write(M, TEXT("450"), 0.80f, 0.80f, 0.036f, -24.f, 0.75f);
        FPanel Scoop;
        Scoop.Top = { V3(0.105f, 0.142f, 0.722f), V3(0.170f, 0.166f, 0.668f), V3(0.235f, 0.190f, 0.624f), V3(0.300f, 0.208f, 0.592f) };
        Scoop.Low = { V3(0.130f, 0.128f, 0.632f), V3(0.170f, 0.142f, 0.590f), V3(0.215f, 0.160f, 0.556f), V3(0.268f, 0.180f, 0.540f) };
        Scoop.Side = S;
        Scoop.Bulge = 0.008f;
        M.Mat = ETerraMat::Interior;
        Scoop.Draw(M, 18, 8);
        D.Mat = ETerraMat::Chrome; // screws with washers
        for (const V2& Q : { V2(0.05f, 0.45f), V2(0.60f, 0.93f), V2(0.90f, 0.12f) }) { const V3 P = Wing.At(Q.X, Q.Y), N = Wing.Out(Q.X, Q.Y); D.Cylinder(P, P + N * 0.0030f, 0.0065f, 14, 0.0008f); D.Cylinder(P, P + N * 0.0050f, 0.0036f, 6, 0.0008f); }

        // Side panel with the number field, tucked under the seat.
        FPanel Side;
        Side.Top = { V3(-0.640f, 0.070f, 0.918f), V3(-0.480f, 0.100f, 0.900f), V3(-0.300f, 0.113f, 0.872f), V3(-0.175f, 0.113f, 0.858f), V3(-0.080f, 0.108f, 0.856f) };
        Side.Low = { V3(-0.625f, 0.078f, 0.880f), V3(-0.480f, 0.110f, 0.782f), V3(-0.335f, 0.124f, 0.678f), V3(-0.215f, 0.127f, 0.636f), V3(-0.105f, 0.120f, 0.668f) };
        Side.Side = S;
        Side.Bulge = 0.007f;
        Side.Crease = 0.003f;
        Side.CreaseAt = 0.14f;
        M.Mat = ETerraMat::Paint;
        Side.Draw(M, 34, 16);
        M.Mat = ETerraMat::Accent;
        Side.Film(M, 26, 12, [](float A, float B) { return V2(FMath::Lerp(0.36f, 0.945f, A) + 0.03f * (0.5f - B), FMath::Lerp(0.20f, 0.95f, B)); }, 0.0020f);
        M.Mat = ETerraMat::Interior;
        Side.Write(M, TEXT("41"), 0.665f, 0.565f, 0.122f, 0.f, 0.95f, 0.0030f);
        Side.Write(M, TEXT("KAWASUJA"), 0.68f, 0.095f, 0.0165f, 0.f, 0.72f);
        D.Mat = ETerraMat::Chrome;
        for (const V2& Q : { V2(0.955f, 0.45f), V2(0.24f, 0.55f) }) { const V3 P = Side.At(Q.X, Q.Y), N = Side.Out(Q.X, Q.Y); D.Cylinder(P, P + N * 0.0030f, 0.0065f, 14, 0.0008f); D.Cylinder(P, P + N * 0.0050f, 0.0036f, 6, 0.0008f); }

        // Folding footrest: hinge on the pivot plate, spring, open cage with teeth.
        M.Mat = ETerraMat::Chrome;
        M.Prism(Rounded({ V2(-0.176f, 0.405f), V2(-0.118f, 0.408f), V2(-0.116f, 0.350f), V2(-0.168f, 0.338f) }, 0.012f), S * 0.117f - 0.008f, S * 0.117f + 0.008f, 0.002f);
        const float X0 = -0.172f, X1 = -0.118f, Y0 = 0.128f, Y1 = 0.215f, Zp = 0.392f;
        for (float X : { X0, X1 }) { M.Strut(V3(X, S * Y0, Zp), V3(X, S * Y1, Zp), V3(0.f, 0.f, 1.f), 0.0032f, 0.0085f, 0.001f); }
        for (float Y : { Y0, 0.158f, 0.187f, Y1 }) { M.Strut(V3(X0, S * Y, Zp), V3(X1, S * Y, Zp), V3(0.f, 0.f, 1.f), 0.0030f, 0.0080f, 0.001f); }
        D.Mat = ETerraMat::Chrome;
        for (int32 I = 0; I < 8; ++I) { for (float X : { X0, X1 }) { const V3 P(X, S * (Y0 + 0.004f + 0.0114f * float(I)), Zp + 0.008f); D.Lug(P + V3(0.f, 0.f, 0.003f), V3(0.0030f, 0.0036f, 0.0040f), FQuat4f::Identity, 0.25f); } }
        TArray<V3> Spring;
        for (int32 I = 0; I <= 40; ++I) { const float K = float(I) * 0.9f; Spring.Add(V3(-0.145f + 0.0075f * FMath::Cos(K), S * (0.108f + 0.0006f * float(I)), 0.378f + 0.0075f * FMath::Sin(K))); }
        D.Tube(Spring, 0.0014f, 5);
    }
    Engine(M, D);

    // Skid plate, turned up in front.
    TArray<V3> G;
    const TArray<V3> Belly = { V3(0.268f, 0.050f, 0.420f), V3(0.248f, 0.080f, 0.330f), V3(0.180f, 0.096f, 0.282f), V3(0.040f, 0.100f, 0.272f), V3(-0.120f, 0.100f, 0.272f) };
    for (int32 R = 0; R <= 24; ++R) { const V3 E = Curve(Belly, float(R) / 24.f); for (int32 C = 0; C <= 14; ++C) { const float U = float(C) / 7.f - 1.f; G.Add(V3(E.X - 0.020f * FMath::Pow(FMath::Abs(U), 4.f) * (1.f - float(R) / 24.f), E.Y * U, E.Z + 0.028f * FMath::Pow(FMath::Abs(U), 5.f) + 0.0035f * FMath::Max(0.f, 1.f - FMath::Abs(FMath::Abs(U) - 0.45f) * 9.f))); } }
    M.Mat = ETerraMat::Interior;
    M.Sheet(G, 15, 0.0035f);

    // Tank crown in black between the shrouds, cap with its breather, seat with a ribbed gripper cover.
    M.Mat = ETerraMat::Interior;
    Loft(M, { V3(0.318f, 0.036f, 0.950f), V3(0.284f, 0.078f, 0.972f), V3(0.215f, 0.124f, 0.980f), V3(0.120f, 0.116f, 0.968f), V3(0.020f, 0.096f, 0.945f) }, { V3(0.030f, 2.4f, 0.f), V3(0.045f, 2.6f, 0.f), V3(0.055f, 2.6f, 0.f), V3(0.050f, 2.6f, 0.f), V3(0.040f, 2.6f, 0.f) }, 18, 21);
    const TArray<V3> SeatRows = { V3(0.168f, 0.040f, 0.988f), V3(0.120f, 0.060f, 0.993f), V3(0.000f, 0.076f, 0.975f), V3(-0.150f, 0.090f, 0.954f), V3(-0.300f, 0.103f, 0.950f), V3(-0.460f, 0.106f, 0.957f), V3(-0.590f, 0.086f, 0.966f), V3(-0.655f, 0.040f, 0.962f) };
    const TArray<V3> SeatShape = { V3(0.026f, 2.6f, 0.f), V3(0.052f, 2.8f, 0.f), V3(0.076f, 3.0f, 0.f), V3(0.094f, 3.2f, 0.f), V3(0.090f, 3.4f, 0.f), V3(0.070f, 3.4f, 0.f), V3(0.044f, 3.2f, 0.f), V3(0.020f, 3.f, 0.f) };
    Loft(M, SeatRows, SeatShape, 46, 25, 0.005f);
    const auto OnSeat = [&](float T, float U, float Lift) { const V3 R = Curve(SeatRows, T), S = Curve(SeatShape, T); return V3(R.X, R.Y * FMath::Sin(U * UE_HALF_PI), R.Z - S.X * FMath::Pow(FMath::Abs(U), S.Y) + Lift); };
    D.Mat = ETerraMat::Rubber;
    for (int32 I = 0; I < 15; ++I)
    {
        const float T = 0.20f + 0.044f * float(I);
        TArray<V3> Rib;
        for (int32 K = 0; K <= 14; ++K) { const float U = float(K) / 7.f - 1.f; Rib.Add(OnSeat(T + 0.010f * FMath::Abs(U), U * 0.86f, 0.0022f)); }
        D.Tube(Rib, 0.0024f, 6);
    }
    M.Mat = ETerraMat::Paint; // stitched side flashes on the cover
    for (float S : { -1.f, 1.f }) { G.Reset(); for (int32 R = 0; R <= 14; ++R) { for (int32 C = 0; C <= 3; ++C) { const float A = float(R) / 14.f; G.Add(OnSeat(FMath::Lerp(0.42f, 0.86f, A), S * FMath::Lerp(0.90f, 0.90f + 0.07f * FMath::Sin(A * UE_PI) + 0.01f, float(C) / 3.f), 0.f) + V3(0.f, S * 0.0040f, 0.0010f)); } } M.Skin(G, 4, V3(-0.35f, 0.f, 0.85f)); }
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(0.232f, 0.f, 0.966f), V3(0.232f, 0.f, 0.986f), 0.0400f, 32, 0.003f);
    M.Mat = ETerraMat::BrakeLamp;
    M.Cylinder(V3(0.232f, 0.f, 0.985f), V3(0.232f, 0.f, 1.005f), 0.0335f, 32, 0.005f);
    D.Mat = ETerraMat::BrakeLamp;
    for (int32 I = 0; I < 10; ++I) { const float K = 2.f * UE_PI * float(I) / 10.f; const V3 P(0.232f + 0.0330f * FMath::Cos(K), 0.0330f * FMath::Sin(K), 0.988f); D.Cylinder(P, P + V3(0.f, 0.f, 0.013f), 0.0052f, 8, 0.001f); }
    D.Mat = ETerraMat::Rubber;
    Pipe(D, { V3(0.232f, 0.f, 1.004f), V3(0.250f, 0.004f, 1.026f), V3(0.300f, 0.012f, 1.018f), V3(0.336f, 0.016f, 0.985f), V3(0.340f, 0.016f, 0.930f) }, 0.0036f, 7, 22);

    // Rear mudguard: flat, ridged, rising to its tip; flap ahead of the tyre.
    M.Mat = ETerraMat::Paint;
    const auto Tail = [&](float U, float T)
    {
        const V3 E = Curve({ V3(-0.520f, 0.082f, 0.940f), V3(-0.640f, 0.096f, 0.952f), V3(-0.770f, 0.104f, 0.972f), V3(-0.900f, 0.098f, 1.000f), V3(-1.010f, 0.080f, 1.032f), V3(-1.065f, 0.046f, 1.050f) }, T);
        const V3 F = Curve({ V3(0.036f, 0.f, 0.f), V3(0.044f, 0.006f, 0.f), V3(0.040f, 0.012f, 0.f), V3(0.030f, 0.012f, 0.f), V3(0.018f, 0.007f, 0.f), V3(0.008f, 0.f, 0.f) }, T);
        return V3(E.X, E.Y * FMath::Sin(U * UE_HALF_PI), E.Z - F.X * FMath::Pow(FMath::Abs(U), 4.f) + F.Y * FMath::Max(0.f, 1.f - FMath::Abs(FMath::Abs(U) - 0.50f) * 5.f));
    };
    G.Reset();
    for (int32 R = 0; R <= 34; ++R) { for (int32 C = 0; C <= 26; ++C) { G.Add(Tail(float(C) / 13.f - 1.f, float(R) / 34.f)); } }
    M.Sheet(G, 27, 0.0030f);
    M.Mat = ETerraMat::Accent;
    G.Reset();
    for (int32 R = 0; R <= 14; ++R) { for (int32 C = 0; C <= 6; ++C) { const float A = float(R) / 14.f; G.Add(Tail((float(C) / 3.f - 1.f) * 0.34f * FMath::Min(1.f, 0.05f + 1.6f * A), FMath::Lerp(0.42f, 0.96f, A)) + V3(0.f, 0.f, 0.0024f)); } }
    M.Skin(G, 7, V3(-0.85f, 0.f, 0.4f));
    M.Mat = ETerraMat::Interior;
    G.Reset();
    const TArray<V3> Flap = { V3(-0.330f, 0.060f, 0.505f), V3(-0.352f, 0.068f, 0.620f), V3(-0.420f, 0.074f, 0.760f), V3(-0.540f, 0.078f, 0.874f), V3(-0.700f, 0.080f, 0.928f) };
    for (int32 R = 0; R <= 22; ++R) { const V3 E = Curve(Flap, float(R) / 22.f); for (int32 C = 0; C <= 10; ++C) { const float U = float(C) / 5.f - 1.f; G.Add(V3(E.X - 0.012f * U * U, E.Y * U, E.Z)); } }
    M.Sheet(G, 11, 0.0030f);
    M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { const V3 E = Curve(Flap, T); const float K = 1.8f * U - 0.9f; Q = V3(E.X - 0.012f * K * K, E.Y * K, E.Z); N = (V3(-0.73f, 0.f, 0.50f) - V3(Q.X, 0.f, Q.Z)).GetSafeNormal(); Q += N * 0.002f; B = 0.05f; }, 10, 28, 0.007f);
    // Air box between the subframe rails.
    M.Prism(Rounded({ V2(-0.115f, 0.795f), V2(-0.215f, 0.800f), V2(-0.330f, 0.745f), V2(-0.400f, 0.800f), V2(-0.470f, 0.868f), V2(-0.430f, 0.892f), V2(-0.120f, 0.872f) }, 0.018f), -0.074f, 0.074f, 0.006f);

    // Exhaust: from the head to the right of the downtube, round the cylinder, up behind the side panel into the silencer.
    M.Mat = ETerraMat::Chrome;
    const TArray<V3> Header = { V3(0.170f, 0.008f, 0.630f), V3(0.198f, 0.020f, 0.618f), V3(0.218f, 0.058f, 0.570f), V3(0.205f, 0.112f, 0.505f), V3(0.140f, 0.142f, 0.478f), V3(0.040f, 0.146f, 0.510f), V3(-0.080f, 0.140f, 0.566f), V3(-0.220f, 0.134f, 0.622f), V3(-0.360f, 0.140f, 0.690f), V3(-0.430f, 0.148f, 0.728f) };
    TArray<V3> Bore;
    for (int32 I = 0; I < 10; ++I) { const float R = I < 3 ? 0.0200f : (I < 6 ? 0.0215f : 0.0225f); Bore.Add(V3(R, R, 2.f)); }
    Sweep(M, Header, Bore, 90, 20);
    Sweep(M, { Curve(Header, 0.60f), Curve(Header, 0.66f), Curve(Header, 0.72f) }, { V3(0.0235f, 0.0235f, 2.f), V3(0.0320f, 0.0320f, 2.f), V3(0.0235f, 0.0235f, 2.f) }, 12, 22); // resonance chamber
    D.Mat = ETerraMat::Chrome;
    for (float K : { 0.10f, 0.52f, 0.985f }) { const V3 P = Curve(Header, K), Q = Curve(Header, K + 0.012f); D.Cylinder(P, P + (Q - P).GetSafeNormal() * 0.012f, 0.0262f, 22, 0.001f); }
    TArray<V3> Can = { V3(-0.415f, 0.147f, 0.720f), V3(-0.470f, 0.153f, 0.748f), V3(-0.520f, 0.156f, 0.768f), V3(-0.650f, 0.158f, 0.812f), V3(-0.740f, 0.157f, 0.842f), V3(-0.790f, 0.155f, 0.858f) };
    M.Mat = ETerraMat::Frame;
    Sweep(M, Can, { V3(0.024f, 0.024f, 2.2f), V3(0.046f, 0.040f, 2.8f), V3(0.0535f, 0.0450f, 3.f), V3(0.0550f, 0.0460f, 3.f), V3(0.0530f, 0.0450f, 3.f), V3(0.0500f, 0.0420f, 3.f) }, 34, 30);
    M.Mat = ETerraMat::Interior;
    Sweep(M, { V3(-0.772f, 0.1555f, 0.8522f), V3(-0.800f, 0.1545f, 0.8612f), V3(-0.826f, 0.153f, 0.8695f) }, { V3(0.0520f, 0.0440f, 3.f), V3(0.0500f, 0.0420f, 3.f), V3(0.0300f, 0.0270f, 2.4f) }, 10, 30);
    M.Cylinder(V3(-0.822f, 0.153f, 0.868f), V3(-0.8295f, 0.153f, 0.8705f), 0.0190f, 20, 0.f);
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(-0.822f, 0.153f, 0.868f), V3(-0.834f, 0.153f, 0.872f), 0.0225f, 22, 0.002f);
    M.Mat = ETerraMat::Interior;
    M.Cylinder(V3(-0.8335f, 0.153f, 0.8718f), V3(-0.8347f, 0.153f, 0.8722f), 0.0185f, 20, 0.f);
    D.Mat = ETerraMat::Chrome;
    Sweep(D, { V3(-0.700f, 0.1575f, 0.829f), V3(-0.712f, 0.1575f, 0.833f) }, { V3(0.0562f, 0.0472f, 3.f), V3(0.0562f, 0.0472f, 3.f) }, 3, 30);
    M.Mat = ETerraMat::Paint; // badge along the can
    G.Reset();
    for (int32 R = 0; R <= 10; ++R) { for (int32 C = 0; C <= 4; ++C) { const float A = float(R) / 10.f; const V3 P = Curve({ V3(-0.520f, 0.156f, 0.768f), V3(-0.650f, 0.158f, 0.812f), V3(-0.690f, 0.1578f, 0.8255f) }, A); G.Add(P + V3(0.f, 0.0470f, 0.f) + V3(0.32f, 0.f, 0.95f) * (0.0135f * (float(C) / 2.f - 1.f))); } }
    M.Skin(G, 5, V3(-0.6f, 0.f, 0.8f));
    M.Mat = ETerraMat::Frame;
    M.Strut(V3(-0.560f, 0.112f, 0.822f), V3(-0.560f, 0.070f, 0.900f), V3(0.f, 1.f, 0.f), 0.012f, 0.0030f, 0.001f);
    TArray<V3> Shield; // heat shield beside the boot
    for (int32 R = 0; R <= 14; ++R) { const V3 P = Curve(Header, FMath::Lerp(0.50f, 0.80f, float(R) / 14.f)); for (int32 C = 0; C <= 8; ++C) { const float K = FMath::DegreesToRadians(-58.f + 14.5f * float(C)), W = 0.036f; Shield.Add(P + V3(0.f, FMath::Cos(K) * W, FMath::Sin(K) * W)); } }
    M.Mat = ETerraMat::Interior;
    M.Sheet(Shield, 9, 0.0022f);

    // Gear lever left with its folding tip; folded stand; rear master cylinder.
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(-0.075f, -0.060f, 0.348f), V3(-0.075f, -0.106f, 0.348f), 0.0085f, 14, 0.001f);
    Sweep(M, { V3(-0.075f, -0.100f, 0.348f), V3(-0.030f, -0.118f, 0.346f), V3(0.020f, -0.126f, 0.352f), V3(0.052f, -0.128f, 0.362f) }, { V3(0.0095f, 0.0055f, 2.8f), V3(0.0070f, 0.0048f, 2.8f), V3(0.0065f, 0.0046f, 2.8f), V3(0.0080f, 0.0055f, 2.8f) }, 14, 12);
    M.Cylinder(V3(0.052f, -0.124f, 0.364f), V3(0.052f, -0.162f, 0.364f), 0.0078f, 14, 0.001f);
    D.Mat = ETerraMat::Rubber;
    D.Cylinder(V3(0.052f, -0.130f, 0.364f), V3(0.052f, -0.160f, 0.364f), 0.0092f, 14, 0.001f);
    M.Mat = ETerraMat::Steel;
    Sweep(M, { V3(-0.205f, -0.122f, 0.335f), V3(-0.300f, -0.130f, 0.338f), V3(-0.455f, -0.136f, 0.352f) }, { V3(0.0095f, 0.0075f, 2.4f), V3(0.0080f, 0.0065f, 2.4f), V3(0.0080f, 0.0065f, 2.4f) }, 10, 12);
    M.Prism(Rounded({ V2(-0.448f, 0.338f), V2(-0.492f, 0.336f), V2(-0.496f, 0.366f), V2(-0.450f, 0.368f) }, 0.008f), -0.150f, -0.126f, 0.002f);
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(-0.150f, 0.112f, 0.455f), V3(-0.166f, 0.112f, 0.545f), 0.0110f, 16, 0.002f);
    M.Mat = ETerraMat::Interior;
    M.Cylinder(V3(-0.168f, 0.112f, 0.548f), V3(-0.174f, 0.112f, 0.584f), 0.0135f, 18, 0.003f);
    // Earth where the wheels throw it.
    for (float S : { -1.f, 1.f }) { M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-0.13f, -0.225f, T) - 0.02f * U, S * 0.1090f, FMath::Lerp(0.33f, 0.56f, U)); N = V3(0.f, S, 0.f); B = -0.02f - 0.5f * U; }, 16, 8, 0.004f); }
}

// Swingarm in the space of its bearing: the axle lies at -Arm along X.
static void Swing(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Frame;
        Sweep(M, { V3(0.022f, S * 0.070f, 0.f), V3(-0.060f, S * 0.071f, 0.002f), V3(-0.180f, S * 0.083f, 0.004f), V3(-0.330f, S * 0.099f, 0.002f), V3(-0.500f, S * 0.104f, 0.f), V3(-0.632f, S * 0.104f, 0.f) },
              { V3(0.026f, 0.0130f, 3.f), V3(0.031f, 0.0135f, 3.6f), V3(0.036f, 0.0130f, 3.8f), V3(0.031f, 0.0120f, 3.8f), V3(0.024f, 0.0115f, 3.8f), V3(0.022f, 0.0115f, 3.4f) }, 40, 22);
        D.Mat = ETerraMat::Frame;
        D.Weld(V3(-0.500f, S * 0.1150f, 0.023f), V3(-0.500f, S * 0.1150f, -0.023f), 0.0026f);
        // Axle block, chain adjuster, nut.
        M.Mat = ETerraMat::BrakeLamp;
        M.Prism(Rounded({ V2(-Arm - 0.030f, -0.015f), V2(-Arm + 0.030f, -0.015f), V2(-Arm + 0.030f, 0.015f), V2(-Arm - 0.030f, 0.015f) }, 0.005f), S * 0.1175f - 0.0030f, S * 0.1175f + 0.0030f, 0.001f);
        M.Mat = ETerraMat::Chrome;
        M.Cylinder(V3(-Arm, S * 0.1190f, 0.f), V3(-Arm, S * 0.1330f, 0.f), 0.0150f, 6, 0.002f);
        D.Mat = ETerraMat::Chrome;
        D.Cylinder(V3(-0.630f, S * 0.104f, 0.f), V3(-0.656f, S * 0.104f, 0.f), 0.0042f, 8, 0.f);
        D.Cylinder(V3(-0.633f, S * 0.104f, 0.f), V3(-0.641f, S * 0.104f, 0.f), 0.0082f, 6, 0.001f);
    }
    // Bridge ahead of the tyre, bearing tube, ears of the linkage.
    M.Mat = ETerraMat::Frame;
    Sweep(M, { V3(-0.168f, -0.082f, 0.004f), V3(-0.158f, 0.f, 0.006f), V3(-0.168f, 0.082f, 0.004f) }, { V3(0.0310f, 0.0400f, 3.4f), V3(0.0260f, 0.0340f, 3.2f), V3(0.0310f, 0.0400f, 3.4f) }, 16, 22, V3(1.f, 0.f, 0.f));
    M.Cylinder(V3(0.f, -0.078f, 0.f), V3(0.f, 0.078f, 0.f), 0.0200f, 24, 0.002f);
    for (float Y : { -0.030f, 0.030f }) { M.Prism(Rounded({ V2(-0.135f, -0.010f), V2(-0.170f, -0.015f), V2(-0.122f, -0.066f), V2(-0.098f, -0.066f) }, 0.010f), Y - 0.005f, Y + 0.005f, 0.002f); }
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(-Arm, -0.112f, 0.f), V3(-Arm, 0.112f, 0.f), 0.0115f, 16, 0.f);
    M.Cylinder(V3(-0.110f, -0.038f, -0.055f), V3(-0.110f, 0.038f, -0.055f), 0.0075f, 12, 0.001f);
    M.Mat = ETerraMat::Frame;
    for (float S : { -1.f, 1.f }) { M.Cylinder(V3(-Arm, S * 0.052f, 0.f), V3(-Arm, S * 0.092f, 0.f), 0.0180f, 20, 0.002f); }
    // Chain slider over the arm and guide ahead of the sprocket.
    M.Mat = ETerraMat::Interior;
    M.Box(V3(-0.110f, ChainY, 0.0355f), V3(0.120f, 0.0130f, 0.0045f), 0.0015f);
    M.Prism(Rounded({ V2(-0.390f, -0.026f), V2(-0.462f, -0.024f), V2(-0.468f, -0.122f), V2(-0.444f, -0.128f), V2(-0.396f, -0.110f) }, 0.012f), ChainY - 0.0180f, ChainY - 0.0125f, 0.0015f);
    M.Prism(Rounded({ V2(-0.390f, -0.026f), V2(-0.462f, -0.024f), V2(-0.468f, -0.122f), V2(-0.444f, -0.128f), V2(-0.396f, -0.110f) }, 0.012f), ChainY + 0.0125f, ChainY + 0.0165f, 0.0015f);
    D.Mat = ETerraMat::Chrome;
    for (const V2& Q : { V2(-0.412f, -0.044f), V2(-0.446f, -0.044f), V2(-0.434f, -0.112f) }) { D.Cylinder(V3(Q.X, ChainY - 0.0215f, Q.Y), V3(Q.X, ChainY - 0.0180f, Q.Y), 0.0050f, 6, 0.0008f); }
    // Rear caliper on its bracket, guard over the disc, hose along the arm.
    M.Mat = ETerraMat::Steel;
    M.Prism(Rounded({ V2(-Arm + 0.012f, 0.030f), V2(-Arm + 0.112f, 0.034f), V2(-Arm + 0.124f, 0.062f), V2(-Arm + 0.095f, 0.094f), V2(-Arm + 0.040f, 0.098f) }, 0.014f), 0.0660f, 0.0880f, 0.004f);
    M.Prism(Rounded({ V2(-Arm + 0.050f, 0.048f), V2(-Arm + 0.108f, 0.046f), V2(-Arm + 0.092f, 0.088f), V2(-Arm + 0.050f, 0.090f) }, 0.010f), 0.0440f, 0.0580f, 0.003f);
    D.Mat = ETerraMat::Rubber;
    Pipe(D, { V3(-Arm + 0.118f, 0.080f, 0.064f), V3(-0.380f, 0.100f, 0.058f), V3(-0.240f, 0.094f, 0.048f), V3(-0.090f, 0.084f, 0.040f), V3(-0.010f, 0.092f, 0.038f) }, 0.0034f, 7, 24);
    M.Mud([](float U, float T, V3& Q, V3& N, float& B) { Q = V3(-0.125f - 0.055f * T, FMath::Lerp(-0.072f, 0.072f, U), 0.038f - 0.006f * T); N = V3(-0.3f, 0.f, 0.95f).GetSafeNormal(); B = 0.20f; }, 18, 7, 0.006f);
    for (float S : { -1.f, 1.f }) { M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-0.24f, -0.50f, U), S * FMath::Lerp(0.1055f, 0.1165f, FMath::Min(1.f, U * 1.6f)), FMath::Lerp(-0.024f, 0.022f, T)); N = V3(0.f, S, 0.f); B = -0.20f - 0.3f * T; }, 24, 6, 0.0035f); }
}
}

// Two pitches of the chain: outer plates with their pins, inner plates with rollers. X along the chain, middle of the piece at the origin.
void ChainLink(FTerraMesh& M)
{
    constexpr float Pitch = 0.015875f;
    M.Fine = 1.f;
    M.GroundZ = 0.42f;
    M.Mat = ETerraMat::Steel;
    const auto PlateAt = [&](float X, float Y) { const FTerraMesh::FScope S(M, V3(X, 0.f, 0.f)); M.Prism(Moto::Rounded({ V2(-0.0145f, -0.0062f), V2(-0.004f, -0.0072f), V2(0.f, -0.0048f), V2(0.004f, -0.0072f), V2(0.0145f, -0.0062f), V2(0.0145f, 0.0062f), V2(0.004f, 0.0072f), V2(0.f, 0.0048f), V2(-0.004f, 0.0072f), V2(-0.0145f, 0.0062f) }, 0.004f, 2), Y - 0.0009f, Y + 0.0009f, 0.f); };
    for (float S : { -1.f, 1.f }) { PlateAt(-0.5f * Pitch, S * 0.0072f); PlateAt(0.5f * Pitch, S * 0.0050f); }
    for (float X : { -Pitch, 0.f }) { M.Cylinder(V3(X, -0.0092f, 0.f), V3(X, 0.0092f, 0.f), 0.0024f, 6, 0.f); M.Cylinder(V3(X, -0.0040f, 0.f), V3(X, 0.0040f, 0.f), 0.0050f, 8, 0.f); }
}

// Shock drawn as a ram, X from the upper to the lower eye. Barrel: body with its reservoir, which the spring surrounds; Rod: spring and shaft,
// one metre long and scaled to the free length; Eye: lower fork with the spring seat.
void Shock(FTerraMesh& Barrel, FTerraMesh& Rod, FTerraMesh& Eye)
{
    using namespace Moto;
    for (FTerraMesh* M : { &Barrel, &Rod, &Eye }) { M->Fine = 1.2f; M->GroundZ = 0.6f; }
    Barrel.Mat = ETerraMat::Frame;
    Barrel.Cylinder(V3(0.f, -0.020f, 0.f), V3(0.f, 0.020f, 0.f), 0.0165f, 20, 0.002f);
    Barrel.Cylinder(V3(0.012f, 0.f, 0.f), V3(0.075f, 0.f, 0.f), 0.0250f, 26, 0.004f);
    Barrel.Cylinder(V3(0.060f, 0.f, 0.f), V3(0.215f, 0.f, 0.f), 0.0225f, 26, 0.002f);
    Barrel.Mat = ETerraMat::BrakeLamp;
    Barrel.Cylinder(V3(0.074f, 0.f, 0.f), V3(0.086f, 0.f, 0.f), 0.0390f, 26, 0.002f);     // threaded collars of the preload
    Barrel.Cylinder(V3(0.088f, 0.f, 0.f), V3(0.096f, 0.f, 0.f), 0.0390f, 26, 0.002f);
    Barrel.Cylinder(V3(0.010f, 0.f, 0.046f), V3(0.140f, 0.f, 0.050f), 0.0210f, 24, 0.005f); // reservoir ahead of it
    Barrel.Mat = ETerraMat::Frame;
    Barrel.Strut(V3(0.040f, 0.f, 0.020f), V3(0.040f, 0.f, 0.034f), V3(0.f, 1.f, 0.f), 0.016f, 0.014f, 0.002f);
    Rod.Mat = ETerraMat::Chrome;
    Rod.Cylinder(V3(0.f, 0.f, 0.f), V3(1.f, 0.f, 0.f), 0.0085f, 16, 0.f);
    {
        // Drawn stretched along X, so that the wire is round again at the length it has in the bike.
        const FTerraMesh::FScope S(Rod, V3::ZeroVector, FRotator3f::ZeroRotator, V3(1.f / 0.325f, 1.f, 1.f));
        TArray<V3> Coil;
        for (int32 I = 0; I <= 168; ++I) { const float T = float(I) / 168.f, K = T * 14.f * UE_PI; Coil.Add(V3(FMath::Lerp(0.030f, 0.297f, T), 0.0345f * FMath::Cos(K), 0.0345f * FMath::Sin(K))); }
        Rod.Mat = ETerraMat::Accent;
        Rod.Tube(Coil, 0.0060f, 9);
    }
    Eye.Mat = ETerraMat::Frame;
    Eye.Cylinder(V3(-0.052f, 0.f, 0.f), V3(-0.040f, 0.f, 0.f), 0.0390f, 26, 0.002f);
    Eye.Cylinder(V3(-0.042f, 0.f, 0.f), V3(-0.014f, 0.f, 0.f), 0.0170f, 20, 0.002f);
    for (float Y : { -0.0140f, 0.0140f }) { Eye.Prism(Rounded({ V2(-0.026f, -0.014f), V2(0.012f, -0.014f), V2(0.012f, 0.014f), V2(-0.026f, 0.014f) }, 0.010f), Y - 0.0040f, Y + 0.0040f, 0.001f); }
    Eye.Mat = ETerraMat::Chrome;
    Eye.Cylinder(V3(0.f, -0.022f, 0.f), V3(0.f, 0.022f, 0.f), 0.0070f, 12, 0.001f);
}

// Brake hose that bridges the fork legs and the bars: one metre long, scaled to the distance between its clips.
void FreeHose(FTerraMesh& Barrel, FTerraMesh& Rod, FTerraMesh& Eye)
{
    for (FTerraMesh* M : { &Barrel, &Rod, &Eye }) { M->Fine = 1.2f; M->GroundZ = 0.8f; }
    Barrel.Mat = Eye.Mat = ETerraMat::Interior;
    for (FTerraMesh* M : { &Barrel, &Eye }) { M->Cylinder(V3(-0.005f, 0.f, 0.f), V3(0.005f, 0.f, 0.f), 0.0062f, 10, 0.001f); }
    TArray<V3> Way;
    for (int32 I = 0; I <= 24; ++I) { const float T = float(I) / 24.f; Way.Add(V3(T, -0.030f * FMath::Square(FMath::Sin(T * UE_PI)), 0.022f * FMath::Square(FMath::Sin(T * UE_PI)))); }
    Rod.Mat = ETerraMat::Rubber;
    Rod.Tube(Way, 0.0034f, 7);
}

void BuildBike(FTerraVehicleModel& V)
{
    using namespace Moto;
    V.bMoto = true;
    V.Orbit = 4.2f;
    V.ViewPitch = -24.f;
    V.Eye = V3(-0.02f, 0.f, 0.60f); // looks over the bars
    V.Exhaust = V3(-0.86f, 0.153f, 0.880f);
    const auto Part = [&V](EPart P, int32 Index, float GroundZ) -> FTerraMesh& { FTerraMesh& M = V.Add(P, Index, GroundZ); M.Fine = V.Detail().Fine = 1.35f; return M; };
    { FTerraMesh& M = Part(EPart::Chassis, 0, 0.f); Chassis(M, V.Detail()); }
    for (int32 I = 0; I < 2; ++I) { FTerraMesh& M = Part(EPart::Wheel, I, 0.35f); Tyre(M, V.Detail(), I); }
    { FTerraMesh& M = Part(EPart::Handlebar, 0, 1.f); Bars(V, M, V.Detail()); }
    { FTerraMesh& M = Part(EPart::Fork, 0, 1.f); Legs(M, V.Detail()); }
    { FTerraMesh& M = Part(EPart::Swingarm, 0, 0.42f); Swing(M, V.Detail()); }
    // Rocker of the linkage and its pull rod, each along +X from its first pin; see FTerraRam.
    {
        FTerraMesh& M = Part(EPart::Swingarm, 1, 0.38f);
        M.Mat = ETerraMat::BrakeLamp;
        for (float Y : { -0.020f, 0.020f }) { M.Prism(Rounded({ V2(-0.016f, -0.014f), V2(0.060f, -0.012f), V2(0.070f, 0.004f), V2(0.056f, 0.014f), V2(-0.020f, 0.044f), V2(-0.042f, 0.036f), V2(-0.034f, 0.014f) }, 0.010f), Y - 0.0035f, Y + 0.0035f, 0.001f); }
        M.Mat = ETerraMat::Chrome;
        for (const V2& Q : { V2(0.f, 0.f), V2(0.057f, 0.f), V2(-0.0285f, 0.0285f) }) { M.Cylinder(V3(Q.X, -0.027f, Q.Y), V3(Q.X, 0.027f, Q.Y), 0.0070f, 12, 0.001f); }
    }
    {
        FTerraMesh& M = Part(EPart::Swingarm, 2, 0.33f);
        M.Mat = ETerraMat::Frame;
        for (float Y : { -0.029f, 0.029f }) { M.Strut(V3(0.f, Y, 0.f), V3(0.1347f, Y, 0.f), V3(0.f, 1.f, 0.f), 0.0090f, 0.0035f, 0.001f); for (float X : { 0.f, 0.1347f }) { M.Cylinder(V3(X, Y - 0.0045f, 0.f), V3(X, Y + 0.0045f, 0.f), 0.0135f, 18, 0.001f); } }
    }
    {
        FTerraRam& R = V.Rams.AddDefaulted_GetRef();
        R.Style = ETerraRam::Shock;
        R.PartA = EPart::Swingarm;
        R.PartB = R.Base = EPart::Chassis;
        R.bBase = true;
        R.A = V3(-0.185f, 0.f, 0.775f);
        R.B = V3(-0.175f, 0.f, 0.310f);
        R.Rocker = V3(-0.110f, 0.f, -0.055f);
        R.Crank = 0.057f;
        R.Push = 0.1347f;
        R.Bend = -1.f;
        R.RamEnd = V2(-0.0285f, 0.0285f);
        R.LinkPart = EPart::Swingarm;
        R.Radius = 0.020f;
        R.Barrel = 0.080f;
    }
    {
        FTerraRam& R = V.Rams.AddDefaulted_GetRef();
        R.Style = ETerraRam::Hose;
        R.PartA = EPart::Fork;
        R.PartB = EPart::Handlebar;
        R.A = V3(0.020f, -0.146f, -0.390f);
        R.B = V3(0.058f, -0.100f, -0.120f);
        R.Radius = 0.0001f;
        R.Barrel = 0.001f;
    }
    // Rear brake pedal: turns about its pin with the brake.
    {
        TUniquePtr<FTerraLever>& L = V.Levers.Add_GetRef(MakeUnique<FTerraLever>());
        L->Pivot = V3(-0.120f, 0.128f, 0.352f);
        L->Turns.Add({ ETerraGive::Brake, V3(0.f, 1.f, 0.f), 7.f });
        L->Mesh.Fine = 1.2f;
        L->Mesh.GroundZ = 0.35f;
        L->Mesh.Mat = ETerraMat::Chrome;
        L->Mesh.Cylinder(V3(0.f, -0.012f, 0.f), V3(0.f, 0.014f, 0.f), 0.0115f, 18, 0.002f);
        Sweep(L->Mesh, { V3(0.f, 0.004f, 0.f), V3(0.055f, 0.012f, -0.020f), V3(0.125f, 0.022f, -0.022f), V3(0.180f, 0.026f, -0.004f) }, { V3(0.0100f, 0.0055f, 2.8f), V3(0.0085f, 0.0050f, 2.8f), V3(0.0070f, 0.0050f, 2.8f), V3(0.0070f, 0.0055f, 2.8f) }, 18, 12);
        const FTerraMesh::FScope S(L->Mesh, V3(0.186f, 0.032f, -0.001f));
        Flat(L->Mesh, Oval(0.017f, 0.016f, 0.005f), -0.004f, 0.003f, 0.001f);
        for (float X : { -0.010f, 0.f, 0.010f }) { L->Mesh.Box(V3(X, 0.f, 0.004f), V3(0.0022f, 0.0135f, 0.0028f), 0.0006f); }
    }
    for (int32 I = 0; I < 2; ++I)
    {
        const float S = I == 0 ? -1.f : 1.f;
        FTerraGrip& F = V.Feet[I];
        F.bUsed = true;
        F.Pos = V3(-0.215f, S * 0.178f, 0.408f); // the arch of the boot on the footrest
        F.Along = V3(1.f, S * 0.10f, -0.06f);
    }
}
}