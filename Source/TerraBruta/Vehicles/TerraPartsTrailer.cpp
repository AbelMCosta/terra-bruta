// Tandem tipping trailer, 8 t payload: pressed steel body, leaf springs, swinging tailgate, V drawbar with jockey wheel.
#include "Vehicles/TerraVehicleParts.h"

using terra::EPart;

namespace TerraParts
{
namespace Tipper
{
constexpr float X0 = -0.15f, X1 = 3.80f, Hw = 1.06f, Z0 = 0.10f, Z1 = 0.85f; // inside of the body; origin at its hinge
constexpr float WheelR = 0.50f, WheelY = 1.00f;

static void Body(FTerraMesh& M, FTerraMesh& D)
{
    // Floor with rounded sides, polished by the load sliding out.
    constexpr int32 Cols = 25, Rows = 9;
    TArray<V3> G;
    for (int32 R = 0; R < Rows; ++R)
    {
        for (int32 C = 0; C < Cols; ++C)
        {
            const float Y = Hw * (2.f * float(C) / float(Cols - 1) - 1.f), E = FMath::Max(0.f, FMath::Abs(Y) / Hw - 0.80f) / 0.20f;
            G.Add(V3(FMath::Lerp(X0, X1, float(R) / float(Rows - 1)), Y, Z0 + 0.14f * E * E));
        }
    }
    M.Mat = ETerraMat::Steel;
    M.bWorn = true;
    // Soil film over most of it: bare steel only in the tracks where loads slide.
    M.Smear = [](const FVector& Q) { return 0.80f + 0.50f * float(FMath::PerlinNoise3D(FVector(Q.X * 0.7, Q.Y * 2.6, 3.0))) + 0.25f * float(FMath::PerlinNoise3D(Q * 5.0)); };
    M.Sheet(G, Cols, 0.020f);
    M.bWorn = false;
    for (float S : { -1.f, 1.f })
    {
        const float Y = S * Hw;
        const V3 Off(0.f, S, 0.f);
        M.Mat = ETerraMat::Paint;
        Plate(M, { V2(X0, Z0 - 0.02f), V2(X1, Z0 - 0.02f), V2(X1, Z1), V2(X0, Z1) }, Y, 0.022f, 0.005f);
        // Pressed ribs with sloping flanks, rolled top rail, bottom rail.
        constexpr int32 Ribs = 7;
        for (int32 I = 0; I < Ribs; ++I)
        {
            const float X = FMath::Lerp(X0 + 0.42f, X1 - 0.42f, float(I) / float(Ribs - 1)), A = Y + S * 0.010f, B = Y + S * 0.066f;
            const TArray<V3> Rib = { V3(X - 0.085f, A, Z0 + 0.05f), V3(X - 0.045f, B, Z0 + 0.05f), V3(X + 0.045f, B, Z0 + 0.05f), V3(X + 0.085f, A, Z0 + 0.05f), V3(X - 0.085f, A, Z1 - 0.03f), V3(X - 0.045f, B, Z1 - 0.03f), V3(X + 0.045f, B, Z1 - 0.03f), V3(X + 0.085f, A, Z1 - 0.03f) };
            M.Skin(Rib, 4, V3(X, Y, 0.5f * (Z0 + Z1)));
            D.Mat = ETerraMat::Paint;
            for (float E : { -0.088f, 0.088f }) { D.Weld(V3(X + E, Y + S * 0.012f, Z0 + 0.06f), V3(X + E, Y + S * 0.012f, Z1 - 0.05f), 0.005f); }
        }
        M.Mat = ETerraMat::Paint;
        M.Prism({ V2(X0 - 0.02f, Z1 - 0.045f), V2(X1 + 0.03f, Z1 - 0.045f), V2(X1 + 0.03f, Z1 + 0.055f), V2(X0 - 0.02f, Z1 + 0.055f) }, Y - S * 0.030f, Y + S * 0.090f, 0.026f);
        M.Prism({ V2(X0, Z0 - 0.055f), V2(X1, Z0 - 0.055f), V2(X1, Z0 + 0.055f), V2(X0, Z0 + 0.055f) }, Y - S * 0.040f, Y + S * 0.085f, 0.018f);
        // Corner posts.
        for (float X : { X0 + 0.045f, X1 - 0.040f }) { M.Box(V3(X, Y + S * 0.030f, 0.5f * (Z0 + Z1)), V3(0.055f, 0.055f, 0.5f * (Z1 - Z0) + 0.02f), 0.016f); }
        Name(M, TEXT("CARGABURRO"), V3(1.82f, S * 1.125f, 0.49f), S, 0.20f, 0.f, 1.02f);
        // Lashing rings under the rail, side reflectors, frame rails under the floor.
        M.Mat = ETerraMat::Frame;
        D.Mat = ETerraMat::Frame;
        for (float X : { 0.55f, 1.80f, 3.10f }) { D.Tube({ V3(X - 0.035f, Y + S * 0.088f, Z0 - 0.03f), V3(X - 0.030f, Y + S * 0.105f, Z0 - 0.085f), V3(X + 0.030f, Y + S * 0.105f, Z0 - 0.085f), V3(X + 0.035f, Y + S * 0.088f, Z0 - 0.03f) }, 0.007f, 6); }
        D.Mat = ETerraMat::Accent;
        for (float X : { 0.25f, 3.45f }) { D.Box(V3(X, Y + S * 0.087f, Z0 + 0.005f), V3(0.05f, 0.004f, 0.018f), 0.003f); }
        M.Mat = ETerraMat::Frame;
        M.Box(V3(0.5f * (X0 + X1), S * 0.38f, Z0 - 0.075f), V3(0.5f * (X1 - X0) - 0.05f, 0.040f, 0.062f), 0.012f);
        M.Pin(V3(-0.12f, S * 1.10f, 0.86f), 0.055f, 0.018f);
        M.Pin(V3(0.f, S * 0.42f, 0.f), 0.075f, 0.030f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(X0 + 0.1f, X1 - 0.1f, U), Y + S * 0.013f, FMath::Lerp(Z0 + 0.055f, Z0 + 0.24f, T)); N = Off; B = -0.05f - 0.8f * T; }, 50, 5, 0.010f);
    }
    for (int32 I = 0; I < 7; ++I) { M.Mat = ETerraMat::Frame; M.Box(V3(FMath::Lerp(X0 + 0.1f, X1 - 0.1f, float(I) / 6.f), 0.f, Z0 - 0.045f), V3(0.040f, Hw * 0.98f, 0.034f), 0.008f); }
    // Headboard with an open guard above it that keeps the load off the towing machine.
    M.Mat = ETerraMat::Paint;
    M.Box(V3(X1 + 0.005f, 0.f, 0.5f * (Z0 + Z1)), V3(0.012f, Hw, 0.5f * (Z1 - Z0) + 0.05f), 0.004f);
    for (int32 I = 0; I < 5; ++I) { M.Box(V3(X1 + 0.040f, Hw * (0.4f * float(I) - 0.8f), 0.5f * (Z0 + Z1)), V3(0.032f, 0.045f, 0.5f * (Z1 - Z0)), 0.014f); }
    M.Box(V3(X1 + 0.02f, 0.f, Z1 + 0.005f), V3(0.045f, Hw + 0.03f, 0.045f), 0.016f);
    M.Tube({ V3(X1 + 0.02f, -1.02f, Z1 + 0.03f), V3(X1 + 0.02f, -1.02f, Z1 + 0.30f), V3(X1 + 0.02f, -0.94f, Z1 + 0.37f), V3(X1 + 0.02f, 0.94f, Z1 + 0.37f), V3(X1 + 0.02f, 1.02f, Z1 + 0.30f), V3(X1 + 0.02f, 1.02f, Z1 + 0.03f) }, 0.024f, 10);
    for (int32 I = 0; I < 11; ++I) { const float Y = -0.85f + 0.17f * float(I); M.Tube({ V3(X1 + 0.02f, Y, Z1 + 0.03f), V3(X1 + 0.02f, Y, Z1 + 0.37f) }, 0.008f, 6); }
    M.Mat = ETerraMat::Frame;
    M.Pin(V3(2.95f, 0.f, -0.06f), 0.09f, 0.032f);
    for (float S : { -1.f, 1.f }) { Plate(M, { V2(2.80f, 0.04f), V2(3.10f, 0.04f), V2(3.02f, -0.09f), V2(2.95f, -0.12f), V2(2.88f, -0.09f) }, S * 0.065f, 0.022f, 0.006f); }
}

