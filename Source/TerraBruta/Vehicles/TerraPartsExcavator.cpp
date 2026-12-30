// Crawler excavator of the 22 t class: 5.7 m boom, 2.9 m stick, 1.1 m3 bucket on a rocker linkage, tail swing 2.75 m.
#include "Vehicles/TerraVehicleParts.h"

using terra::EPart;

namespace TerraParts
{
namespace Digger
{
constexpr float Deck = 1.12f, SideY = 1.31f;                 // top of the revolving frame, outer side of the house
constexpr float CabY = -0.86f, CabH = 0.45f, CabX = -0.20f;  // cab: middle, half width, rear wall
constexpr float CabTop = 2.90f, Sill = 1.60f;

// Smooth line through the given points.
static TArray<V2> Curve(const TArray<V2>& P, int32 Steps)
{
    TArray<V2> R;
    for (int32 I = 0; I + 1 < P.Num(); ++I)
    {
        const V2 A = P[FMath::Max(I - 1, 0)], B = P[I], C = P[I + 1], D = P[FMath::Min(I + 2, P.Num() - 1)];
        for (int32 K = 0; K < Steps; ++K)
        {
            const float T = float(K) / float(Steps), T2 = T * T, T3 = T2 * T;
            R.Add((B * 2.f + (C - A) * T + (A * 2.f - B * 5.f + C * 4.f - D) * T2 + (B * 3.f - A - C * 3.f + D) * T3) * 0.5f);
        }
    }
    R.Add(P.Last());
    return R;
}

static void Carbody(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        TrackFrame(M, D, V.Track, S);
        // Legs of the X frame run down into the track frames.
        M.Mat = ETerraMat::Frame;
        for (float A : { -1.f, 1.f })
        {
            const FTerraMesh::FScope Sx(M, V3(A * 0.70f, S * 0.70f, 0.60f), FRotator3f(0.f, A * S * 38.f, -S * 9.f));
            M.Box(V3::ZeroVector, V3(0.19f, 0.48f, 0.13f), 0.035f);
        }
        // Rock guard along the rollers, step on the track frame, packed soil on its sloping top.
        M.Slab({ V3(-1.30f, S * 1.375f, 0.175f), V3(1.30f, S * 1.375f, 0.175f), V3(1.42f, S * 1.375f, 0.25f), V3(1.42f, S * 1.375f, 0.32f), V3(-1.42f, S * 1.375f, 0.32f), V3(-1.42f, S * 1.375f, 0.25f) }, Off, 0.025f, 0.008f);
        D.Mat = ETerraMat::Steel;
        for (int32 I = 0; I < 8; ++I) { D.Bolts(V3(-1.23f + 0.35f * float(I), S * 1.378f, 0.27f), 0.f, 1, 0.016f, S); }
        M.Mat = ETerraMat::Frame;
        for (float X : { -0.62f, 0.62f })
        {
            M.Box(V3(X, S * 1.42f, 0.56f), V3(0.17f, 0.060f, 0.016f), 0.005f);
            for (float E : { -0.15f, 0.15f }) { M.Strut(V3(X + E, S * 1.36f, 0.42f), V3(X + E, S * 1.45f, 0.56f), Off, 0.014f, 0.010f, 0.003f); }
        }
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B)
        {
            Q = V3(FMath::Lerp(-1.50f, 1.50f, U), S * FMath::Lerp(1.350f, 1.10f, T), FMath::Lerp(0.50f, 0.585f, T)); N = (Off * (1.f - T) + V3(0.f, 0.f, 1.f)).GetSafeNormal();
            B = 0.50f - 0.6f * FMath::Abs(T - 0.6f);
        }, 48, 6, 0.030f);
    }
    M.Mat = ETerraMat::Frame;
    M.Prism({ V2(-0.85f, 0.50f), V2(0.85f, 0.50f), V2(0.74f, 0.80f), V2(-0.74f, 0.80f) }, -0.64f, 0.64f, 0.035f);
    M.Cylinder(V3(0.f, 0.f, 0.79f), V3(0.f, 0.f, 0.89f), 0.66f, 48, 0.012f);
    M.Mud([](float U, float T, V3& Q, V3& N, float& B) { const float A = 2.f * UE_PI * U, R = FMath::Lerp(0.70f, 0.95f, T); Q = V3(FMath::Cos(A) * R * 0.86f, FMath::Sin(A) * R * 0.72f, 0.805f - 0.04f * T); N = V3(0.f, 0.f, 1.f); B = 0.35f - 0.7f * T; }, 40, 4, 0.030f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(0.f, 0.f, 0.89f), V3(0.f, 0.f, 1.01f), 0.60f, 48, 0.008f);
    D.Mat = ETerraMat::Steel;
    for (int32 I = 0; I < 32; ++I)
    {
        const float A = 2.f * UE_PI * float(I) / 32.f;
        const V3 P(FMath::Cos(A) * 0.63f, FMath::Sin(A) * 0.63f, 0.89f);
        D.Cylinder(P, P + V3(0.f, 0.f, 0.018f), 0.014f, 6, 0.002f);
    }
}

// Rounded cast counterweight; its back follows the tail swing.
static void Counterweight(FTerraMesh& M, FTerraMesh& D)
{
    constexpr float X0 = -1.98f;
    TArray<V2> Plan = { V2(X0, -1.33f), V2(-2.20f, -1.33f), V2(-2.32f, -1.30f), V2(-2.42f, -1.22f) };
    for (int32 I = 0; I <= 10; ++I) { const float Y = -1.08f + 0.216f * float(I); Plan.Add(V2(-FMath::Sqrt(2.75f * 2.75f - Y * Y), Y)); }
    for (int32 I = 3; I >= 0; --I) { Plan.Add(V2(Plan[I].X, -Plan[I].Y)); }
    const V2 Rows[] = { V2(0.16f, 0.98f), V2(0.05f, 1.02f), V2(0.f, 1.12f), V2(0.f, 1.40f), V2(0.f, 1.76f), V2(0.025f, 1.90f), V2(0.08f, 2.00f), V2(0.17f, 2.065f), V2(0.28f, 2.085f) };
    TArray<V3> G;
    for (const V2& R : Rows) { for (const V2& P : Plan) { G.Add(V3(X0 + (P.X - X0) * (1.f - R.X / 0.77f), P.Y * (1.f - R.X / 1.33f), R.Y)); } }
    M.Mat = ETerraMat::Paint;
    M.Skin(G, Plan.Num(), V3(-2.1f, 0.f, 1.5f));
    TArray<V3> Lid, Under;
    for (int32 I = 0; I < Plan.Num(); ++I) { Lid.Add(G[8 * Plan.Num() + I]); Under.Add(G[I]); }
    M.Slab(Lid, V3(0.f, 0.f, 1.f), 0.03f, 0.003f);
    M.Slab(Under, V3(0.f, 0.f, -1.f), 0.03f, 0.003f);
    for (float S : { -1.f, 1.f })
    {
        // Lamps in pockets, lifting eyes, reflectors.
        M.Mat = ETerraMat::Frame;
        const float Xl = -FMath::Sqrt(2.75f * 2.75f - 0.92f * 0.92f);
        {
            const FTerraMesh::FScope Sc(M, V3(Xl, S * 0.92f, 1.58f), FRotator3f(0.f, -S * 19.5f, 0.f)), Sd(D, V3(Xl, S * 0.92f, 1.58f), FRotator3f(0.f, -S * 19.5f, 0.f));
            M.Box(V3::ZeroVector, V3(0.022f, 0.15f, 0.085f), 0.015f);
            TailLamp(M, V3(-0.020f, 0.f, 0.f));
            D.Mat = ETerraMat::BrakeLamp;
            D.Box(V3(-0.004f, 0.f, -0.30f), V3(0.010f, 0.13f, 0.028f), 0.004f);
        }
        M.Mat = ETerraMat::Frame;
        M.Tube({ V3(-2.28f, S * 0.62f, 2.06f), V3(-2.28f, S * 0.62f, 2.17f), V3(-2.28f, S * 0.48f, 2.17f), V3(-2.28f, S * 0.48f, 2.06f) }, 0.020f, 8);
    }
    D.Mat = ETerraMat::Frame;
    D.Cylinder(V3(-2.74f, 0.f, 1.16f), V3(-2.765f, 0.f, 1.16f), 0.055f, 18, 0.006f); // towing pin cover
    M.Mud([](float U, float T, V3& Q, V3& N, float& B) { const float Y = FMath::Lerp(-1.05f, 1.05f, U); Q = V3(-FMath::Sqrt(2.75f * 2.75f - Y * Y), Y, FMath::Lerp(1.05f, 1.22f, T)); N = V3(-1.f, 0.f, 0.f); B = 0.05f - 0.9f * T; }, 40, 5, 0.012f);
}

