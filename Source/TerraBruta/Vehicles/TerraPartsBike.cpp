// Motocross bike of the 450 class: perimeter frame, long travel fork, lofted plastics.
#include "Vehicles/TerraVehicleParts.h"

using terra::EPart;

namespace TerraParts
{
namespace Cross
{
constexpr float AxleX = -0.565f; // rear axle from the swingarm pivot

// Smooth curve through the points, T 0..1 over all of them.
static V3 Curve(const TArray<V3>& P, float T)
{
    const int32 Last = P.Num() - 1, I = FMath::Clamp(int32(T * float(Last)), 0, Last - 1);
    const float U = T * float(Last) - float(I);
    const V3 A = P[FMath::Max(I - 1, 0)], B = P[I], C = P[I + 1], D = P[FMath::Min(I + 2, Last)];
    return 0.5f * (2.f * B + (C - A) * U + (2.f * A - 5.f * B + 4.f * C - D) * U * U + (3.f * B - A - 3.f * C + D) * U * U * U);
}

static void Pipe(FTerraMesh& M, const TArray<V3>& P, float Radius, int32 Sides, int32 Steps)
{
    TArray<V3> Path;
    for (int32 I = 0; I <= Steps; ++I) { Path.Add(Curve(P, float(I) / float(Steps))); }
    M.Tube(Path, Radius, Sides);
}

// Shell over the centre line. Rows: x, half width, height of the crown; Drop: how far its sides come down.
static void Loft(FTerraMesh& M, const TArray<V3>& Rows, const TArray<V3>& Shape, int32 Steps, int32 Cols) // Shape: drop, roundness, dip of the middle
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
    M.Sheet(G, Cols, 0.004f);
}

// Moulded plastic: bulges out between its edges, which turn in so that the part has a visible thickness.
static void Shell(FTerraMesh& M, const TArray<V3>& Top, const TArray<V3>& Low, float S, float Bulge, float Lip, int32 Cols, int32 Rows)
{
    TArray<V3> G;
    for (int32 R = -1; R <= Rows + 1; ++R)
    {
        const float T = FMath::Clamp(float(R) / float(Rows), 0.f, 1.f), In = R < 0 || R > Rows ? Lip : 0.f;
        for (int32 C = 0; C < Cols; ++C)
        {
            const float U = float(C) / float(Cols - 1);
            V3 P = FMath::Lerp(Curve(Top, U), Curve(Low, U), T);
            const float Round = FMath::Pow(4.f * T * (1.f - T), 0.6f) * FMath::Lerp(0.45f, 1.f, FMath::Sin(U * UE_PI));
            // A soft crease above the middle catches the light.
            P.Y = S * (P.Y + Bulge * Round + 0.35f * Bulge * FMath::Max(0.f, 1.f - FMath::Abs(T - 0.38f) * 7.f) - In);
            P.Z += (R < 0 ? -0.35f : (R > Rows ? 0.35f : 0.f)) * Lip;
            G.Add(P);
        }
    }
    M.Sheet(G, Cols, 0.003f);
}

static void Engine(FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Frame;
    M.Prism({ V2(0.24f, 0.34f), V2(0.225f, 0.43f), V2(0.18f, 0.49f), V2(0.04f, 0.525f), V2(-0.10f, 0.515f), V2(-0.155f, 0.47f), V2(-0.165f, 0.38f), V2(-0.10f, 0.305f), V2(0.14f, 0.290f), V2(0.21f, 0.305f) }, -0.078f, 0.078f, 0.018f);
    M.Weld(V3(-0.10f, 0.f, 0.518f), V3(0.18f, 0.f, 0.494f), 0.004f); // case joint
    M.Mat = ETerraMat::Steel;
    // Right: clutch cover over the primary drive, water pump, oil filter. Left: ignition cover, sprocket guard.
    M.Prism({ V2(0.20f, 0.35f), V2(0.18f, 0.43f), V2(0.10f, 0.485f), V2(-0.03f, 0.49f), V2(-0.10f, 0.44f), V2(-0.10f, 0.35f), V2(-0.03f, 0.310f), V2(0.13f, 0.305f) }, 0.074f, 0.098f, 0.010f);
    M.Cylinder(V3(0.f, 0.094f, 0.40f), V3(0.f, 0.122f, 0.40f), 0.076f, 32, 0.008f);
    D.Mat = ETerraMat::Steel;
    D.Bolts(V3(0.f, 0.120f, 0.40f), 0.064f, 7, 0.0055f, 1.f);
    M.Cylinder(V3(0.155f, 0.094f, 0.385f), V3(0.155f, 0.128f, 0.385f), 0.030f, 20, 0.006f);
    M.Cylinder(V3(0.10f, 0.094f, 0.445f), V3(0.10f, 0.112f, 0.445f), 0.022f, 18, 0.004f);
    M.Cylinder(V3(0.12f, -0.108f, 0.39f), V3(0.12f, -0.074f, 0.39f), 0.066f, 30, 0.009f);
    D.Bolts(V3(0.12f, -0.106f, 0.39f), 0.054f, 6, 0.005f, -1.f);
    M.Mat = ETerraMat::Interior;
    M.Prism({ V2(-0.05f, 0.35f), V2(-0.04f, 0.43f), V2(-0.09f, 0.465f), V2(-0.16f, 0.45f), V2(-0.175f, 0.36f), V2(-0.12f, 0.335f) }, -0.118f, -0.104f, 0.005f);
    {
        const FTerraMesh::FScope S(M, V3(0.115f, 0.f, 0.495f), FRotator3f(-7.f, 0.f, 0.f));
        const FTerraMesh::FScope Sd(D, V3(0.115f, 0.f, 0.495f), FRotator3f(-7.f, 0.f, 0.f));
        M.Mat = ETerraMat::Frame;
        M.Prism({ V2(-0.066f, 0.f), V2(0.066f, 0.f), V2(0.066f, 0.105f), V2(-0.066f, 0.105f) }, -0.060f, 0.060f, 0.012f);
        for (int32 I = 0; I < 5; ++I) { M.Box(V3(0.f, 0.f, 0.018f + 0.018f * float(I)), V3(0.071f, 0.066f, 0.0030f), 0.0012f); }
        M.Mat = ETerraMat::Steel;
        M.Prism({ V2(-0.078f, 0.108f), V2(0.078f, 0.108f), V2(0.084f, 0.150f), V2(0.070f, 0.185f), V2(-0.070f, 0.185f), V2(-0.084f, 0.150f) }, -0.066f, 0.066f, 0.010f);
        M.Mat = ETerraMat::Paint;
        M.Prism({ V2(-0.066f, 0.186f), V2(0.066f, 0.186f), V2(0.060f, 0.218f), V2(0.030f, 0.226f), V2(-0.030f, 0.226f), V2(-0.060f, 0.218f) }, -0.062f, 0.062f, 0.010f);
        D.Mat = ETerraMat::Steel;
        for (float X : { -0.05f, 0.05f }) { for (float Y : { -0.045f, 0.045f }) { D.Cylinder(V3(X, Y, 0.217f), V3(X, Y, 0.229f), 0.006f, 6, 0.001f); } }
        for (float Y : { -0.062f, 0.062f }) { for (float X : { -0.055f, 0.055f }) { D.Cylinder(V3(X, Y, 0.f), V3(X, Y, 0.110f), 0.0045f, 8); } }
        D.Mat = ETerraMat::Rubber;
        D.Tube({ V3(0.f, 0.f, 0.225f), V3(-0.010f, 0.f, 0.262f), V3(0.06f, 0.f, 0.275f), V3(0.15f, 0.02f, 0.24f) }, 0.005f, 7);
    }
    // Throttle body with its boots and the air box under the seat.
    M.Mat = ETerraMat::Rubber;
    M.Cylinder(V3(0.045f, 0.f, 0.625f), V3(-0.03f, 0.f, 0.640f), 0.030f, 18, 0.004f);
    M.Cylinder(V3(-0.075f, 0.f, 0.650f), V3(-0.17f, 0.f, 0.680f), 0.040f, 18, 0.006f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(-0.025f, 0.f, 0.640f), V3(-0.080f, 0.f, 0.651f), 0.036f, 20, 0.005f);
    M.Box(V3(-0.05f, 0.040f, 0.655f), V3(0.018f, 0.014f, 0.022f), 0.005f);
    M.Mat = ETerraMat::Interior;
    M.Prism({ V2(-0.16f, 0.62f), V2(-0.40f, 0.72f), V2(-0.46f, 0.86f), V2(-0.12f, 0.86f) }, -0.088f, 0.088f, 0.020f);
    M.Mat = ETerraMat::Frame;
    for (float S : { -1.f, 1.f }) { Plate(M, { V2(0.09f, 0.70f), V2(0.15f, 0.69f), V2(0.17f, 0.76f), V2(0.13f, 0.77f) }, S * 0.075f, 0.007f, 0.002f); Plate(M, { V2(0.20f, 0.36f), V2(0.29f, 0.39f), V2(0.30f, 0.34f), V2(0.22f, 0.31f) }, S * 0.082f, 0.006f, 0.002f); }
}

static void Main(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        // Deep aluminium spars from the head to the pivot plate, cradle, subframe.
        const V3 Off(0.f, S, 0.f);
        const TArray<V3> Spar = { V3(0.47f, S * 0.030f, 0.865f), V3(0.33f, S * 0.092f, 0.795f), V3(0.10f, S * 0.112f, 0.705f), V3(-0.07f, S * 0.110f, 0.610f), V3(-0.165f, S * 0.104f, 0.500f) };
        M.Mat = ETerraMat::Frame;
        for (int32 I = 0; I < 10; ++I) { M.Strut(Curve(Spar, float(I) / 10.f), Curve(Spar, float(I + 1) / 10.f), Off, 0.032f, 0.013f, 0.007f); }
        M.Prism({ V2(-0.095f, 0.56f), V2(-0.20f, 0.54f), V2(-0.225f, 0.42f), V2(-0.20f, 0.33f), V2(-0.13f, 0.31f), V2(-0.115f, 0.42f) }, S * 0.105f - 0.012f, S * 0.105f + 0.012f, 0.007f);
        Pipe(M, { V3(0.455f, S * 0.022f, 0.80f), V3(0.37f, S * 0.045f, 0.52f), V3(0.29f, S * 0.080f, 0.315f), V3(0.10f, S * 0.092f, 0.270f), V3(-0.09f, S * 0.092f, 0.275f), V3(-0.18f, S * 0.100f, 0.34f) }, 0.0145f, 10, 22);
        Pipe(M, { V3(-0.03f, S * 0.095f, 0.700f), V3(-0.30f, S * 0.080f, 0.815f), V3(-0.66f, S * 0.045f, 0.915f) }, 0.0115f, 8, 10);
        M.Tube({ V3(-0.15f, S * 0.100f, 0.53f), V3(-0.40f, S * 0.078f, 0.835f) }, 0.0100f, 8);
        M.Pin(V3(-0.18f, S * 0.112f, 0.42f), 0.016f, 0.014f);
        // Radiator with tanks, shroud mounts and hoses.
        M.Mat = ETerraMat::Interior;
        M.Box(V3(0.345f, S * 0.142f, 0.68f), V3(0.017f, 0.050f, 0.108f), 0.005f);
        M.Mat = ETerraMat::Frame;
        for (float Z : { 0.566f, 0.794f }) { M.Box(V3(0.345f, S * 0.142f, Z), V3(0.020f, 0.052f, 0.012f), 0.006f); }
        D.Mat = ETerraMat::Frame;
        D.Grille(V3(0.366f, S * 0.142f, 0.68f), V2(0.048f, 0.102f), 13, 0.007f);
        D.Mat = ETerraMat::Rubber;
        D.Hose(V3(0.335f, S * 0.12f, 0.56f), V3(0.16f, S * 0.09f, 0.41f), V3(0.f, S * 0.02f, -0.05f), 0.011f);
        D.Hose(V3(0.335f, S * 0.11f, 0.79f), V3(0.18f, S * 0.04f, 0.655f), V3(0.f, 0.f, -0.03f), 0.011f);
        // Radiator shroud in layers: painted wing swept forward to a point, dark scoop below it; the core shows between them.
        M.Mat = ETerraMat::Paint;
        Shell(M, { V3(-0.030f, 0.110f, 0.912f), V3(0.13f, 0.132f, 0.928f), V3(0.28f, 0.160f, 0.915f), V3(0.41f, 0.188f, 0.862f), V3(0.530f, 0.206f, 0.778f) },
              { V3(0.015f, 0.118f, 0.822f), V3(0.12f, 0.138f, 0.792f), V3(0.25f, 0.172f, 0.742f), V3(0.39f, 0.204f, 0.690f), V3(0.505f, 0.210f, 0.700f) }, S, 0.011f, 0.014f, 27, 11);
        M.Mat = ETerraMat::Interior;
        Shell(M, { V3(0.085f, 0.122f, 0.775f), V3(0.19f, 0.146f, 0.735f), V3(0.30f, 0.182f, 0.672f), V3(0.395f, 0.200f, 0.640f), V3(0.455f, 0.206f, 0.648f) },
              { V3(0.150f, 0.118f, 0.690f), V3(0.22f, 0.134f, 0.622f), V3(0.30f, 0.168f, 0.562f), V3(0.375f, 0.188f, 0.540f), V3(0.440f, 0.202f, 0.590f) }, S, 0.009f, 0.012f, 21, 8);
        for (float K : { 0.f, 1.f }) { M.Tube({ V3(0.355f, S * 0.170f, 0.735f - 0.115f * K), V3(0.365f, S * 0.200f, 0.735f - 0.115f * K) }, 0.006f, 8); } // spacers to the radiator
        // Side number plate, flowing on from the seat.
        M.Mat = ETerraMat::Paint;
        Shell(M, { V3(-0.075f, 0.118f, 0.845f), V3(-0.24f, 0.121f, 0.855f), V3(-0.42f, 0.112f, 0.885f), V3(-0.585f, 0.088f, 0.925f) },
              { V3(-0.095f, 0.128f, 0.645f), V3(-0.22f, 0.130f, 0.640f), V3(-0.38f, 0.120f, 0.720f), V3(-0.575f, 0.090f, 0.880f) }, S, 0.007f, 0.012f, 19, 8);
        Name(M, TEXT("KAWASUJA"), V3(-0.250f, S * 0.134f, 0.812f), S, 0.034f);
        Name(M, TEXT("250"), V3(-0.215f, S * 0.141f, 0.728f), S, 0.075f);
        // Footrest with teeth on a bracket.
        M.Mat = ETerraMat::Steel;
        M.Box(V3(-0.135f, S * 0.132f, 0.375f), V3(0.020f, 0.020f, 0.022f), 0.006f);
        M.Box(V3(-0.135f, S * 0.190f, 0.385f), V3(0.026f, 0.044f, 0.006f), 0.002f);
        D.Mat = ETerraMat::Steel;
        for (int32 I = 0; I < 6; ++I) { for (float X : { -0.157f, -0.135f, -0.113f }) { D.Cylinder(V3(X, S * (0.152f + 0.015f * float(I)), 0.390f), V3(X, S * (0.152f + 0.015f * float(I)), 0.402f), 0.0032f, 4, 0.001f); } }
    }
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(0.510f, 0.f, 0.775f), V3(0.445f, 0.f, 0.925f), 0.033f, 24);
    M.Prism({ V2(0.30f, 0.275f), V2(0.36f, 0.42f), V2(0.35f, 0.43f), V2(0.285f, 0.30f), V2(0.10f, 0.258f), V2(-0.12f, 0.262f), V2(-0.12f, 0.252f), V2(0.11f, 0.247f) }, -0.105f, 0.105f, 0.002f); // skid plate
    Engine(M, D);

    // Tank crown, seat, tail and rear mudguard.
    M.Mat = ETerraMat::Paint;
    Loft(M, { V3(0.425f, 0.050f, 0.930f), V3(0.36f, 0.105f, 0.965f), V3(0.25f, 0.140f, 0.975f), V3(0.13f, 0.132f, 0.955f), V3(0.02f, 0.110f, 0.925f) }, { V3(0.05f, 2.4f, 0.f), V3(0.08f, 2.6f, 0.f), V3(0.085f, 2.6f, 0.f), V3(0.075f, 2.6f, 0.f), V3(0.06f, 2.6f, 0.f) }, 14, 17);
    Loft(M, { V3(-0.52f, 0.088f, 0.945f), V3(-0.66f, 0.092f, 0.965f), V3(-0.82f, 0.090f, 0.995f), V3(-0.95f, 0.074f, 1.030f), V3(-1.03f, 0.040f, 1.055f) }, { V3(0.060f, 3.6f, 0.f), V3(0.055f, 4.f, 0.f), V3(0.045f, 4.f, 0.f), V3(0.030f, 4.f, 0.f), V3(0.012f, 4.f, 0.f) }, 16, 15);
    M.Mat = ETerraMat::Interior;
    Loft(M, { V3(0.235f, 0.052f, 0.990f), V3(0.12f, 0.076f, 0.985f), V3(-0.06f, 0.092f, 0.962f), V3(-0.24f, 0.112f, 0.958f), V3(-0.42f, 0.116f, 0.975f), V3(-0.58f, 0.092f, 0.992f), V3(-0.65f, 0.045f, 0.990f) }, { V3(0.030f, 2.6f, 0.f), V3(0.070f, 2.8f, 0.f), V3(0.105f, 2.8f, 0.f), V3(0.110f, 3.f, 0.f), V3(0.090f, 3.f, 0.f), V3(0.060f, 3.f, 0.f), V3(0.030f, 3.f, 0.f) }, 24, 17);
    D.Mat = ETerraMat::Rubber; // ribs of the gripper cover
    for (int32 I = 0; I < 9; ++I)
    {
        const float X = 0.02f - 0.065f * float(I), Z = X > -0.24f ? FMath::Lerp(0.958f, 0.974f, (X + 0.24f) / 0.26f) : FMath::Lerp(0.958f, 0.986f, (-0.24f - X) / 0.28f), W = FMath::Lerp(0.080f, 0.106f, FMath::Min(1.f, float(I) / 4.f));
        D.Tube({ V3(X, -W * 0.90f, Z - 0.036f), V3(X, -W * 0.6f, Z - 0.005f), V3(X, 0.f, Z + 0.001f), V3(X, W * 0.6f, Z - 0.005f), V3(X, W * 0.90f, Z - 0.036f) }, 0.0022f, 5);
    }
    M.Mat = ETerraMat::Interior;
    // Fuel cap on its collar, with grip ribs and a breather.
    M.Cylinder(V3(0.318f, 0.f, 0.982f), V3(0.318f, 0.f, 1.010f), 0.036f, 28, 0.007f);
    for (int32 I = 0; I < 12; ++I) { const float K = 2.f * UE_PI * float(I) / 12.f; D.Mat = ETerraMat::Interior; D.Cylinder(V3(0.318f + 0.036f * FMath::Cos(K), 0.036f * FMath::Sin(K), 0.984f), V3(0.318f + 0.036f * FMath::Cos(K), 0.036f * FMath::Sin(K), 1.004f), 0.0045f, 6, 0.001f); }
    D.Mat = ETerraMat::Rubber;
    D.Tube({ V3(0.318f, 0.f, 1.008f), V3(0.335f, 0.f, 1.030f), V3(0.40f, 0.01f, 1.020f), V3(0.44f, 0.01f, 0.95f) }, 0.004f, 6);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(0.318f, 0.f, 0.960f), V3(0.318f, 0.f, 0.984f), 0.043f, 28, 0.004f);
    M.Mat = ETerraMat::BrakeLamp;
    M.Box(V3(-0.985f, 0.f, 1.012f), V3(0.020f, 0.030f, 0.010f), 0.005f);

    // Exhaust: out of the head, down past the frame, round the right of the cylinder and up to the silencer.
    M.Mat = ETerraMat::Chrome;
    Pipe(M, { V3(0.185f, 0.f, 0.610f), V3(0.265f, 0.020f, 0.585f), V3(0.300f, 0.085f, 0.500f), V3(0.235f, 0.142f, 0.455f), V3(0.09f, 0.152f, 0.490f), V3(-0.05f, 0.150f, 0.560f), V3(-0.22f, 0.148f, 0.625f), V3(-0.40f, 0.152f, 0.715f) }, 0.0215f, 16, 44);
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(0.180f, 0.f, 0.612f), V3(0.202f, 0.f, 0.606f), 0.034f, 20, 0.004f);
    const V3 A(-0.385f, 0.152f, 0.708f), B(-0.86f, 0.170f, 0.820f), Along = (B - A).GetSafeNormal();
    M.Mat = ETerraMat::Frame;
    M.Cylinder(A, A + Along * 0.055f, 0.046f, 28, 0.016f);
    M.Cylinder(B - Along * 0.075f, B - Along * 0.012f, 0.050f, 28, 0.018f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(A + Along * 0.045f, B - Along * 0.065f, 0.0525f, 32, 0.006f);
    M.Mat = ETerraMat::Interior;
    M.Cylinder(B - Along * 0.02f, B - Along * 0.002f, 0.024f, 18, 0.f);
    D.Mat = ETerraMat::Chrome;
    for (float K : { 0.075f, 0.385f }) { D.Cylinder(A + Along * K, A + Along * (K + 0.012f), 0.0545f, 28, 0.002f); }
    M.Mat = ETerraMat::Frame;
    M.Strut(A + Along * 0.27f + V3(0.f, -0.03f, 0.04f), V3(-0.60f, 0.052f, 0.895f), V3(0.f, 1.f, 0.f), 0.012f, 0.005f, 0.002f);
    TArray<V3> Shield; // heat shield beside the rider's leg
    for (int32 R = 0; R <= 8; ++R) { const V3 P = Curve({ V3(-0.05f, 0.150f, 0.560f), V3(-0.22f, 0.148f, 0.625f), V3(-0.40f, 0.152f, 0.715f) }, float(R) / 8.f); for (int32 C = 0; C < 5; ++C) { const float K = FMath::DegreesToRadians(-50.f + 32.f * float(C)); Shield.Add(P + V3(0.f, FMath::Cos(K) * 0.030f, FMath::Sin(K) * 0.030f)); } }
    M.Sheet(Shield, 5, 0.002f);

    // Brake pedal on the right, gear lever on the left.
    M.Mat = ETerraMat::Steel;
    Pipe(M, { V3(-0.12f, 0.128f, 0.345f), V3(0.f, 0.150f, 0.325f), V3(0.09f, 0.160f, 0.345f) }, 0.007f, 8, 8);
    M.Box(V3(0.105f, 0.166f, 0.350f), V3(0.020f, 0.018f, 0.005f), 0.002f);
    Pipe(M, { V3(-0.05f, -0.115f, 0.380f), V3(0.03f, -0.135f, 0.365f), V3(0.10f, -0.140f, 0.372f) }, 0.006f, 8, 8);
    M.Cylinder(V3(0.10f, -0.138f, 0.372f), V3(0.10f, -0.172f, 0.372f), 0.008f, 10);
    // Shock with remote reservoir, coil spring and linkage.
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(-0.205f, 0.f, 0.37f), V3(-0.150f, 0.f, 0.60f), 0.009f, 12);
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(-0.165f, 0.f, 0.545f), V3(-0.125f, 0.f, 0.715f), 0.024f, 18, 0.005f);
    M.Cylinder(V3(-0.115f, -0.050f, 0.735f), V3(-0.115f, 0.050f, 0.735f), 0.021f, 16, 0.006f);
    M.Mat = ETerraMat::Paint;
    TArray<V3> Coil;
    for (int32 I = 0; I <= 96; ++I) { const float T = float(I) / 96.f, K = T * 15.f * UE_PI; Coil.Add(FMath::Lerp(V3(-0.196f, 0.f, 0.415f), V3(-0.134f, 0.f, 0.675f), T) + V3(FMath::Cos(K) * 0.036f, FMath::Sin(K) * 0.036f, 0.f)); }
    M.Tube(Coil, 0.0062f, 6);
    // Dried mud: skid plate, under the tail, lower number plates.
    M.Mud([](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-0.11f, 0.29f, U), FMath::Lerp(-0.10f, 0.10f, T), U < 0.55f ? 0.250f : FMath::Lerp(0.250f, 0.272f, (U - 0.55f) / 0.45f)); N = V3(0.f, 0.f, -1.f); B = 0.15f; }, 22, 12, 0.007f);
    for (float S : { -1.f, 1.f }) { M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-0.105f, -0.36f, U), S * 0.136f, FMath::Lerp(0.652f, 0.745f, T) + 0.05f * U * U); N = V3(0.f, S, 0.f); B = -0.10f - 0.8f * T; }, 20, 7, 0.005f); }
}