static void Frame(FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Frame;
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        // Channel rails running into the V of the drawbar.
        M.Mat = ETerraMat::Frame;
        M.Box(V3(-0.75f, S * 0.42f, 0.78f), V3(2.02f, 0.045f, 0.080f), 0.014f);
        M.Strut(V3(1.20f, S * 0.42f, 0.77f), V3(2.72f, S * 0.075f, 0.75f), Off, 0.070f, 0.040f, 0.012f);
        for (float X : { -0.35f, -1.45f })
        {
            // Leaf spring: seven leaves, hanger, shackle, U-bolts.
            M.Mat = ETerraMat::Steel;
            for (int32 L = 0; L < 7; ++L)
            {
                const float H = 0.47f - 0.055f * float(L), Z = 0.60f - 0.0125f * float(L), K = 0.095f / FMath::Square(0.47f);
                TArray<V3> Leaf;
                for (int32 I = 0; I <= 6; ++I) { const float U = H * (float(I) / 3.f - 1.f); Leaf.Add(V3(X + U, S * 0.62f, Z + K * U * U)); }
                for (int32 I = 0; I < 6; ++I) { M.Strut(Leaf[I], Leaf[I + 1], Off, 0.0055f, 0.032f, 0.001f); }
            }
            M.Mat = ETerraMat::Frame;
            for (float E : { -0.48f, 0.48f })
            {
                Plate(M, { V2(X + E - 0.055f, 0.80f), V2(X + E + 0.055f, 0.80f), V2(X + E + 0.035f, 0.67f), V2(X + E - 0.035f, 0.67f) }, S * 0.575f, 0.012f, 0.003f);
                Plate(M, { V2(X + E - 0.055f, 0.80f), V2(X + E + 0.055f, 0.80f), V2(X + E + 0.035f, 0.67f), V2(X + E - 0.035f, 0.67f) }, S * 0.665f, 0.012f, 0.003f);
                D.Mat = ETerraMat::Steel;
                D.Cylinder(V3(X + E, S * 0.56f, 0.695f), V3(X + E, S * 0.685f, 0.695f), 0.017f, 10);
                M.Box(V3(X + E, S * 0.54f, 0.785f), V3(0.060f, 0.13f, 0.030f), 0.008f);
            }
            M.Box(V3(X, S * 0.62f, 0.505f), V3(0.075f, 0.055f, 0.014f), 0.004f);
            D.Mat = ETerraMat::Steel;
            for (float Ex : { -0.045f, 0.045f }) { D.Tube({ V3(X + Ex, S * 0.578f, 0.48f), V3(X + Ex, S * 0.578f, 0.63f), V3(X + Ex, S * 0.662f, 0.63f), V3(X + Ex, S * 0.662f, 0.48f) }, 0.009f, 6); }
            // Brake drum with its lever.
            M.Mat = ETerraMat::Frame;
            M.Cylinder(V3(X, S * 0.72f, WheelR), V3(X, S * 0.83f, WheelR), 0.175f, 28, 0.012f);
            D.Mat = ETerraMat::Frame;
            D.Strut(V3(X + 0.09f, S * 0.70f, WheelR + 0.06f), V3(X + 0.16f, S * 0.70f, WheelR + 0.24f), Off, 0.012f, 0.008f, 0.002f);
        }
        // Rounded guards ahead of and behind the wheels, just under the floor.
        for (const V3& Q : { V3(-0.35f, 8.f, 50.f), V3(-1.45f, 130.f, 172.f) })
        {
            TArray<V3> F;
            constexpr int32 Cols = 5, Steps = 8;
            for (int32 I = 0; I <= Steps; ++I)
            {
                const float A = FMath::DegreesToRadians(FMath::Lerp(Q.Y, Q.Z, float(I) / Steps));
                for (const V2& P : { V2(0.79f, 0.f), V2(1.00f, 0.008f), V2(1.17f, 0.f), V2(1.195f, -0.018f), V2(1.20f, -0.055f) }) { F.Add(V3(Q.X + FMath::Cos(A) * (0.59f + P.Y), S * P.X, WheelR + FMath::Sin(A) * (0.59f + P.Y))); }
            }
            M.Mat = ETerraMat::Paint;
            M.Sheet(F, Cols, 0.010f);
            M.Mat = ETerraMat::Frame;
            const float A = FMath::DegreesToRadians(0.5f * (Q.Y + Q.Z));
            M.Tube({ V3(Q.X + FMath::Cos(A) * 0.61f, S * 0.45f, 0.80f), V3(Q.X + FMath::Cos(A) * 0.61f, S * 1.05f, WheelR + FMath::Sin(A) * 0.61f) }, 0.018f, 8);
        }
        M.Mat = ETerraMat::Rubber;
        M.Box(V3(-2.06f, S * WheelY, 0.42f), V3(0.007f, 0.19f, 0.20f), 0.003f);
        // Lamp bar with number plate holder, hinges of the body.
        M.Mat = ETerraMat::Frame;
        M.Box(V3(-2.74f, S * 0.56f, 0.72f), V3(0.022f, 0.50f, 0.055f), 0.010f);
        TailLamp(M, V3(-2.775f, S * 0.86f, 0.72f));
        D.Mat = ETerraMat::BrakeLamp;
        D.Box(V3(-2.768f, S * 0.58f, 0.72f), V3(0.005f, 0.045f, 0.030f), 0.004f);
        M.Mat = ETerraMat::Frame;
        for (float E : { -0.055f, 0.055f }) { Plate(M, { V2(-2.77f, 0.80f), V2(-2.60f, 0.80f), V2(-2.69f, 0.99f), V2(-2.75f, 1.005f), V2(-2.80f, 0.97f) }, S * 0.42f + E, 0.020f, 0.005f); }
        // Safety chains with links.
        D.Mat = ETerraMat::Steel;
        const V3 C[] = { V3(2.66f, S * 0.10f, 0.70f), V3(2.72f, S * 0.13f, 0.59f), V3(2.80f, S * 0.13f, 0.54f), V3(2.88f, S * 0.11f, 0.57f), V3(2.93f, S * 0.08f, 0.66f) };
        for (int32 I = 0; I + 1 < UE_ARRAY_COUNT(C); ++I) { for (float T : { 0.f, 0.5f }) { const V3 A = FMath::Lerp(C[I], C[I + 1], T), B = FMath::Lerp(C[I], C[I + 1], T + 0.62f), W = T > 0.f ? V3(0.f, 0.010f, 0.f) : V3(0.008f, 0.f, 0.008f); D.Tube({ A + W, B + W, B - W, A - W, A + W }, 0.0045f, 5); } }
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-2.6f, 1.1f, U), S * 0.467f, FMath::Lerp(0.70f, 0.86f, T)); N = Off; B = 0.10f - 0.6f * T; }, 46, 4, 0.012f);
    }
    M.Mat = ETerraMat::Frame;
    for (float X : { -0.35f, -1.45f }) { M.Box(V3(X, 0.f, WheelR), V3(0.045f, 0.74f, 0.045f), 0.008f); }
    for (float X : { 1.15f, 0.25f, -0.90f, -1.95f, -2.62f }) { M.Box(V3(X, 0.f, 0.78f), V3(0.045f, 0.42f, 0.055f), 0.010f); }
    // Coupling head with ring, hoses parked on a bracket.
    M.Box(V3(2.70f, 0.f, 0.75f), V3(0.14f, 0.095f, 0.070f), 0.018f);
    M.Cylinder(V3(2.82f, 0.f, 0.75f), V3(2.90f, 0.f, 0.75f), 0.050f, 20, 0.010f);
    M.Mat = ETerraMat::Steel;
    TArray<V3> Eye;
    for (int32 I = 0; I <= 20; ++I) { const float A = 2.f * UE_PI * float(I) / 20.f; Eye.Add(V3(2.95f + FMath::Cos(A) * 0.058f, FMath::Sin(A) * 0.058f, 0.75f)); }
    M.Tube(Eye, 0.024f, 10);
    D.Mat = ETerraMat::Rubber;
    for (float Y : { -0.03f, 0.03f }) { D.Hose(V3(1.60f, Y, 0.78f), V3(2.62f, Y * 1.6f, 0.90f), V3(0.f, 0.f, 0.14f), 0.013f); }
    // Jockey wheel: clamp, screw tube, crank and rubber wheel on the ground.
    M.Mat = ETerraMat::Frame;
    constexpr float Jx = 2.35f, Jy = 0.27f;
    M.Box(V3(Jx, 0.20f, 0.76f), V3(0.05f, 0.05f, 0.06f), 0.010f);
    M.Cylinder(V3(Jx, Jy, 0.40f), V3(Jx, Jy, 1.04f), 0.034f, 16, 0.006f);
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(Jx, Jy, 0.24f), V3(Jx, Jy, 0.42f), 0.024f, 14);
    M.Mat = ETerraMat::Frame;
    for (float E : { -0.050f, 0.050f }) { Plate(M, { V2(Jx - 0.035f, 0.26f), V2(Jx + 0.035f, 0.26f), V2(Jx + 0.030f, 0.10f), V2(Jx - 0.030f, 0.10f) }, Jy + E, 0.008f, 0.002f); }
    M.Box(V3(Jx, Jy, 0.255f), V3(0.035f, 0.055f, 0.008f), 0.002f);
    D.Mat = ETerraMat::Steel;
    D.Tube({ V3(Jx, Jy, 1.03f), V3(Jx, Jy, 1.075f), V3(Jx, Jy + 0.13f, 1.075f) }, 0.009f, 8);
    D.Mat = ETerraMat::Rubber;
    D.Cylinder(V3(Jx, Jy + 0.13f, 1.06f), V3(Jx, Jy + 0.13f, 1.16f), 0.015f, 10);
    {
        const FTerraMesh::FScope Sc(M, V3(Jx, Jy, 0.115f));
        M.Mat = ETerraMat::Rubber;
        M.Lathe({ V2(-0.036f, 0.06f), V2(-0.038f, 0.095f), V2(-0.024f, 0.112f), V2(0.f, 0.115f), V2(0.024f, 0.112f), V2(0.038f, 0.095f), V2(0.036f, 0.06f) }, 26);
        M.Mat = ETerraMat::Paint;
        M.Cylinder(V3(0.f, -0.034f, 0.f), V3(0.f, 0.034f, 0.f), 0.064f, 20, 0.008f);
    }
    // Tool box across the V, tipping cylinder foot, valve.
    M.Mat = ETerraMat::Paint;
    M.Prism({ V2(1.42f, 0.86f), V2(1.86f, 0.86f), V2(1.86f, 1.05f), V2(1.80f, 1.10f), V2(1.48f, 1.10f), V2(1.42f, 1.05f) }, -0.26f, 0.26f, 0.020f);
    D.Mat = ETerraMat::Frame;
    D.Box(V3(1.866f, 0.f, 1.00f), V3(0.008f, 0.045f, 0.022f), 0.004f);
    M.Mat = ETerraMat::Frame;
    M.Pin(V3(-0.60f, 0.f, 0.72f), 0.10f, 0.032f);
    for (float S : { -1.f, 1.f }) { Plate(M, { V2(-0.74f, 0.84f), V2(-0.46f, 0.84f), V2(-0.54f, 0.68f), V2(-0.66f, 0.68f) }, S * 0.075f, 0.022f, 0.005f); }
}