static void Body(FTerraMesh& M, FTerraMesh& D)
{
    // Revolving frame with a painted edge beam.
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-0.42f, 0.f, 1.06f), V3(1.72f, 1.26f, 0.055f), 0.015f);
    M.Mat = ETerraMat::Paint;
    for (float S : { -1.f, 1.f }) { M.Prism({ V2(-2.0f, 0.985f), V2(1.24f, 0.985f), V2(1.34f, 1.05f), V2(1.34f, Deck), V2(-2.0f, Deck) }, S * 1.285f, S * 1.335f, 0.014f); }
    M.Box(V3(1.32f, 0.86f, 1.055f), V3(0.03f, 0.46f, 0.062f), 0.012f);
    // Boom foot: two strong cheeks with doublers, clevises of the lift cylinders in front.
    for (float S : { -1.f, 1.f })
    {
        Plate(M, { V2(-0.80f, Deck - 0.02f), V2(0.66f, Deck - 0.02f), V2(0.66f, 1.36f), V2(0.52f, 1.84f), V2(0.44f, 1.93f), V2(0.35f, 1.96f), V2(0.26f, 1.93f), V2(0.16f, 1.84f), V2(-0.45f, 1.40f), V2(-0.80f, 1.34f) }, S * 0.2425f, 0.045f, 0.012f);
        M.Weld(V3(-0.78f, S * 0.27f, Deck + 0.004f), V3(0.64f, S * 0.27f, Deck + 0.004f), 0.010f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.35f, S * 0.265f, 1.75f), V3(0.35f, S * 0.290f, 1.75f), 0.125f, 26, 0.008f);
        for (float Y : { 0.232f, 0.396f }) { Plate(M, { V2(0.70f, Deck - 0.03f), V2(0.95f, Deck - 0.03f), V2(0.90f, 1.22f), V2(0.84f, 1.27f), V2(0.76f, 1.27f), V2(0.71f, 1.22f) }, S * Y, 0.024f, 0.006f); }
        M.Pin(V3(0.80f, S * 0.314f, 1.20f), 0.105f, 0.040f);
        M.Mat = ETerraMat::Paint;
    }
    M.Pin(V3(0.35f, 0.f, 1.75f), 0.325f, 0.055f);
    // Between the cheeks: swing motor and main valve with their hoses to the boom.
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-0.52f, 0.f, 1.30f), V3(0.24f, 0.19f, 0.19f), 0.02f);
    M.Cylinder(V3(-0.08f, 0.f, Deck), V3(-0.08f, 0.f, 1.42f), 0.13f, 24, 0.02f);
    M.Cylinder(V3(-0.08f, 0.f, 1.42f), V3(-0.08f, 0.f, 1.55f), 0.085f, 18, 0.015f);
    D.Mat = ETerraMat::Rubber;
    for (int32 I = 0; I < 6; ++I) { D.Hose(V3(-0.34f, -0.14f + 0.056f * float(I), 1.46f), V3(0.46f, -0.14f + 0.056f * float(I), 2.02f), V3(-0.22f, 0.f, 0.26f), 0.016f); }

    // Engine hood across the back with a raised lid.
    M.Mat = ETerraMat::Paint;
    TArray<V3> G;
    const V2 Across[] = { V2(-SideY, Deck), V2(-SideY, 1.96f), V2(-SideY + 0.025f, 2.04f), V2(-SideY + 0.09f, 2.09f), V2(-0.70f, 2.125f), V2(0.f, 2.14f), V2(0.70f, 2.125f), V2(SideY - 0.09f, 2.09f), V2(SideY - 0.025f, 2.04f), V2(SideY, 1.96f), V2(SideY, Deck) };
    for (float X : { -1.985f, -1.45f, -0.94f }) { for (const V2& Q : Across) { G.Add(V3(X, Q.X, Q.Y)); } }
    M.Skin(G, UE_ARRAY_COUNT(Across), V3(-1.45f, 0.f, 1.5f));
    M.Slab({ V3(-0.945f, -SideY + 0.03f, Deck), V3(-0.945f, SideY - 0.03f, Deck), V3(-0.945f, SideY - 0.08f, 2.07f), V3(-0.945f, 0.f, 2.13f), V3(-0.945f, -SideY + 0.08f, 2.07f) }, V3(1.f, 0.f, 0.f), 0.02f, 0.004f);
    M.Prism({ V2(-1.86f, 2.10f), V2(-1.02f, 2.10f), V2(-1.05f, 2.20f), V2(-1.12f, 2.235f), V2(-1.76f, 2.235f), V2(-1.83f, 2.20f) }, -0.62f, 0.44f, 0.030f);
    for (float Y : { -0.36f, 0.18f }) { Louvres(M, D, V3(-1.70f, Y - 0.20f, 2.238f), V3(-1.70f, Y + 0.20f, 2.238f), V3(-1.18f, Y + 0.20f, 2.238f), V3(-1.18f, Y - 0.20f, 2.238f), V3(0.f, 0.f, 1.f), 8); }
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(-1.50f, 0.62f, 2.10f), V3(-1.50f, 0.62f, 2.18f), 0.11f, 20, 0.012f);
    Exhaust(M, V3(-1.50f, 0.62f, 2.16f), 0.62f);
    auto Door = [&](float Xa, float Xb, float S, float Za, float Zb, bool bLouvre)
    {
        const V3 Off(0.f, S, 0.f);
        const float Y = S * (SideY + 0.012f);
        M.Mat = ETerraMat::Paint;
        M.Slab({ V3(Xa, Y, Za), V3(Xb, Y, Za), V3(Xb, Y, Zb), V3(Xa, Y, Zb) }, Off, 0.02f, 0.012f);
        if (bLouvre) { const float Yl = Y + S * 0.006f; Louvres(M, D, V3(Xa + 0.07f, Yl, Za + 0.36f), V3(Xb - 0.07f, Yl, Za + 0.36f), V3(Xb - 0.07f, Yl, Zb - 0.07f), V3(Xa + 0.07f, Yl, Zb - 0.07f), Off, 8); }
        D.Mat = ETerraMat::Frame;
        for (float Z : { Za + 0.10f, Zb - 0.12f }) { D.Cylinder(V3(Xa + 0.02f, Y + S * 0.012f, Z - 0.045f), V3(Xa + 0.02f, Y + S * 0.012f, Z + 0.045f), 0.014f, 8); }
        D.Box(V3(Xb - 0.07f, Y + S * 0.010f, Za + 0.24f), V3(0.045f, 0.010f, 0.025f), 0.006f);
    };
    for (float S : { -1.f, 1.f }) { Door(-1.93f, -1.47f, S, 1.16f, 1.95f, true); Door(-1.45f, -0.97f, S, 1.16f, 1.95f, true); }
    // Behind the cab: air cleaner and cooler bay.
    M.Mat = ETerraMat::Paint;
    M.Prism({ V2(-0.95f, Deck), V2(-0.27f, Deck), V2(-0.27f, 1.98f), V2(-0.33f, 2.05f), V2(-0.95f, 2.05f) }, -SideY, -0.42f, 0.030f);
    Door(-0.91f, -0.31f, -1.f, 1.16f, 1.93f, true);
    // Hydraulic tank, fuel tank and tool box step down towards the front on the right.
    M.Mat = ETerraMat::Paint;
    M.Prism({ V2(-0.94f, Deck), V2(-0.33f, Deck), V2(-0.33f, 2.02f), V2(-0.38f, 2.07f), V2(-0.94f, 2.07f) }, 0.44f, SideY, 0.030f);
    M.Prism({ V2(-0.31f, Deck), V2(0.58f, Deck), V2(0.58f, 1.78f), V2(0.50f, 1.90f), V2(0.38f, 1.95f), V2(-0.31f, 1.95f) }, 0.44f, SideY, 0.040f);
    M.Prism({ V2(0.60f, Deck), V2(1.31f, Deck), V2(1.33f, 1.30f), V2(1.27f, 1.41f), V2(1.18f, 1.45f), V2(0.60f, 1.45f) }, 0.44f, SideY, 0.035f);
    Door(-0.27f, 0.54f, 1.f, 1.16f, 1.68f, false);
    Door(0.64f, 1.26f, 1.f, 1.15f, 1.37f, false);
    D.Mat = ETerraMat::Glass;
    D.Box(V3(-0.42f, SideY + 0.004f, 1.62f), V3(0.018f, 0.006f, 0.09f), 0.f);
    D.Mat = ETerraMat::Frame;
    D.Cylinder(V3(-0.62f, 0.86f, 2.06f), V3(-0.62f, 0.86f, 2.13f), 0.075f, 18, 0.014f);
    D.Cylinder(V3(0.02f, 1.08f, 1.94f), V3(0.02f, 1.08f, 2.00f), 0.060f, 18, 0.014f);
    // Anti-slip strips on everything that is walked on.
    for (int32 I = 0; I < 9; ++I) { D.Box(V3(0.68f + 0.062f * float(I), 0.86f, 1.453f), V3(0.012f, 0.34f, 0.004f), 0.001f); }
    for (int32 I = 0; I < 8; ++I) { D.Box(V3(-0.24f + 0.075f * float(I), 0.70f, 1.953f), V3(0.012f, 0.18f, 0.004f), 0.001f); }
    // Way up: rungs at the front of the tank, high rail round the edge.
    M.Mat = ETerraMat::Frame;
    for (float Z : { 1.60f, 1.75f }) { M.Tube({ V3(0.57f, 0.66f, Z), V3(0.64f, 0.68f, Z), V3(0.64f, 1.06f, Z), V3(0.57f, 1.08f, Z) }, 0.013f, 6); }
    M.Box(V3(1.36f, 0.86f, 1.10f), V3(0.045f, 0.20f, 0.012f), 0.004f);
    Rail(M, { V3(1.24f, 1.24f, 1.42f), V3(1.24f, 1.24f, 2.08f), V3(1.16f, 1.24f, 2.16f), V3(0.66f, 1.24f, 2.20f), V3(0.40f, 1.24f, 2.52f), V3(-0.80f, 1.24f, 2.52f), V3(-0.88f, 1.24f, 2.46f), V3(-0.88f, 1.24f, 2.05f) }, 0.018f);
    Rail(M, { V3(0.40f, 1.24f, 2.52f), V3(0.40f, 1.24f, 1.92f) }, 0.016f);
    Rail(M, { V3(-0.24f, 1.24f, 2.52f), V3(-0.24f, 1.24f, 1.94f) }, 0.016f);
    Rail(M, { V3(0.36f, 1.24f, 2.23f), V3(-0.86f, 1.24f, 2.23f) }, 0.013f);
    Rail(M, { V3(1.24f, 1.24f, 1.80f), V3(0.60f, 1.24f, 1.80f) }, 0.013f);
    Rail(M, { V3(-0.40f, -1.24f, 2.03f), V3(-0.40f, -1.24f, 2.46f), V3(-0.48f, -1.24f, 2.52f), V3(-1.70f, -1.24f, 2.52f), V3(-1.78f, -1.24f, 2.46f), V3(-1.78f, -1.24f, 2.06f) }, 0.018f);
    Rail(M, { V3(-0.42f, -1.24f, 2.27f), V3(-1.76f, -1.24f, 2.27f) }, 0.013f);
    Rail(M, { V3(-1.10f, -1.24f, 2.50f), V3(-1.10f, -1.24f, 2.06f) }, 0.014f);
    Mirror(D, V3(1.22f, 1.26f, 2.04f), 1.f);
    Lamp(M, V3(1.22f, 0.62f, 1.51f), 0.f, 0.070f);
}