// Triple clamps, bars, mask and front mudguard. Origin at the head, Z along the steering axis, raked 27 degrees.
static void Bars(FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Frame;
    for (float Z : { -0.125f, 0.045f }) { M.Box(V3(0.030f, 0.f, Z), V3(0.036f, 0.070f, 0.016f), 0.008f); for (float S : { -1.f, 1.f }) { M.Cylinder(V3(0.05f, S * 0.098f, Z - 0.018f), V3(0.05f, S * 0.098f, Z + 0.018f), 0.039f, 24, 0.004f); } }
    M.Cylinder(V3(0.f, 0.f, 0.06f), V3(0.f, 0.f, 0.075f), 0.018f, 6, 0.002f);
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.05f, S * 0.098f, -0.32f), V3(0.05f, S * 0.098f, 0.070f), 0.0290f, 24);
        M.Cylinder(V3(0.05f, S * 0.098f, 0.070f), V3(0.05f, S * 0.098f, 0.082f), 0.022f, 18, 0.004f);
        M.Box(V3(0.026f, S * 0.048f, 0.105f), V3(0.018f, 0.018f, 0.057f), 0.006f);
        D.Mat = ETerraMat::Steel;
        for (float X : { 0.012f, 0.040f }) { D.Cylinder(V3(X, S * 0.048f, 0.161f), V3(X, S * 0.048f, 0.169f), 0.0045f, 6, 0.001f); }
    }
    // High enduro bars: the grips are 1.2 m above the ground, where the hands of the seated rider are.
    Pipe(M, { V3(0.017f, -0.40f, 0.270f), V3(0.052f, -0.285f, 0.283f), V3(0.063f, -0.225f, 0.270f), V3(0.046f, -0.125f, 0.180f), V3(0.028f, -0.05f, 0.155f), V3(0.028f, 0.05f, 0.155f), V3(0.046f, 0.125f, 0.180f), V3(0.063f, 0.225f, 0.270f), V3(0.052f, 0.285f, 0.283f), V3(0.017f, 0.40f, 0.270f) }, 0.0140f, 14, 42);
    M.Mat = ETerraMat::Interior;
    M.Box(V3(0.024f, 0.f, 0.188f), V3(0.034f, 0.105f, 0.026f), 0.018f);
    for (float S : { -1.f, 1.f })
    {
        const V3 A(0.055f, S * 0.270f, 0.284f), B(0.014f, S * 0.400f, 0.269f), Dir = (B - A).GetSafeNormal();
        M.Mat = ETerraMat::Rubber;
        M.Cylinder(A, B, 0.0170f, 16);
        M.Cylinder(A, A + Dir * 0.006f, 0.026f, 18, 0.002f);
        M.Cylinder(B, B + Dir * 0.006f, 0.022f, 18, 0.002f);
        for (int32 I = 0; I < 14; ++I) { const V3 P = FMath::Lerp(A, B, 0.10f + 0.06f * float(I)); D.Mat = ETerraMat::Rubber; D.Cylinder(P, P + Dir * 0.004f, 0.0184f, 14, 0.001f); }
        M.Mat = ETerraMat::Frame;
        M.Cylinder(A - Dir * 0.050f, A - Dir * 0.004f, 0.021f, 18, 0.004f); // throttle housing, clutch perch
        M.Box(A - Dir * 0.075f + V3(0.022f, 0.f, 0.002f), V3(0.020f, 0.016f, 0.012f), 0.005f);
        M.Mat = ETerraMat::Steel;
        Pipe(M, { A - Dir * 0.06f + V3(0.038f, 0.f, 0.f), A + V3(0.056f, S * 0.02f, -0.004f), FMath::Lerp(A, B, 0.6f) + V3(0.055f, 0.f, -0.006f), B + V3(0.044f, -S * 0.012f, -0.008f) }, 0.0052f, 8, 12);
        // Hand guard: an alloy strip from the bar end round the front of the fingers to an inner clamp, and on it a thin shield
        // that runs parallel to the bar and is open towards the rider.
        // Both are laid out level and upright: Front and Upright are the directions of the ground in this raked space.
        const V3 Front(0.891f, 0.f, -0.454f), Upright(0.454f, 0.f, 0.891f);
        const TArray<V3> Bar = { V3(0.010f, 0.420f, 0.269f), V3(0.012f, 0.442f, 0.269f), V3(0.020f, 0.420f, 0.272f), V3(0.036f, 0.345f, 0.279f), V3(0.056f, 0.275f, 0.284f), V3(0.062f, 0.225f, 0.270f), V3(0.054f, 0.165f, 0.213f) };
        const TArray<V3> Off = { V3(0.f, 0.004f, -0.006f), V3(0.030f, 0.012f, -0.018f), V3(0.064f, 0.022f, -0.036f), V3(0.080f, 0.030f, -0.046f), V3(0.080f, 0.032f, -0.044f), V3(0.064f, 0.022f, -0.028f), V3(0.006f, 0.004f, -0.006f) }; // ahead of the bar, top, bottom
        const auto Guard = [&](float U, float Out, float Height) { const V3 P = Curve(Bar, U); return V3(P.X, S * P.Y, P.Z) + Front * (Curve(Off, U).X + Out - 0.12f * Height) + Upright * Height; };
        TArray<V3> Way;
        for (int32 I = 0; I <= 30; ++I) { Way.Add(Guard(float(I) / 30.f, -0.007f, 0.f)); }
        M.Mat = ETerraMat::Steel;
        M.Tube(Way, 0.0055f, 8);
        M.Mat = ETerraMat::Paint;
        constexpr int32 Wide = 25;
        TArray<V3> Shield;
        for (int32 R = 0; R <= 6; ++R)
        {
            for (int32 C = 0; C < Wide; ++C)
            {
                const float U = FMath::Lerp(0.12f, 0.87f, float(C) / float(Wide - 1));
                const V3 H = Curve(Off, U);
                Shield.Add(Guard(U, 0.f, FMath::Lerp(H.Y, H.Z, float(R) / 6.f)));
            }
        }
        M.Sheet(Shield, Wide, 0.0028f);
        D.Mat = ETerraMat::Steel;
        for (float U : { 0.36f, 0.76f }) { const V3 P = Guard(U, 0.f, 0.f); D.Cylinder(P, P + Front * 0.004f, 0.006f, 10, 0.001f); }
        D.Mat = ETerraMat::Rubber;
        D.Tube({ A - Dir * 0.07f + V3(0.03f, 0.f, -0.005f), V3(0.098f, S * 0.16f, 0.170f), V3(0.080f, S * 0.085f, 0.02f), V3(0.035f, S * 0.045f, -0.10f) }, 0.0042f, 6);
    }
    D.Hose(V3(0.070f, -0.20f, 0.262f), V3(0.075f, -0.125f, -0.30f), V3(0.04f, -0.03f, 0.f), 0.0042f); // brake line
    // Mask: number board above, lamp let into its lower half.
    TArray<V3> G;
    constexpr int32 Cols = 13;
    const TArray<V3> Edge = { V3(0.062f, 0.074f, 0.205f), V3(0.088f, 0.110f, 0.130f), V3(0.112f, 0.112f, 0.030f), V3(0.120f, 0.092f, -0.045f), V3(0.112f, 0.052f, -0.135f) }; // x of the middle, half width, z
    for (int32 R = 0; R <= 14; ++R) { const V3 E = Curve(Edge, float(R) / 14.f); for (int32 C = 0; C < Cols; ++C) { const float U = 2.f * float(C) / float(Cols - 1) - 1.f; G.Add(V3(E.X - 0.045f * FMath::Pow(FMath::Abs(U), 2.4f), U * E.Y, E.Z)); } }
    M.Mat = ETerraMat::Paint;
    M.Sheet(G, Cols, 0.004f);
    M.Mat = ETerraMat::Interior;
    M.Box(V3(0.112f, 0.f, 0.008f), V3(0.014f, 0.068f, 0.044f), 0.014f);
    Lamp(M, V3(0.122f, 0.f, 0.008f), 0.f, 0.036f, false);
    // Front mudguard: follows the tyre about the wheel centre, rounded across, narrow between the legs, lifting a little at the tip.
    G.Reset();
    const V3 Hub(0.05f, 0.f, -0.655f), Ahead(0.891f, 0.f, -0.454f), Above(0.454f, 0.f, 0.891f); // level and upright, in this raked space
    const TArray<V3> Spine = { V3(152.f, 0.040f, 0.455f), V3(136.f, 0.060f, 0.462f), V3(118.f, 0.062f, 0.470f), V3(99.f, 0.076f, 0.474f), V3(80.f, 0.082f, 0.480f), V3(65.f, 0.072f, 0.490f), V3(55.f, 0.036f, 0.500f) }; // angle, half width, radius
    for (int32 R = 0; R <= 32; ++R)
    {
        const V3 E = Curve(Spine, float(R) / 32.f);
        const float A = FMath::DegreesToRadians(E.X);
        const V3 Radial = Ahead * FMath::Cos(A) + Above * FMath::Sin(A);
        for (int32 C = 0; C < Cols; ++C)
        {
            const float K = 2.f * float(C) / float(Cols - 1) - 1.f, Ridge = 0.006f * FMath::Max(0.f, 1.f - 5.f * FMath::Abs(K));
            G.Add(Hub + Radial * (E.Z + Ridge - 0.50f * E.Y * FMath::Pow(FMath::Abs(K), 2.2f)) + V3(0.f, E.Y * FMath::Sin(K * UE_HALF_PI), 0.f));
        }
    }
    M.Mat = ETerraMat::Paint;
    M.Sheet(G, Cols, 0.004f);
    M.Mat = ETerraMat::Interior;
    M.Box(V3(0.036f, 0.f, -0.160f), V3(0.034f, 0.040f, 0.028f), 0.008f); // carrier under the clamp
    D.Mat = ETerraMat::Steel;
    for (float X : { 0.012f, 0.062f }) { for (float Y : { -0.030f, 0.030f }) { D.Cylinder(V3(X, Y, -0.186f), V3(X, Y, -0.194f), 0.006f, 6, 0.001f); } }
}