// Tailgate, origin on its top hinge.
static void Gate(FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Paint;
    M.Box(V3(0.f, 0.f, -0.42f), V3(0.012f, 1.03f, 0.40f), 0.005f);
    for (float Z : { -0.055f, -0.775f }) { M.Box(V3(-0.034f, 0.f, Z), V3(0.030f, 1.03f, 0.042f), 0.016f); }
    // Pressed cross ribs and uprights with sloping flanks.
    const TArray<V3> Rib = { V3(-0.012f, -1.0f, -0.50f), V3(-0.050f, -1.0f, -0.46f), V3(-0.050f, -1.0f, -0.38f), V3(-0.012f, -1.0f, -0.34f), V3(-0.012f, 1.0f, -0.50f), V3(-0.050f, 1.0f, -0.46f), V3(-0.050f, 1.0f, -0.38f), V3(-0.012f, 1.0f, -0.34f) };
    M.Skin(Rib, 4, V3(0.f, 0.f, -0.42f));
    for (float Y : { -0.98f, -0.34f, 0.34f, 0.98f })
    {
        M.Box(V3(-0.036f, Y, -0.42f), V3(0.028f, 0.045f, 0.36f), 0.014f);
        D.Mat = ETerraMat::Paint;
        D.Weld(V3(-0.014f, Y + 0.048f, -0.72f), V3(-0.014f, Y + 0.048f, -0.10f), 0.004f);
    }
    for (float S : { -1.f, 1.f })
    {
        // Hinge arms over the pins, hooks and lever of the latch.
        M.Mat = ETerraMat::Frame;
        M.Box(V3(-0.005f, S * 1.02f, -0.02f), V3(0.036f, 0.038f, 0.065f), 0.012f);
        M.Pin(V3(0.f, S * 1.06f, 0.f), 0.055f, 0.017f);
        M.Prism({ V2(-0.055f, -0.72f), V2(-0.085f, -0.75f), V2(-0.085f, -0.83f), V2(-0.030f, -0.87f), V2(0.045f, -0.86f), V2(0.045f, -0.835f), V2(-0.020f, -0.83f), V2(-0.050f, -0.80f) }, S * 0.86f - 0.014f, S * 0.86f + 0.014f, 0.004f);
        D.Mat = ETerraMat::Steel;
        D.Tube({ V3(-0.072f, S * 0.86f, -0.76f), V3(-0.092f, S * 0.86f, -0.66f), V3(-0.092f, S * 0.86f, -0.52f) }, 0.010f, 8);
        D.Mat = ETerraMat::Accent;
        D.Box(V3(-0.066f, S * 0.72f, -0.775f), V3(0.003f, 0.09f, 0.022f), 0.002f);
    }
    M.Mud([](float U, float T, V3& Q, V3& N, float& B) { Q = V3(-0.014f, FMath::Lerp(-0.95f, 0.95f, U), FMath::Lerp(-0.72f, -0.52f, T)); N = V3(-1.f, 0.f, 0.f); B = -0.05f - 0.7f * T; }, 40, 5, 0.010f);
}
} // namespace Tipper

void BuildTrailer(FTerraVehicleModel& V)
{
    using namespace Tipper;
    V.Orbit = 8.f;
    { FTerraMesh& M = V.Add(EPart::Chassis); Tipper::Frame(M, V.Detail()); }
    for (int32 I = 0; I < 4; ++I) { Wheel(V.Add(EPart::Wheel, I, WheelR), ETyre::Trailer, WheelR, 0.38f, (I & 1) ? 1.f : -1.f); }
    { FTerraMesh& M = V.Add(EPart::Bed, 0, 0.95f); Tipper::Body(M, V.Detail()); }
    {
        // Index 1 of the bed: hangs from the top pins and swings free as the bed rises.
        FTerraMesh& M = V.Add(EPart::Bed, 1, 1.8f);
        V.Gate = V3(-0.17f, 0.f, 0.86f);
        Tipper::Gate(M, V.Detail());
    }
    V.Rams.Add({ EPart::Chassis, EPart::Bed, V3(-0.60f, 0.f, 0.72f), V3(2.95f, 0.f, -0.06f), 0.055f, 0.62f });
}
}