// Narrow cab with a front that bulges and curves back into the roof.
static void Cabin(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    const TArray<V2> Line = Curve({ V2(1.43f, Deck), V2(1.545f, 1.34f), V2(1.585f, 1.72f), V2(1.555f, 2.14f), V2(1.43f, 2.56f), V2(1.20f, CabTop) }, 5);
    auto Fx = [&](float Z)
    {
        for (int32 I = 0; I + 1 < Line.Num(); ++I) { if (Z <= Line[I + 1].Y || I + 2 == Line.Num()) { return FMath::Lerp(Line[I].X, Line[I + 1].X, (Z - Line[I].Y) / (Line[I + 1].Y - Line[I].Y)); } }
        return 1.2f;
    };
    auto Hy = [](float Z) { return CabH - 0.045f * FMath::Clamp((Z - Sill) / (CabTop - Sill), 0.f, 1.f); };
    const float Xb = 0.20f, Top = CabTop - 0.09f; // rear edge of the door, upper edge of the windows
    const V3 Hinge(Xb, CabY - CabH - 0.018f, Deck);
    FTerraMesh& Door = HingedDoor(V, EPart::Cab, Hinge, -110.f);
    const FTerraMesh::FScope Hung(Door, -Hinge);
    M.Mat = ETerraMat::Frame;
    M.Box(V3(0.62f, CabY, Deck + 0.02f), V3(0.80f, CabH - 0.03f, 0.035f), 0.012f);
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        auto At = [&](float X, float Z, float Out = 0.f) { return V3(X, CabY + S * (Hy(Z) + Out), Z); };
        // Pillars: the front one follows the curve.
        M.Mat = ETerraMat::Paint;
        TArray<V3> Pillar;
        for (const V2& Q : Line) { Pillar.Add(At(Q.X - 0.035f, Q.Y, -0.035f)); }
        M.Tube(Pillar, 0.040f, 10);
        for (float X : { CabX + 0.04f, Xb - 0.03f })
        {
            M.Strut(At(X, Deck, -0.025f), At(X, Sill, -0.025f), Off, 0.050f, 0.030f, 0.014f);
            M.Strut(At(X, Sill - 0.02f, -0.025f), At(X, CabTop, -0.025f), Off, 0.050f, 0.030f, 0.014f);
        }
        M.Strut(At(CabX, CabTop - 0.04f, -0.025f), At(Fx(CabTop - 0.04f) - 0.02f, CabTop - 0.04f, -0.025f), Off, 0.055f, 0.030f, 0.014f);
        // Lower panels: fixed one behind, door in front.
        M.Slab({ At(CabX, Deck), At(Xb - 0.01f, Deck), At(Xb - 0.01f, Sill), At(CabX, Sill) }, Off, 0.04f, 0.012f);
        TArray<V3> Low = { At(Xb + 0.01f, Deck + 0.03f, 0.008f) };
        for (float Z : { Deck + 0.03f, 1.25f, 1.40f, Sill }) { Low.Add(At(Fx(Z) - 0.075f, Z, 0.008f)); }
        Low.Add(At(Xb + 0.01f, Sill, 0.008f));
        FTerraMesh& Dm = S < 0.f ? Door : M;
        Dm.Mat = ETerraMat::Paint;
        Dm.Slab(Low, Off, 0.045f, 0.014f);
        // Lining of both, with a latch and a grab handle.
        M.Mat = Dm.Mat = ETerraMat::Interior;
        TArray<V3> Trim;
        for (const V3& Q : Low) { Trim.Add(Q - Off * 0.056f); }
        Dm.Slab(Trim, Off, 0.010f, 0.004f);
        M.Slab({ At(CabX + 0.06f, Deck + 0.06f, -0.050f), At(Xb + 0.01f, Deck + 0.06f, -0.050f), At(Xb + 0.01f, Sill, -0.050f), At(CabX + 0.06f, Sill, -0.050f) }, Off, 0.010f, 0.004f);
        Dm.Box(At(0.5f * (Xb + 1.42f), Sill - 0.012f, -0.034f), V3(0.5f * (1.42f - Xb) - 0.02f, 0.022f, 0.018f), 0.010f);
        for (float X : { CabX + 0.04f, Xb - 0.03f }) { M.Strut(At(X, Sill, -0.058f), At(X, CabTop - 0.02f, -0.058f), Off, 0.052f, 0.006f, 0.003f); }
        M.Strut(At(CabX + 0.03f, CabTop - 0.045f, -0.058f), At(1.10f, CabTop - 0.045f, -0.058f), Off, 0.056f, 0.006f, 0.003f);
        Door.Mat = ETerraMat::Rubber;
        if (S < 0.f) { Door.Tube({ At(1.34f, 1.78f, -0.07f), At(1.33f, 1.81f, -0.115f), At(1.31f, 2.02f, -0.115f), At(1.30f, 2.05f, -0.07f) }, 0.010f, 8); } // on the right the display hangs there
        // Panes in rubber: the big one takes the curve of the pillar.
        auto Pane = [&](FTerraMesh& G, const TArray<V3>& Q)
        {
            G.Mat = ETerraMat::Glass;
            G.Slab(Q, Off, 0.010f, 0.f);
            G.Mat = ETerraMat::Rubber;
            TArray<V3> Seal = Q;
            Seal.Add(Q[0]);
            G.Tube(Seal, 0.014f, 6);
        };
        TArray<V3> Big = { At(Xb + 0.05f, Sill + 0.03f) };
        for (float Z : { Sill + 0.03f, 1.85f, 2.10f, 2.35f, 2.60f, Top }) { Big.Add(At(Fx(Z) - 0.095f, Z)); }
        Big.Add(At(Xb + 0.05f, Top));
        Pane(Dm, Big);
        Pane(M, { At(CabX + 0.10f, Sill + 0.03f), At(Xb - 0.09f, Sill + 0.03f), At(Xb - 0.09f, Top), At(CabX + 0.10f, Top) });
        if (S < 0.f)
        {
            // Door furniture, on the outer side only.
            M.Mat = Door.Mat = ETerraMat::Frame;
            Door.Strut(At(Xb + 0.02f, 2.14f, 0.012f), At(Fx(2.14f) - 0.07f, 2.14f, 0.012f), Off, 0.018f, 0.014f, 0.005f);
            for (float Z : { 1.32f, 1.95f, 2.55f }) { Door.Cylinder(At(Xb, Z - 0.06f, 0.018f), At(Xb, Z + 0.06f, 0.018f), 0.018f, 10); }
            Door.Box(At(1.28f, 1.50f, 0.016f), V3(0.09f, 0.010f, 0.040f), 0.008f);
            Door.Mat = ETerraMat::Chrome;
            Door.Tube({ At(1.22f, 1.50f, 0.02f), At(1.22f, 1.50f, 0.055f), At(1.34f, 1.50f, 0.055f), At(1.34f, 1.50f, 0.02f) }, 0.010f, 8);
            Rail(M, { At(CabX + 0.04f, 1.28f, 0.f), At(CabX + 0.04f, 1.31f, 0.09f), At(CabX + 0.04f, 2.40f, 0.11f), At(CabX + 0.04f, 2.43f, 0.f) }, 0.016f);
            M.Mat = ETerraMat::Frame;
            M.Box(V3(0.72f, -1.40f, Deck - 0.05f), V3(0.24f, 0.070f, 0.014f), 0.005f);
        }
    }
    // Front panes bow outwards; a strip parts the lifting upper one from the lower one.
    auto Screen = [&](float Za, float Zb, int32 Rows)
    {
        TArray<V3> G;
        constexpr int32 Cols = 9;
        for (int32 R = 0; R <= Rows; ++R)
        {
            const float Z = FMath::Lerp(Za, Zb, float(R) / float(Rows));
            for (int32 C = 0; C < Cols; ++C) { const float U = 2.f * float(C) / float(Cols - 1) - 1.f; G.Add(V3(Fx(Z) + 0.030f * (1.f - U * U), CabY + U * (Hy(Z) - 0.065f), Z)); }
        }
        M.Mat = ETerraMat::Glass;
        M.Sheet(G, Cols, 0.008f);
        M.Mat = ETerraMat::Rubber;
        TArray<V3> Seal;
        for (int32 C = 0; C < Cols; ++C) { Seal.Add(G[C]); }
        for (int32 R = 1; R <= Rows; ++R) { Seal.Add(G[R * Cols + Cols - 1]); }
        for (int32 C = Cols - 2; C >= 0; --C) { Seal.Add(G[Rows * Cols + C]); }
        for (int32 R = Rows - 1; R >= 0; --R) { Seal.Add(G[R * Cols]); }
        M.Tube(Seal, 0.014f, 6);
    };
    Screen(1.62f, Top, 12);
    Screen(1.24f, 1.57f, 4);
    M.Mat = ETerraMat::Paint;
    M.Box(V3(Fx(1.17f) - 0.03f, CabY, 1.165f), V3(0.045f, CabH - 0.03f, 0.055f), 0.016f);
    M.Box(V3(Fx(CabTop - 0.04f) - 0.02f, CabY, CabTop - 0.045f), V3(0.045f, CabH - 0.08f, 0.050f), 0.016f);
    D.Mat = ETerraMat::Frame;
    D.Cylinder(V3(Fx(1.60f) + 0.01f, CabY + 0.30f, 1.595f), V3(Fx(1.60f) + 0.05f, CabY + 0.30f, 1.595f), 0.022f, 10);
    D.Tube({ V3(Fx(1.60f) + 0.045f, CabY + 0.30f, 1.60f), V3(Fx(1.95f) + 0.045f, CabY + 0.27f, 1.95f) }, 0.009f, 6);
    D.Tube({ V3(Fx(1.70f) + 0.040f, CabY + 0.285f, 1.70f), V3(Fx(1.95f) + 0.042f, CabY + 0.275f, 1.95f), V3(Fx(2.20f) + 0.038f, CabY + 0.265f, 2.20f) }, 0.010f, 5);
    // Rear wall with its window.
    M.Mat = ETerraMat::Paint;
    M.Slab({ V3(CabX, CabY - CabH + 0.02f, Deck), V3(CabX, CabY + CabH - 0.02f, Deck), V3(CabX, CabY + CabH - 0.02f, 1.98f), V3(CabX, CabY - CabH + 0.02f, 1.98f) }, V3(-1.f, 0.f, 0.f), 0.04f, 0.012f);
    M.Box(V3(CabX + 0.035f, CabY, CabTop - 0.05f), V3(0.035f, CabH - 0.07f, 0.055f), 0.014f);
    M.Mat = ETerraMat::Glass;
    M.Slab({ V3(CabX + 0.01f, CabY - 0.35f, 2.00f), V3(CabX + 0.01f, CabY + 0.35f, 2.00f), V3(CabX + 0.01f, CabY + 0.33f, Top), V3(CabX + 0.01f, CabY - 0.33f, Top) }, V3(-1.f, 0.f, 0.f), 0.010f, 0.f);
    M.Mat = ETerraMat::Interior; // lining of the rear wall, panel over the windscreen
    M.Box(V3(CabX + 0.052f, CabY, 0.5f * (Deck + 1.98f) + 0.02f), V3(0.006f, CabH - 0.07f, 0.5f * (1.98f - Deck) - 0.04f), 0.004f);
    Overhead(M, D, Fx(CabTop - 0.04f) - 0.05f, CabY, 0.30f, CabTop - 0.012f);
    // Pressed roof with cropped corners, hatch, lamps and beacon.
    M.Mat = ETerraMat::Paint;
    constexpr int32 Ring = 8;
    TArray<V3> G;
    for (const V2& R : { V2(0.03f, -0.015f), V2(0.f, 0.f), V2(0.f, 0.045f), V2(0.03f, 0.085f), V2(0.10f, 0.115f), V2(0.22f, 0.130f) })
    {
        const float A = CabX - 0.03f + R.X, B = 1.25f - R.X, Y = CabH - 0.01f - R.X, K = FMath::Max(0.03f, 0.13f - R.X * 0.4f);
        const V2 Q[Ring] = { V2(A, -Y + K), V2(A + K, -Y), V2(B - K, -Y), V2(B, -Y + K), V2(B, Y - K), V2(B - K, Y), V2(A + K, Y), V2(A, Y - K) };
        for (int32 I = 0; I <= Ring; ++I) { G.Add(V3(Q[I % Ring].X, CabY + Q[I % Ring].Y, CabTop + R.Y)); }
    }
    M.Skin(G, Ring + 1, V3(0.5f, CabY, CabTop + 0.02f));
    TArray<V3> Lid, Under;
    for (int32 I = 0; I < Ring; ++I) { Lid.Add(G[5 * (Ring + 1) + I]); Under.Add(G[I]); }
    M.Slab(Lid, V3(0.f, 0.f, 1.f), 0.02f, 0.002f);
    M.Mat = ETerraMat::Interior;
    M.Slab(Under, V3(0.f, 0.f, -1.f), 0.02f, 0.002f);
    M.Mat = ETerraMat::Frame;
    M.Box(V3(0.72f, CabY, CabTop + 0.135f), V3(0.26f, 0.25f, 0.018f), 0.012f);
    for (float Y : { -0.30f, 0.30f }) { Lamp(D, V3(1.13f, CabY + Y, CabTop + 0.165f), 0.f, 0.060f); V.Lamps.Add({ EPart::Cab, V3(1.23f, CabY + Y, CabTop + 0.165f), -9.f, 0.f, 1.7f }); }
    M.Mat = ETerraMat::BrakeLamp;
    M.Cylinder(V3(0.02f, CabY + 0.22f, CabTop + 0.12f), V3(0.02f, CabY + 0.22f, CabTop + 0.24f), 0.050f, 18, 0.022f);
    Mirror(D, V3(1.46f, CabY - Hy(2.4f) - 0.01f, 2.40f), -1.f);

    // Inside: seat on its box, then everything the driver works with.
    FCab In;
    In.Centre = V3(0.60f, CabY, 0.5f * (Deck + CabTop)); In.Half = V3(0.78f, CabH - 0.04f, 0.5f * (CabTop - Deck) - 0.02f);
    In.Seat = 0.55f; In.SeatZ = 1.75f;
    CabInterior(M, In);
    M.Mat = ETerraMat::Interior;
    M.Box(V3(0.52f, CabY, 1.25f), V3(0.24f, 0.22f, 0.12f), 0.03f);
    FCockpit P;
    V.RoofPart = EPart::Cab;
    V.Roof = FBox3f(V3(CabX - 0.03f, CabY - CabH, Deck), V3(1.62f, CabY + CabH, CabTop + 0.12f));
    P.Frame = EPart::Cab; P.Hips = V3(0.55f, CabY, 1.75f); P.Floor = Deck + 0.096f; P.Front = 0.88f; P.bWheel = false; P.bTravel = true; P.bGauges = false; P.Lever = V3(0.10f, 0.f, 0.035f);
    P.bTablet = true; P.Room = [&](float Z) { return V2(Fx(Z) - 0.015f, Hy(Z) - 0.03f); }; P.FeetAt = 0.65f; P.FeetWide = 0.082f; // legs stretched out, feet together: they show between the knees
    V.ViewBack = 0.12f; V.ViewUp = 0.10f; V.ViewWide = 20.f; V.ViewPitch = -28.f;
    const V3 Fore(0.f, 1.f, 0.f), Right(-1.f, 0.f, 0.f);
    P.Left = { { ETerraGive::Tool1, Fore, -14.f }, { ETerraGive::Tool3, Right, 12.f } };
    P.Right = { { ETerraGive::Tool0, Fore, -14.f }, { ETerraGive::Tool2, Right, -12.f } };
    Cockpit(V, M, D, P);
    V.Edge = V3(1.45f, 0.f, 0.f);
}