// Lower legs with their guards, axle lugs and caliper; slides in the upper tubes. Wheel centre at (0.05, 0, -0.655).
static void Legs(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Chrome;
        M.Cylinder(V3(0.05f, S * 0.098f, -0.62f), V3(0.05f, S * 0.098f, -0.24f), 0.0240f, 22);
        M.Mat = ETerraMat::Frame;
        M.Prism({ V2(0.022f, -0.56f), V2(0.078f, -0.56f), V2(0.084f, -0.64f), V2(0.080f, -0.685f), V2(0.050f, -0.700f), V2(0.020f, -0.685f), V2(0.016f, -0.64f) }, S * 0.098f - 0.026f, S * 0.098f + 0.024f, 0.012f);
        M.Mat = ETerraMat::Steel;
        M.Cylinder(V3(0.05f, S * 0.120f, -0.655f), V3(0.05f, S * 0.136f, -0.655f), 0.017f, 6, 0.003f);
        // Guard: a half shell round the front of the leg down to the axle.
        TArray<V3> G;
        const TArray<V3> Line = { V3(0.05f, 0.034f, -0.325f), V3(0.05f, 0.037f, -0.42f), V3(0.052f, 0.039f, -0.54f), V3(0.056f, 0.044f, -0.66f), V3(0.052f, 0.040f, -0.715f) }; // x, radius, z
        for (int32 R = 0; R <= 14; ++R) { const V3 E = Curve(Line, float(R) / 14.f); for (int32 C = 0; C < 11; ++C) { const float K = FMath::DegreesToRadians(-100.f + 20.f * float(C)); G.Add(V3(E.X + FMath::Cos(K) * E.Y, S * 0.098f + FMath::Sin(K) * E.Y, E.Z)); } }
        M.Mat = ETerraMat::Paint;
        M.Sheet(G, 11, 0.003f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { const float K = FMath::DegreesToRadians(FMath::Lerp(-80.f, 80.f, U)); N = V3(FMath::Cos(K), FMath::Sin(K), 0.f); Q = V3(0.056f, S * 0.098f, FMath::Lerp(-0.69f, -0.50f, T)) + N * 0.045f; B = 0.05f - 0.8f * T; }, 14, 12, 0.005f);
    }
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(0.05f, -0.10f, -0.655f), V3(0.05f, 0.10f, -0.655f), 0.012f, 14);
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-0.040f, -0.066f, -0.590f), V3(0.030f, 0.022f, 0.040f), 0.010f);
    D.Mat = ETerraMat::Steel;
    for (float Z : { -0.612f, -0.568f }) { D.Cylinder(V3(-0.040f, -0.088f, Z), V3(-0.040f, -0.095f, Z), 0.008f, 6, 0.001f); }
    D.Mat = ETerraMat::Rubber;
    D.Tube({ V3(-0.040f, -0.080f, -0.552f), V3(-0.010f, -0.118f, -0.50f), V3(0.020f, -0.135f, -0.40f), V3(0.075f, -0.128f, -0.32f) }, 0.0042f, 6);
}

// Swingarm, chain and rear brake; the arm points at the axle, along -X.
static void Rear(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Frame;
        M.Prism({ V2(0.024f, -0.030f), V2(0.030f, 0.f), V2(0.022f, 0.032f), V2(-0.10f, 0.042f), V2(-0.32f, 0.036f), V2(-0.56f, 0.024f), V2(-0.63f, 0.020f), V2(-0.64f, 0.f), V2(-0.63f, -0.020f), V2(-0.56f, -0.024f), V2(-0.30f, -0.032f), V2(-0.12f, -0.040f) }, S * 0.090f - 0.015f, S * 0.090f + 0.015f, 0.008f);
        M.Mat = ETerraMat::Steel;
        M.Box(V3(AxleX, S * 0.107f, 0.f), V3(0.034f, 0.003f, 0.013f), 0.001f);
        M.Cylinder(V3(AxleX, S * 0.107f, 0.f), V3(AxleX, S * 0.124f, 0.f), 0.016f, 6, 0.003f);
        D.Mat = ETerraMat::Steel;
        D.Cylinder(V3(-0.638f, S * 0.090f, 0.f), V3(-0.665f, S * 0.090f, 0.f), 0.005f, 8);
        D.Cylinder(V3(-0.640f, S * 0.090f, 0.f), V3(-0.648f, S * 0.090f, 0.f), 0.009f, 6, 0.001f);
    }
    M.Mat = ETerraMat::Frame;
    M.Prism({ V2(-0.055f, -0.034f), V2(-0.055f, 0.034f), V2(-0.150f, 0.036f), V2(-0.175f, 0.f), V2(-0.150f, -0.034f) }, -0.080f, 0.080f, 0.012f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(AxleX, -0.10f, 0.f), V3(AxleX, 0.10f, 0.f), 0.012f, 14);
    M.Mat = ETerraMat::Rubber;
    M.Box(V3(-0.13f, -0.094f, 0.043f), V3(0.13f, 0.016f, 0.005f), 0.002f);
    M.Mat = ETerraMat::Interior;
    M.Prism({ V2(-0.42f, -0.030f), V2(-0.50f, -0.026f), V2(-0.495f, -0.115f), V2(-0.43f, -0.105f) }, -0.112f, -0.080f, 0.006f); // chain guide
    // Chain: side plates link by link between the sprockets.
    constexpr float Yc = -0.095f, Rf = 0.036f, Rr = 0.096f;
    const V2 F(0.058f, 0.f), R(AxleX, 0.f);
    TArray<V2> Loop;
    for (int32 I = 0; I <= 8; ++I) { const float A = FMath::DegreesToRadians(-96.f + 24.f * float(I)); Loop.Add(F + V2(FMath::Cos(A), FMath::Sin(A)) * Rf); }
    for (int32 I = 0; I <= 14; ++I) { const float A = FMath::DegreesToRadians(84.f + 13.7f * float(I)); Loop.Add(R + V2(FMath::Cos(A), FMath::Sin(A)) * Rr); }
    Loop.Add(V2(Loop[0]));
    TArray<V3> Line;
    for (const V2& Q : Loop) { Line.Add(V3(Q.X, Yc, Q.Y)); }
    M.Mat = ETerraMat::Steel;
    M.Tube(Line, 0.0050f, 6);
    D.Mat = ETerraMat::Steel;
    float Left = 0.f;
    for (int32 I = 0; I + 1 < Line.Num(); ++I)
    {
        const V3 Step = Line[I + 1] - Line[I];
        const float L = Step.Size();
        if (L < 1e-4f) { continue; }
        for (; Left < L; Left += 0.0318f)
        {
            const V3 P = Line[I] + Step * (Left / L);
            for (float E : { -0.008f, 0.008f }) { D.Strut(P + V3(0.f, E, 0.f), P + V3(0.f, E, 0.f) + Step / L * 0.019f, V3(0.f, 1.f, 0.f), 0.0075f, 0.0010f, 0.0004f); }
        }
        Left -= L;
    }
    // Rear caliper and hose, right.
    M.Mat = ETerraMat::Frame;
    M.Box(V3(AxleX + 0.085f, 0.066f, 0.062f), V3(0.034f, 0.014f, 0.024f), 0.008f);
    D.Mat = ETerraMat::Rubber;
    D.Tube({ V3(AxleX + 0.115f, 0.070f, 0.060f), V3(-0.33f, 0.098f, 0.050f), V3(-0.05f, 0.098f, 0.046f) }, 0.004f, 6);
}
} // namespace Cross