// Gooseneck boom: foot pin at the origin, stick pin at (5.7, 0, 0).
static void Boom(FTerraMesh& M, FTerraMesh& D)
{
    const TArray<V2> Top = Curve({ V2(-0.15f, 0.15f), V2(0.60f, 0.46f), V2(1.60f, 1.00f), V2(2.30f, 1.24f), V2(2.95f, 1.21f), V2(4.10f, 0.77f), V2(5.20f, 0.31f), V2(5.84f, 0.13f) }, 3);
    const TArray<V2> Low = Curve({ V2(-0.15f, -0.15f), V2(0.60f, -0.02f), V2(1.60f, 0.40f), V2(2.30f, 0.60f), V2(2.95f, 0.57f), V2(4.10f, 0.22f), V2(5.20f, -0.09f), V2(5.84f, -0.13f) }, 3);
    BoxArm(M, Top, Low, 0.f, 0.200f);
    auto Crest = [&](float X) { for (int32 I = 0; I + 1 < Top.Num(); ++I) { if (X <= Top[I + 1].X) { return FMath::Lerp(Top[I].Y, Top[I + 1].Y, (X - Top[I].X) / (Top[I + 1].X - Top[I].X)); } } return Top.Last().Y; };
    for (float S : { -1.f, 1.f })
    {
        // Doublers welded on where the pins pass, with a bead all round.
        M.Mat = ETerraMat::Paint;
        const TArray<V2> Knee = { V2(1.86f, 0.74f), V2(2.10f, 0.67f), V2(2.62f, 0.66f), V2(2.86f, 0.76f), V2(2.80f, 0.98f), V2(2.52f, 1.10f), V2(2.18f, 1.10f), V2(1.90f, 0.96f) };
        Plate(M, Knee, S * 0.206f, 0.028f, 0.006f);
        const TArray<V2> Tip = { V2(5.05f, 0.08f), V2(5.45f, -0.07f), V2(5.86f, -0.10f), V2(5.86f, 0.10f), V2(5.45f, 0.18f), V2(5.05f, 0.24f) };
        Plate(M, Tip, S * 0.206f, 0.026f, 0.006f);
        for (const TArray<V2>* P : { &Knee, &Tip }) { for (int32 I = 0; I < P->Num(); ++I) { const V2 A = (*P)[I], B = (*P)[(I + 1) % P->Num()]; D.Mat = ETerraMat::Paint; D.Weld(V3(A.X, S * 0.204f, A.Y), V3(B.X, S * 0.204f, B.Y), 0.008f); } }
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.f, S * 0.12f, 0.f), V3(0.f, S * 0.214f, 0.f), 0.175f, 30, 0.012f);
        M.Cylinder(V3(5.7f, S * 0.17f, 0.f), V3(5.7f, S * 0.262f, 0.f), 0.150f, 28, 0.012f);
        M.Cylinder(V3(2.35f, S * 0.18f, 0.86f), V3(2.35f, S * 0.236f, 0.86f), 0.125f, 26, 0.012f);
        M.Pin(V3(2.35f, S * 0.314f, 0.86f), 0.085f, 0.044f);
        Name(M, TEXT("KOMATUDO 22"), V3(4.00f, S * 0.200f, 0.535f), S, 0.165f, -20.5f, 0.90f);
        // Lines to the bucket: steel pipes in clamps on the crest, hoses over the joints.
        for (float Y : { 0.085f, 0.135f })
        {
            M.Mat = ETerraMat::Steel;
            TArray<V3> Pipe;
            for (float X : { 0.62f, 1.10f, 1.60f, 2.00f, 2.35f, 2.62f }) { Pipe.Add(V3(X, S * Y, Crest(X) + 0.040f)); }
            for (float X : { 3.05f, 3.60f, 4.10f, 4.70f, 5.15f }) { Pipe.Add(V3(X, S * (Y + (X < 3.2f ? 0.03f : 0.f)), Crest(X) + 0.040f)); }
            M.Tube(Pipe, 0.016f, 8);
            D.Mat = ETerraMat::Rubber;
            D.Hose(V3(5.15f, S * Y, Crest(5.15f) + 0.04f), V3(5.42f, S * Y * 1.05f, 0.62f), V3(-0.10f, 0.f, 0.20f), 0.017f);
        }
        D.Mat = ETerraMat::Frame;
        for (float X : { 0.90f, 1.45f, 2.05f, 3.45f, 4.05f, 4.65f }) { D.Box(V3(X, S * 0.11f, Crest(X) + 0.040f), V3(0.028f, 0.060f, 0.034f), 0.006f); D.Bolts(V3(X, S * 0.17f, Crest(X) + 0.045f), 0.f, 1, 0.012f, S); }
        // Feed of the lift cylinder along the flank.
        D.Mat = ETerraMat::Steel;
        D.Tube({ V3(0.45f, S * 0.212f, 0.20f), V3(1.10f, S * 0.212f, 0.46f), V3(1.65f, S * 0.212f, 0.74f), V3(1.84f, S * 0.225f, 0.84f) }, 0.012f, 7);
        // Clevis of the stick cylinder.
        M.Mat = ETerraMat::Paint;
        Plate(M, { V2(2.48f, 1.20f), V2(3.14f, 1.12f), V2(3.00f, 1.36f), V2(2.92f, 1.45f), V2(2.80f, 1.47f), V2(2.70f, 1.40f) }, S * 0.108f, 0.034f, 0.008f);
    }
    M.Pin(V3(5.7f, 0.f, 0.f), 0.285f, 0.052f);
    M.Pin(V3(2.85f, 0.f, 1.36f), 0.145f, 0.042f);
    M.Mat = ETerraMat::Frame;
    M.Box(V3(2.98f, 0.255f, 0.66f), V3(0.045f, 0.060f, 0.035f), 0.008f);
    Lamp(M, V3(3.03f, 0.295f, 0.74f), 0.f, 0.065f);
}