void BuildBike(FTerraVehicleModel& V)
{
    using namespace Cross;
    V.Orbit = 4.2f;
    V.ViewPitch = -27.f;
    V.Eye = V3(-0.05f, 0.f, 0.56f); // looks over the bars
    V.Exhaust = V3(-0.86f, 0.17f, 0.82f);
    { FTerraMesh& M = V.Add(EPart::Chassis); Main(M, V.Detail()); }
    for (int32 I = 0; I < 2; ++I)
    {
        FTerraMesh& M = V.Add(EPart::Wheel, I, 0.35f);
        FTerraMesh& D = V.Detail();
        // Brake disc on the left in front, on the right behind.
        const FTerraMesh::FScope S(M, V3::ZeroVector, FRotator3f(0.f, I == 0 ? 0.f : 180.f, 0.f));
        Wheel(M, ETyre::Knobbly, I == 0 ? 0.35f : 0.34f, I == 0 ? 0.085f : 0.115f, 1.f);
        if (I == 0) { continue; }
        TArray<V2> Teeth;
        for (int32 K = 0; K < 100; ++K) { const float A = 2.f * UE_PI * float(K) / 100.f, Rr = (K & 1) ? 0.092f : 0.100f; Teeth.Add(V2(FMath::Cos(A) * Rr, FMath::Sin(A) * Rr)); }
        M.Mat = ETerraMat::Steel;
        M.Prism(Teeth, 0.092f, 0.098f, 0.001f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.f, 0.050f, 0.f), V3(0.f, 0.093f, 0.f), 0.066f, 24, 0.006f);
        D.Mat = ETerraMat::Steel;
        D.Bolts(V3(0.f, -0.098f, 0.f), 0.054f, 6, 0.0055f, -1.f);
    }
    { FTerraMesh& M = V.Add(EPart::Handlebar, 0, 0.92f); Bars(M, V.Detail()); }
    V.Lamps.Add({ EPart::Handlebar, V3(0.17f, 0.f, 0.01f), -32.f, 0.f, 4.f, 44.f });
    for (int32 I = 0; I < 2; ++I)
    {
        const float S = I == 0 ? -1.f : 1.f;
        FTerraGrip& H = V.Hands[I];
        H.bUsed = true;
        H.Frame = EPart::Handlebar;
        H.Pos = V3(0.0345f, S * 0.335f, 0.2765f);  // middle of the rubber grip, see Bars
        H.Along = V3(0.68f, -S * 0.20f, -0.70f);   // forward over the bar, in its raked space
        H.Palm = V3(-0.70f, 0.f, -0.70f);
        FTerraGrip& F = V.Feet[I];
        F.bUsed = true;
        F.Pos = V3(-0.215f, S * 0.190f, 0.402f);   // the ball of the foot on the footrest
        F.Along = V3(1.f, S * 0.10f, -0.08f);
    }
    { FTerraScreen& S = V.Screens.AddDefaulted_GetRef(); S.Frame = EPart::Handlebar; S.Page = 2; S.Centre = V3(0.018f, 0.f, 0.2185f); S.Tilt = 62.f; S.Half = FVector2f(0.046f, 0.026f); }
    { FTerraMesh& M = V.Add(EPart::Fork, 0, 0.6f); Legs(M, V.Detail()); }
    { FTerraMesh& M = V.Add(EPart::Swingarm, 0, 0.42f); Rear(M, V.Detail()); }
}
}