static void Stick(FTerraMesh& M, FTerraMesh& D)
{
    const TArray<V2> Top = Curve({ V2(-0.72f, 0.31f), V2(-0.42f, 0.39f), V2(0.10f, 0.405f), V2(0.60f, 0.36f), V2(1.60f, 0.25f), V2(2.55f, 0.145f), V2(3.0f, 0.10f) }, 2);
    const TArray<V2> Low = Curve({ V2(-0.72f, 0.16f), V2(-0.36f, -0.08f), V2(0.02f, -0.20f), V2(0.45f, -0.215f), V2(1.60f, -0.16f), V2(2.55f, -0.115f), V2(3.0f, -0.10f) }, 2);
    BoxArm(M, Top, Low, 0.f, 0.155f);
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Paint;
        Plate(M, { V2(-0.34f, 0.04f), V2(-0.10f, -0.13f), V2(0.24f, -0.15f), V2(0.44f, 0.02f), V2(0.30f, 0.24f), V2(-0.18f, 0.26f) }, S * 0.160f, 0.024f, 0.006f);
        Plate(M, { V2(2.20f, -0.09f), V2(2.98f, -0.085f), V2(2.98f, 0.085f), V2(2.55f, 0.12f), V2(2.20f, 0.13f) }, S * 0.157f, 0.016f, 0.004f);
        Plate(M, { V2(0.10f, 0.38f), V2(0.74f, 0.32f), V2(0.56f, 0.55f), V2(0.44f, 0.59f), V2(0.32f, 0.55f) }, S * 0.090f, 0.030f, 0.008f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(-0.62f, S * 0.150f, 0.24f), V3(-0.62f, S * 0.185f, 0.24f), 0.095f, 22, 0.010f);
        M.Cylinder(V3(0.42f, S * 0.100f, 0.49f), V3(0.42f, S * 0.125f, 0.49f), 0.075f, 20, 0.008f);
        D.Mat = ETerraMat::Steel;
        D.Tube({ V3(-0.30f, S * 0.12f, 0.42f), V3(0.10f, S * 0.135f, 0.435f), V3(0.60f, S * 0.135f, 0.39f), V3(1.45f, S * 0.12f, 0.29f) }, 0.014f, 8);
        D.Mat = ETerraMat::Rubber;
        D.Hose(V3(-0.30f, S * 0.12f, 0.42f), V3(-0.62f, S * 0.11f, 0.44f), V3(0.f, 0.f, 0.10f), 0.016f);
        D.Hose(V3(1.45f, S * 0.12f, 0.29f), V3(1.50f, S * 0.085f, 0.44f), V3(0.12f, S * 0.04f, 0.06f), 0.014f);
        D.Mat = ETerraMat::Frame;
        for (float X : { 0.85f, 1.35f }) { D.Box(V3(X, S * 0.13f, 0.365f - 0.11f * (X - 0.6f)), V3(0.024f, 0.030f, 0.030f), 0.006f); }
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(1.55f, 2.80f, U), S * 0.168f, FMath::Lerp(-0.10f, 0.10f, T)); N = V3(0.f, S, 0.f); B = -0.35f + 0.55f * U - 0.3f * T; }, 28, 6, 0.012f);
    }
    M.Pin(V3(-0.62f, 0.f, 0.24f), 0.205f, 0.044f);
    M.Pin(V3(0.42f, 0.f, 0.49f), 0.145f, 0.038f);
    M.Pin(V3(2.42f, 0.f, 0.02f), 0.235f, 0.040f);
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(2.9f, -0.175f, 0.f), V3(2.9f, 0.175f, 0.f), 0.120f, 26, 0.010f);
}

// Bucket hinged at the origin; the inner shape is the one the soil works with (Machine::Shell).
static void Bucket(FTerraMesh& M, FTerraMesh& D)
{
    const TArray<V2> Section = { V2(1.32f, 0.12f), V2(1.20f, 0.30f), V2(0.92f, 0.50f), V2(0.58f, 0.57f), V2(0.25f, 0.50f), V2(0.03f, 0.28f), V2(-0.02f, -0.12f) };
    Shell(M, Section, 1.18f, 0.024f);
    // Wear bars over the heel, doubled corners.
    const TArray<V2> Heel = Curve({ V2(1.12f, 0.385f), V2(0.92f, 0.525f), V2(0.58f, 0.597f), V2(0.25f, 0.525f), V2(0.07f, 0.35f) }, 3);
    M.Mat = ETerraMat::Steel;
    for (float Y : { -0.46f, -0.23f, 0.f, 0.23f, 0.46f })
    {
        for (int32 I = 0; I + 1 < Heel.Num(); ++I)
        {
            const V2 A = Heel[I], B = Heel[I + 1], N = V2(B.Y - A.Y, A.X - B.X).GetSafeNormal() * 0.008f;
            const float K = FVector2f::DotProduct(N, (A + B) * 0.5f - V2(0.6f, 0.1f)) > 0.f ? 1.f : -1.f;
            M.Strut(V3(A.X + N.X * K, Y, A.Y + N.Y * K), V3(B.X + N.X * K, Y, B.Y + N.Y * K), V3(N.X * K, 0.f, N.Y * K), 0.034f, 0.012f, 0.004f);
        }
    }
    for (float S : { -1.f, 1.f }) { Plate(M, { V2(1.02f, 0.40f), V2(0.90f, 0.495f), V2(0.58f, 0.560f), V2(0.30f, 0.505f), V2(0.40f, 0.42f), V2(0.60f, 0.46f), V2(0.86f, 0.40f) }, S * 0.616f, 0.020f, 0.005f); }
    // Lip with adapters, points, shrouds between them and bolted side cutters.
    const float Pt = FMath::RadiansToDegrees(FMath::Atan2(-0.27f, 0.25f));
    {
        const FTerraMesh::FScope Sc(M, V3(1.30f, 0.f, 0.15f), FRotator3f(Pt, 0.f, 0.f)), Sd(D, V3(1.30f, 0.f, 0.15f), FRotator3f(Pt, 0.f, 0.f));
        M.Mat = ETerraMat::Steel;
        M.Box(V3::ZeroVector, V3(0.12f, 0.60f, 0.022f), 0.006f);
        M.Mat = ETerraMat::Frame;
        for (int32 I = 0; I < 4; ++I) { M.Prism({ V2(0.140f, -0.004f), V2(0.140f, 0.006f), V2(0.04f, 0.040f), V2(-0.05f, 0.040f), V2(-0.05f, -0.038f), V2(0.06f, -0.036f) }, -0.375f + 0.25f * float(I) - 0.060f, -0.375f + 0.25f * float(I) + 0.060f, 0.007f); }
        for (float S : { -1.f, 1.f })
        {
            M.Mat = ETerraMat::Steel;
            M.Prism({ V2(0.13f, 0.03f), V2(0.13f, -0.09f), V2(0.02f, -0.26f), V2(-0.16f, -0.30f), V2(-0.16f, 0.03f) }, S * 0.598f, S * 0.634f, 0.007f);
            D.Mat = ETerraMat::Steel;
            for (const V2& B : { V2(-0.08f, -0.03f), V2(-0.08f, -0.13f), V2(-0.08f, -0.23f) }) { D.Bolts(V3(B.X, S * 0.634f, B.Y), 0.f, 1, 0.017f, S); }
        }
    }
    for (int32 I = 0; I < 5; ++I) { Tooth(M, V3(1.48f, -0.50f + 0.25f * float(I), -0.03f), Pt, 1.06f); }
    // Hinge ears either side of the stick, tied by a torque tube over the top.
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Paint;
        Plate(M, { V2(0.08f, -0.09f), V2(-0.05f, -0.11f), V2(-0.11f, -0.04f), V2(-0.14f, 0.10f), V2(-0.215f, 0.30f), V2(-0.19f, 0.40f), V2(-0.10f, 0.44f), V2(0.02f, 0.40f), V2(0.30f, 0.56f), V2(0.24f, 0.46f), V2(0.05f, 0.26f), V2(0.03f, 0.05f) }, S * 0.235f, 0.036f, 0.010f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.f, S * 0.215f, 0.f), V3(0.f, S * 0.272f, 0.f), 0.092f, 22, 0.010f);
        M.Cylinder(V3(-0.12f, S * 0.215f, 0.33f), V3(-0.12f, S * 0.272f, 0.33f), 0.080f, 22, 0.010f);
        D.Mat = ETerraMat::Paint;
        D.Weld(V3(0.045f, S * 0.262f, 0.27f), V3(0.27f, S * 0.262f, 0.54f), 0.009f);
    }
    M.Pin(V3::ZeroVector, 0.295f, 0.046f);
    M.Pin(V3(-0.12f, 0.f, 0.33f), 0.290f, 0.040f);
    M.Mat = ETerraMat::Paint;
    M.Cylinder(V3(0.015f, -0.585f, -0.115f), V3(0.015f, -0.26f, -0.115f), 0.036f, 14);
    M.Cylinder(V3(0.015f, 0.26f, -0.115f), V3(0.015f, 0.585f, -0.115f), 0.036f, 14);
    for (float S : { -1.f, 1.f }) { M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(0.20f, 1.05f, U), S * 0.608f, 0.f); Q.Z = FMath::Lerp(0.05f, 0.44f, T); N = V3(0.f, S, 0.f); B = -0.30f + 0.55f * T; }, 24, 10, 0.014f); }
}
} // namespace Digger

void BuildExcavator(FTerraVehicleModel& V)
{
    using namespace Digger;
    V.Track = { true, 1.975f, 0.39f, 1.19f, 0.6f, 0.19f, 0.045f };
    V.Orbit = 11.f;
    V.ExhaustPart = EPart::Cab;
    V.Exhaust = V3(-1.58f, 0.62f, 2.82f);
    {
        FTerraMesh& M = V.Add(EPart::Chassis);
        Carbody(V, M, V.Detail());
    }
    {
        // Rotating house. Its frame origin is at ground level on the swing axis.
        FTerraMesh& M = V.Add(EPart::Cab);
        FTerraMesh& D = V.Detail();
        Body(M, D);
        Counterweight(M, D);
        Cabin(V, M, D);
        for (float Z : { 1.60f, 2.20f }) { V.Holds.Add({ EPart::Cab, V3(CabX + 0.04f, CabY - CabH - 0.10f, Z) }); }
        V.Steps = { { EPart::Chassis, V3(0.62f, -1.42f, 0.576f) }, { EPart::Cab, V3(0.72f, -1.40f, Deck - 0.036f) }, { EPart::Cab, V3(0.60f, CabY - 0.20f, Deck + 0.05f) } };
            V.Lamps.Add({ EPart::Boom, V3(3.13f, 0.295f, 0.74f), -30.f, 0.f, 0.5f });
    }
    { FTerraMesh& M = V.Add(EPart::Boom, 0, 2.2f); Boom(M, V.Detail()); }
    { FTerraMesh& M = V.Add(EPart::Stick, 0, 1.6f); Stick(M, V.Detail()); }
    { FTerraMesh& M = V.Add(EPart::Bucket, 0, 0.6f); Bucket(M, V.Detail()); }
    constexpr float Crank = 0.50f, Push = 0.46f;
    {
        // Rocker: one lever each side of the stick, joined at the far pin.
        FTerraMesh& M = V.Add(EPart::Stick, 1, 0.9f);
        for (float S : { -1.f, 1.f })
        {
            M.Mat = ETerraMat::Paint;
            Plate(M, { V2(-0.075f, -0.05f), V2(0.f, -0.085f), V2(0.25f, -0.055f), V2(Crank, -0.085f), V2(Crank + 0.075f, -0.05f), V2(Crank + 0.075f, 0.05f), V2(Crank, 0.085f), V2(0.25f, 0.055f), V2(0.f, 0.085f), V2(-0.075f, 0.05f) }, S * 0.190f, 0.036f, 0.010f);
        }
        M.Pin(V3(Crank, 0.f, 0.f), 0.225f, 0.040f);
    }
    {
        // Push link: cast H between the ears of the bucket.
        FTerraMesh& M = V.Add(EPart::Stick, 2, 0.7f);
        M.Mat = ETerraMat::Paint;
        for (float S : { -1.f, 1.f }) { Plate(M, { V2(-0.07f, -0.06f), V2(0.f, -0.08f), V2(0.23f, -0.055f), V2(Push, -0.08f), V2(Push + 0.07f, -0.05f), V2(Push + 0.07f, 0.05f), V2(Push, 0.08f), V2(0.23f, 0.055f), V2(0.f, 0.08f), V2(-0.07f, 0.06f) }, S * 0.125f, 0.050f, 0.014f); }
        M.Box(V3(0.25f, 0.f, 0.f), V3(0.075f, 0.115f, 0.035f), 0.014f);
        M.Cylinder(V3(Push, -0.200f, 0.f), V3(Push, 0.200f, 0.f), 0.072f, 20, 0.008f);
    }
    for (float S : { -1.f, 1.f }) { V.Rams.Add({ EPart::Cab, EPart::Boom, V3(0.80f, S * 0.314f, 1.20f), V3(2.35f, S * 0.314f, 0.86f), 0.066f, 1.35f }); }
    V.Rams.Add({ EPart::Boom, EPart::Stick, V3(2.85f, 0.f, 1.36f), V3(-0.62f, 0.f, 0.24f), 0.078f, 1.60f });
    FTerraRam Curl{ EPart::Stick, EPart::Bucket, V3(0.42f, 0.f, 0.49f), V3(-0.12f, 0.f, 0.33f), 0.064f, 1.20f };
    Curl.Rocker = V3(2.42f, 0.f, 0.02f); Curl.Crank = Crank; Curl.Push = Push; Curl.RamEnd = V2(Crank, 0.f); Curl.LinkPart = EPart::Stick;
    V.Rams.Add(Curl);
}
}
