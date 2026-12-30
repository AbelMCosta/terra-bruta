// Articulated wheel loader of the 19 t class: 3.3 m wheelbase, 3 m3 bucket on a Z-bar linkage.
#include "Vehicles/TerraVehicleParts.h"

using terra::EPart;

namespace TerraParts
{
namespace Shovel
{
constexpr float WheelR = 0.875f, WheelW = 0.60f, AxleX = 1.65f, AxleZ = 0.875f;
constexpr float HoodY = 0.66f;

// Mudguard round a wheel from angle A0 to A1 (degrees, 0 = ahead, 90 = above), with a rolled outer edge.
static void Mudguard(FTerraMesh& M, FTerraMesh& D, float X, float S, float A0, float A1, float Yi, float Yo)
{
    constexpr int32 Cols = 6, Steps = 16;
    const float R = WheelR + 0.11f;
    TArray<V3> G;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float A = FMath::DegreesToRadians(FMath::Lerp(A0, A1, float(I) / Steps)), C = FMath::Cos(A), Sn = FMath::Sin(A);
        for (const V2& Q : { V2(Yi, 0.f), V2(FMath::Lerp(Yi, Yo, 0.5f), 0.012f), V2(Yo - 0.05f, 0.f), V2(Yo - 0.012f, -0.018f), V2(Yo, -0.050f), V2(Yo, -0.105f) }) { G.Add(V3(X + C * (R + Q.Y), S * Q.X, AxleZ + Sn * (R + Q.Y))); }
    }
    M.Mat = ETerraMat::Paint;
    M.Sheet(G, Cols, 0.016f);
    M.Mat = ETerraMat::Frame;
    for (float T : { 0.25f, 0.75f })
    {
        const float A = FMath::DegreesToRadians(FMath::Lerp(A0, A1, T));
        M.Strut(V3(X + FMath::Cos(A) * (R - 0.02f), S * Yi, AxleZ + FMath::Sin(A) * (R - 0.02f)), V3(X + FMath::Cos(A) * (R - 0.02f), S * (Yo - 0.08f), AxleZ + FMath::Sin(A) * (R - 0.02f)), V3(FMath::Cos(A), 0.f, FMath::Sin(A)), 0.022f, 0.012f, 0.004f);
    }
    M.Mud([&](float U, float T, V3& Q, V3& N, float& B)
    {
        const float A = FMath::DegreesToRadians(FMath::Lerp(A0, A1, U));
        N = V3(FMath::Cos(A), 0.f, FMath::Sin(A)); Q = V3(X, 0.f, AxleZ) + N * (R + 0.012f) + V3(0.f, S * FMath::Lerp(Yi + 0.03f, Yo - 0.08f, T), 0.f); B = -0.20f - 0.35f * T + 0.35f * FMath::Abs(FMath::Cos(A));
    }, 30, 8, 0.012f);
}

static void Rear(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    // Frame rails, oscillating axle, hinge forks.
    M.Mat = ETerraMat::Frame;
    for (float S : { -1.f, 1.f }) { M.Prism({ V2(-3.10f, 0.86f), V2(-0.90f, 0.70f), V2(-0.28f, 0.52f), V2(-0.28f, 1.48f), V2(-0.90f, 1.40f), V2(-3.10f, 1.22f) }, S * 0.40f - 0.035f, S * 0.40f + 0.035f, 0.010f); }
    M.Box(V3(-0.32f, 0.f, 1.00f), V3(0.045f, 0.42f, 0.46f), 0.012f);
    Axle(M, -AxleX, AxleZ, 0.80f, 0.15f);
    M.Tube({ V3(-1.45f, 0.f, AxleZ), V3(-0.05f, 0.f, 0.90f) }, 0.055f, 14);
    for (float Z : { 0.60f, 1.42f })
    {
        M.Prism({ V2(-0.36f, Z - 0.05f), V2(0.07f, Z - 0.045f), V2(0.07f, Z + 0.045f), V2(-0.36f, Z + 0.05f) }, -0.19f, 0.19f, 0.018f);
        M.Cylinder(V3(0.f, 0.f, Z - 0.08f), V3(0.f, 0.f, Z + 0.08f), 0.125f, 26);
    }
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(0.f, 0.f, 0.48f), V3(0.f, 0.f, 1.54f), 0.055f, 18);
    // Hood falling to the rear, one shell from edge to edge.
    M.Mat = ETerraMat::Paint;
    const V3 Rows[] = { V3(-1.16f, 2.24f, 1.22f), V3(-1.70f, 2.21f, 1.22f), V3(-2.30f, 2.13f, 1.22f), V3(-2.82f, 2.02f, 1.22f), V3(-3.06f, 1.93f, 1.22f) };
    auto Crest = [&](float X) { for (int32 I = 0; I < 4; ++I) { if (X >= Rows[I + 1].X || I == 3) { return FMath::Lerp(Rows[I].Y, Rows[I + 1].Y, (Rows[I].X - X) / (Rows[I].X - Rows[I + 1].X)); } } return 1.93f; };
    TArray<V3> G;
    for (const V3& R : Rows)
    {
        const V2 Half[] = { V2(HoodY, R.Z), V2(HoodY, R.Y - 0.18f), V2(HoodY - 0.025f, R.Y - 0.09f), V2(HoodY - 0.10f, R.Y - 0.02f), V2(HoodY * 0.5f, R.Y + 0.010f), V2(0.f, R.Y + 0.018f) };
        for (const V2& Q : Half) { G.Add(V3(R.X, -Q.X, Q.Y)); }
        for (int32 I = 4; I >= 0; --I) { G.Add(V3(R.X, Half[I].X, Half[I].Y)); }
    }
    M.Skin(G, 11, V3(-2.1f, 0.f, 1.5f));
    TArray<V3> Tail;
    for (int32 I = 0; I < 11; ++I) { Tail.Add(G[44 + I]); }
    M.Slab(Tail, V3(-1.f, 0.f, 0.f), 0.03f, 0.004f);
    // Big radiator grille with its frame, tail lamps beside it.
    M.Slab({ V3(-3.085f, -0.60f, 1.24f), V3(-3.085f, 0.60f, 1.24f), V3(-3.085f, 0.56f, 1.86f), V3(-3.085f, -0.56f, 1.86f) }, V3(-1.f, 0.f, 0.f), 0.03f, 0.014f);
    for (float S : { -1.f, 1.f }) { Louvres(M, D, V3(-3.092f, S * 0.03f, 1.30f), V3(-3.092f, S * 0.53f, 1.30f), V3(-3.092f, S * 0.50f, 1.81f), V3(-3.092f, S * 0.03f, 1.81f), V3(-1.f, 0.f, 0.f), 9); }
    // Counterweight wrapping round the rear end.
    TArray<V2> Plan = { V2(-2.72f, -1.20f), V2(-3.02f, -1.20f), V2(-3.18f, -1.15f), V2(-3.29f, -1.03f), V2(-3.36f, -0.80f), V2(-3.40f, -0.40f), V2(-3.41f, 0.f) };
    for (int32 I = 5; I >= 0; --I) { Plan.Add(V2(Plan[I].X, -Plan[I].Y)); }
    TArray<V3> C;
    for (const V2& R : { V2(0.20f, 0.66f), V2(0.06f, 0.70f), V2(0.f, 0.80f), V2(0.f, 1.12f), V2(0.025f, 1.20f), V2(0.09f, 1.25f) }) { for (const V2& P : Plan) { C.Add(V3(-2.72f + (P.X + 2.72f) * (1.f - R.X / 0.69f), P.Y * (1.f - R.X / 1.2f), R.Y)); } }
    M.Mat = ETerraMat::Paint;
    M.Skin(C, Plan.Num(), V3(-2.9f, 0.f, 0.95f));
    TArray<V3> Lid, Under;
    for (int32 I = 0; I < Plan.Num(); ++I) { Lid.Add(C[5 * Plan.Num() + I]); Under.Add(C[I]); }
    M.Slab(Lid, V3(0.f, 0.f, 1.f), 0.03f, 0.003f);
    M.Slab(Under, V3(0.f, 0.f, -1.f), 0.03f, 0.003f);
    M.Slab({ V3(-2.722f, -1.17f, 0.72f), V3(-2.722f, 1.17f, 0.72f), V3(-2.722f, 1.17f, 1.23f), V3(-2.722f, -1.17f, 1.23f) }, V3(1.f, 0.f, 0.f), 0.03f, 0.006f);
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-3.42f, 0.f, 0.75f), V3(0.045f, 0.10f, 0.10f), 0.014f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(-3.45f, 0.f, 0.58f), V3(-3.45f, 0.f, 0.92f), 0.022f, 12);
    // Stack, air cleaner bowl, lid seam and grab rails on the hood.
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(-1.62f, 0.35f, Crest(-1.62f) - 0.03f), V3(-1.62f, 0.35f, Crest(-1.62f) + 0.04f), 0.11f, 20, 0.012f);
    Exhaust(M, V3(-1.62f, 0.35f, Crest(-1.62f)), 0.70f);
    M.Mat = ETerraMat::Interior;
    M.Cylinder(V3(-1.62f, -0.32f, Crest(-1.62f) - 0.02f), V3(-1.62f, -0.32f, Crest(-1.62f) + 0.13f), 0.06f, 16);
    M.Cylinder(V3(-1.62f, -0.32f, Crest(-1.62f) + 0.13f), V3(-1.62f, -0.32f, Crest(-1.62f) + 0.30f), 0.125f, 22, 0.035f);
    D.Mat = ETerraMat::Frame;
    D.Tube({ V3(-2.42f, -HoodY + 0.02f, Crest(-2.42f) - 0.10f), V3(-2.42f, -0.35f, Crest(-2.42f) + 0.008f), V3(-2.42f, 0.35f, Crest(-2.42f) + 0.008f), V3(-2.42f, HoodY - 0.02f, Crest(-2.42f) - 0.10f) }, 0.006f, 5);
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        const float Y = S * (HoodY + 0.014f);
        // Engine doors with louvres.
        for (const V2& X : { V2(-1.80f, -1.22f), V2(-2.42f, -1.83f), V2(-3.00f, -2.45f) })
        {
            M.Mat = ETerraMat::Paint;
            M.Slab({ V3(X.X, Y, 1.27f), V3(X.Y, Y, 1.27f), V3(X.Y, Y, Crest(X.Y) - 0.21f), V3(X.X, Y, Crest(X.X) - 0.21f) }, Off, 0.02f, 0.012f);
            if (X.X > -2.9f) { Louvres(M, D, V3(X.X + 0.07f, Y + S * 0.006f, 1.62f), V3(X.Y - 0.07f, Y + S * 0.006f, 1.62f), V3(X.Y - 0.07f, Y + S * 0.006f, Crest(X.Y) - 0.27f), V3(X.X + 0.07f, Y + S * 0.006f, Crest(X.X) - 0.27f), Off, 6); }
            D.Mat = ETerraMat::Frame;
            D.Box(V3(X.X + 0.07f, Y + S * 0.010f, 1.45f), V3(0.040f, 0.010f, 0.025f), 0.006f);
        }
        Rail(M, { V3(-1.30f, S * 0.50f, Crest(-1.3f) - 0.02f), V3(-1.30f, S * 0.50f, Crest(-1.3f) + 0.17f), V3(-2.75f, S * 0.50f, Crest(-2.75f) + 0.17f), V3(-2.75f, S * 0.50f, Crest(-2.75f) - 0.02f) }, 0.015f);
        M.Mat = ETerraMat::Frame;
        {
            const FTerraMesh::FScope Sc(M, V3(-3.315f, S * 0.93f, 0.99f), FRotator3f(0.f, -S * 27.f, 0.f));
            M.Box(V3::ZeroVector, V3(0.020f, 0.15f, 0.080f), 0.014f);
            TailLamp(M, V3(-0.018f, 0.f, 0.f));
        }
        Mudguard(M, D, -AxleX, S, 28.f, 150.f, 0.67f, 1.40f);
        M.Mat = ETerraMat::Rubber;
        M.Box(V3(-AxleX - 0.90f, S * 1.05f, 1.12f), V3(0.008f, 0.30f, 0.24f), 0.003f);
        // Platform with tread, way up with three steps, tall rails.
        M.Mat = ETerraMat::Paint;
        M.Prism({ V2(-0.80f, 1.12f), V2(-0.10f, 1.12f), V2(-0.02f, 1.20f), V2(-0.02f, 1.49f), V2(-0.80f, 1.49f) }, S * 0.52f, S * 1.16f, 0.025f);
        M.Mat = ETerraMat::Frame;
        M.Box(V3(-0.40f, S * 0.99f, 1.503f), V3(0.44f, 0.24f, 0.014f), 0.005f);
        for (int32 I = 0; I < 10; ++I) { D.Mat = ETerraMat::Frame; D.Box(V3(-0.79f + 0.087f * float(I), S * 0.99f, 1.520f), V3(0.011f, 0.21f, 0.004f), 0.001f); }
        for (float X : { -0.62f, -0.18f }) { M.Strut(V3(X, S * 1.31f, 0.46f), V3(X, S * 1.20f, 1.50f), Off, 0.026f, 0.012f, 0.004f); }
        for (float Z : { 0.50f, 0.83f, 1.16f }) { M.Box(V3(-0.40f, S * (1.29f - 0.105f * (Z - 0.46f)), Z), V3(0.22f, 0.065f, 0.014f), 0.005f); }
        Rail(M, { V3(-0.68f, S * 1.20f, 1.50f), V3(-0.68f, S * 1.20f, 2.36f), V3(-0.76f, S * 1.16f, 2.44f), V3(-0.98f, S * 0.95f, 2.44f) }, 0.017f);
        Rail(M, { V3(-0.10f, S * 1.20f, 1.50f), V3(-0.10f, S * 1.20f, 2.30f), V3(-0.04f, S * 1.14f, 2.38f), V3(0.02f, S * 0.90f, 2.38f) }, 0.017f);
        // Steering cylinder anchors and lines across the hinge.
        M.Mat = ETerraMat::Frame;
        M.Pin(V3(-0.80f, S * 0.52f, 0.84f), 0.075f, 0.028f);
        D.Mat = ETerraMat::Rubber;
        for (float K : { 0.f, 0.06f }) { D.Hose(V3(-0.28f, S * (0.16f + K), 1.20f), V3(0.42f, S * (0.18f + K), 1.26f), V3(0.f, S * 0.08f, 0.20f), 0.016f); }
    }
    FWideCab Cab;
    Cab.Rear = -1.13f; Cab.Front = 0.30f; Cab.Half = 0.83f; Cab.Floor = 1.50f; Cab.Waist = 2.02f; Cab.Top = 3.28f; Cab.Screen = 2.16f; Cab.Guard = 1.60f; Cab.Hips = V3(-0.45f, 0.f, 2.05f);
    for (float Z : { 1.66f, 1.94f, 2.22f }) { for (float X : { -0.68f, -0.10f }) { V.Holds.Add({ EPart::Chassis, V3(X, -1.20f, Z) }); } } // rails either side of the ladder
    for (const V3& Q : WideCab(V, M, D, Cab)) { V.Holds.Add({ EPart::Chassis, Q }); }
    for (const V3& Q : { V3(-0.40f, -1.286f, 0.514f), V3(-0.40f, -1.251f, 0.844f), V3(-0.40f, -1.217f, 1.174f), V3(-0.40f, -0.99f, 1.524f), V3(-0.40f, -0.60f, Cab.Mat()) }) { V.Steps.Add({ EPart::Chassis, Q }); }
    FCockpit P;
    P.Hips = Cab.Hips; P.Floor = Cab.Mat(); P.Front = Cab.Reach();
    P.Right = { { ETerraGive::Tool0, V3(0.f, 1.f, 0.f), -14.f }, { ETerraGive::Tool1, V3(-1.f, 0.f, 0.f), -12.f }, { ETerraGive::Tool2, V3(0.f, 0.f, 1.f), 16.f } }; // turning the grip tips the trailer
    P.bGauges = false; P.bTablet = true; P.Room = [&](float Z) { return Cab.Room(Z); };
    P.Tablet = V3(0.60f, 0.47f, 0.40f); P.TabletRoll = 9.f; P.Mount = V3(0.65f, 0.55f, 0.13f); // beside the bucket, on a stalk from the sill
    V.ViewBack = 0.12f; V.ViewUp = 0.10f; V.ViewWide = 20.f; V.ViewPitch = -27.f;
    Cockpit(V, M, D, P);
    V.Edge = V3(1.25f, 0.f, -0.25f);
    for (float S : { -1.f, 1.f }) { Name(M, TEXT("J\u00C1CABE 45"), V3(-0.39f, S * 0.846f, 1.84f), S, 0.066f, 0.f, 0.27f); } // between the hand rails
    for (float Y : { -0.40f, 0.40f }) { V.Lamps.Add({ EPart::Chassis, V3(0.24f, Y, 3.44f), -9.f }); }
}

// Front frame with the loader tower; space of the hinge.
static void Tower(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Frame;
    Axle(M, AxleX, AxleZ, 0.80f, 0.15f);
    for (float Z : { 0.74f, 1.28f }) { M.Box(V3(0.26f, 0.f, Z), V3(0.32f, 0.17f, 0.040f), 0.014f); }
    M.Mat = ETerraMat::Paint;
    M.Box(V3(0.72f, 0.f, 1.52f), V3(0.13f, 0.36f, 0.30f), 0.03f);
    M.Box(V3(1.20f, 0.f, 1.12f), V3(0.42f, 0.36f, 0.05f), 0.02f);
    M.Box(V3(1.80f, 0.f, 0.96f), V3(0.05f, 0.36f, 0.16f), 0.02f);
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        M.Mat = ETerraMat::Paint;
        for (float E : { -0.115f, 0.115f })
        {
            Plate(M, { V2(0.38f, 0.56f), V2(1.86f, 0.62f), V2(1.92f, 0.70f), V2(1.92f, 1.00f), V2(1.84f, 1.10f), V2(1.26f, 1.30f), V2(1.08f, 1.60f), V2(0.98f, 2.16f), V2(0.90f, 2.29f), V2(0.76f, 2.34f), V2(0.62f, 2.29f), V2(0.54f, 2.16f), V2(0.40f, 1.45f) }, S * 0.42f + E, 0.040f, 0.012f);
        }
        M.Weld(V3(0.42f, S * 0.558f, 0.60f), V3(1.84f, S * 0.558f, 0.66f), 0.009f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.75f, S * 0.55f, 2.15f), V3(0.75f, S * 0.572f, 2.15f), 0.115f, 24, 0.008f);
        M.Pin(V3(0.75f, S * 0.42f, 2.15f), 0.175f, 0.052f);
        M.Pin(V3(0.62f, S * 0.42f, 1.02f), 0.165f, 0.044f);
        M.Pin(V3(0.58f, S * 0.52f, 0.84f), 0.075f, 0.028f);
        M.Mat = ETerraMat::Paint;
        // On the tower, not on the arms: those sink behind the mudguards.
        Name(M, TEXT("J\u00C1CABE"), V3(0.74f, S * 0.562f, 1.845f), S, 0.078f, 0.f, 0.225f);
        Name(M, TEXT("45"), V3(0.74f, S * 0.562f, 1.725f), S, 0.078f, 0.f, 0.225f);
        M.Mat = ETerraMat::Paint;
        // Eye plates of the tilt cylinder on the tower.
        Plate(M, { V2(0.46f, 1.78f), V2(0.84f, 1.78f), V2(0.76f, 2.06f), V2(0.68f, 2.15f), V2(0.56f, 2.15f), V2(0.48f, 2.06f) }, S * 0.115f, 0.040f, 0.010f);
        Mudguard(M, D, AxleX, S, 60.f, 158.f, 0.67f, 1.40f);
        // Head lamps on stalks, clear of the arms.
        M.Mat = ETerraMat::Frame;
        M.Tube({ V3(0.98f, S * 0.96f, 1.68f), V3(0.98f, S * 0.96f, 2.02f), V3(1.03f, S * 1.00f, 2.09f) }, 0.022f, 8);
        M.Box(V3(1.05f, S * 1.02f, 2.13f), V3(0.045f, 0.135f, 0.075f), 0.02f);
        Lamp(M, V3(1.10f, S * 0.96f, 2.13f), 0.f, 0.055f, false);
        Lamp(M, V3(1.10f, S * 1.08f, 2.13f), 0.f, 0.055f, false);
        V.Lamps.Add({ EPart::RearFrame, V3(1.16f, S * 1.02f, 2.13f), -4.f, 0.f, 0.8f, 42.f });
        D.Mat = ETerraMat::Rubber;
        D.Hose(V3(0.50f, S * 0.22f, 1.70f), V3(0.80f, S * 0.30f, 2.22f), V3(-0.16f, 0.f, 0.10f), 0.016f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(0.55f, 1.85f, U), S * 0.556f, FMath::Lerp(0.66f, 0.98f, T)); N = Off; B = 0.15f - 0.7f * T; }, 30, 8, 0.016f);
    }
    M.Pin(V3(0.62f, 0.f, 2.05f), 0.155f, 0.044f);
}

constexpr float BarX = 1.62f, BarZ = 0.42f, Crank = 0.85f, Push = 0.85f, Upper = 0.62f;

static void Arms(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        const float Y = S * 0.42f;
        BoxArm(M, { V2(-0.13f, 0.10f), V2(0.05f, 0.14f), V2(0.55f, 0.20f), V2(1.10f, 0.25f), V2(1.55f, 0.24f), V2(2.00f, 0.15f), V2(2.40f, 0.08f), V2(2.70f, 0.075f), V2(2.86f, 0.09f) },
               { V2(-0.13f, -0.11f), V2(0.05f, -0.15f), V2(0.55f, -0.17f), V2(1.10f, -0.20f), V2(1.55f, -0.24f), V2(2.00f, -0.24f), V2(2.40f, -0.17f), V2(2.70f, -0.10f), V2(2.86f, -0.09f) }, Y, 0.066f);
        M.Mat = ETerraMat::Paint;
        Plate(M, { V2(1.14f, -0.22f), V2(1.56f, -0.24f), V2(1.48f, -0.03f), V2(1.35f, 0.02f), V2(1.22f, -0.03f) }, Y + S * 0.069f, 0.022f, 0.006f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.f, S * 0.345f, 0.f), V3(0.f, S * 0.495f, 0.f), 0.135f, 26, 0.012f);
        M.Cylinder(V3(2.77f, S * 0.335f, 0.f), V3(2.77f, S * 0.505f, 0.f), 0.115f, 26, 0.012f);
        M.Pin(V3(2.77f, Y, 0.f), 0.135f, 0.048f);
        M.Pin(V3(1.35f, Y, -0.13f), 0.110f, 0.042f);
        D.Mat = ETerraMat::Rubber;
        D.Hose(V3(0.10f, S * 0.335f, 0.10f), V3(1.20f, S * 0.335f, 0.10f), V3(0.f, 0.f, -0.10f), 0.015f);
        // Lugs of the rocker, reaching up and forward from the cross tube.
        M.Mat = ETerraMat::Paint;
        Plate(M, { V2(1.14f, 0.02f), V2(1.32f, -0.12f), V2(1.42f, 0.02f), V2(1.72f, 0.36f), V2(1.72f, 0.47f), V2(1.64f, 0.53f), V2(1.53f, 0.50f), V2(1.20f, 0.18f) }, S * 0.155f, 0.045f, 0.012f);
        M.Weld(V3(1.27f, S * 0.36f, 0.155f), V3(1.29f, S * 0.355f, -0.115f), 0.010f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(1.70f, 2.74f, U), S * 0.489f, 0.f); Q.Z = FMath::Lerp(-0.20f + 0.10f * U, 0.08f, T); N = V3(0.f, S, 0.f); B = -0.30f + 0.45f * U - 0.35f * T; }, 26, 6, 0.012f);
    }
    M.Mat = ETerraMat::Paint;
    M.Cylinder(V3(1.27f, -0.37f, 0.02f), V3(1.27f, 0.37f, 0.02f), 0.135f, 28, 0.010f);
    M.Pin(V3(BarX, 0.f, BarZ), 0.195f, 0.050f);
}

// Bucket hinged at the origin; the inner shape is the one the soil works with (Machine::Shell).
static void Bucket(FTerraMesh& M, FTerraMesh& D)
{
    Shell(M, { V2(1.25f, -0.25f), V2(0.30f, -0.28f), V2(0.02f, -0.18f), V2(-0.12f, 0.05f), V2(-0.14f, 0.32f), V2(-0.02f, 0.62f), V2(0.12f, 0.80f) }, 2.72f, 0.022f);
    M.Mat = ETerraMat::Steel;
    M.Prism({ V2(1.30f, -0.252f), V2(1.16f, -0.232f), V2(1.02f, -0.236f), V2(1.02f, -0.272f), V2(1.20f, -0.272f) }, -1.375f, 1.375f, 0.004f); // cutting edge
    for (int32 I = 0; I < 8; ++I)
    {
        const float Y = -1.26f + 0.36f * float(I);
        Tooth(M, V3(1.46f, Y, -0.250f), -4.f, 0.92f);
        if (I == 7) { break; }
        M.Mat = ETerraMat::Steel;
        M.Box(V3(1.27f, Y + 0.18f, -0.252f), V3(0.045f, 0.115f, 0.014f), 0.005f);
        D.Mat = ETerraMat::Steel;
        for (float E : { 0.12f, 0.24f }) { D.Cylinder(V3(1.25f, Y + E, -0.240f), V3(1.25f, Y + E, -0.230f), 0.014f, 10, 0.002f); }
    }
    // Wear bars under the floor and round the heel, side plates doubled at the corner.
    M.Mat = ETerraMat::Steel;
    for (float Y : { -1.10f, -0.66f, -0.22f, 0.22f, 0.66f, 1.10f })
    {
        const V2 Q[] = { V2(1.00f, -0.283f), V2(0.32f, -0.305f), V2(0.14f, -0.262f), V2(0.00f, -0.200f), V2(-0.095f, -0.07f), V2(-0.148f, 0.06f) };
        for (int32 I = 0; I + 1 < UE_ARRAY_COUNT(Q); ++I) { const V2 T = Q[I + 1] - Q[I]; M.Strut(V3(Q[I].X, Y, Q[I].Y), V3(Q[I + 1].X, Y, Q[I + 1].Y), V3(T.Y, 0.f, -T.X), 0.045f, 0.012f, 0.004f); }
    }
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Steel;
        Plate(M, { V2(1.20f, -0.245f), V2(0.26f, -0.27f), V2(0.05f, -0.18f), V2(0.20f, -0.10f), V2(0.90f, -0.12f) }, S * 1.383f, 0.018f, 0.005f);
        D.Mat = ETerraMat::Steel;
        for (float X : { 0.30f, 0.55f, 0.80f }) { D.Bolts(V3(X, S * 1.392f, -0.185f), 0.f, 1, 0.017f, S); }
        // Hinge ears, boxed to the back.
        M.Mat = ETerraMat::Paint;
        for (float E : { -0.105f, 0.105f }) { Plate(M, { V2(0.06f, -0.20f), V2(-0.03f, -0.13f), V2(-0.10f, -0.05f), V2(-0.10f, 0.05f), V2(-0.05f, 0.11f), V2(-0.17f, 0.30f), V2(-0.10f, 0.36f), V2(-0.02f, 0.10f), V2(0.10f, -0.08f) }, S * 0.42f + E, 0.032f, 0.008f); }
        Plate(M, { V2(-0.13f, 0.14f), V2(-0.27f, 0.40f), V2(-0.28f, 0.50f), V2(-0.23f, 0.57f), V2(-0.14f, 0.59f), V2(-0.03f, 0.60f), V2(-0.12f, 0.36f) }, S * 0.090f, 0.034f, 0.008f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(0.05f, 1.02f, U), S * 1.378f, FMath::Lerp(-0.22f, 0.40f - 0.55f * U, T)); N = V3(0.f, S, 0.f); B = 0.10f - 0.8f * T; }, 28, 10, 0.014f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(-0.165f, S * FMath::Lerp(0.60f, 1.34f, U), FMath::Lerp(0.06f, 0.36f, T)); N = V3(-1.f, 0.f, 0.f); B = -0.15f - 0.4f * T; }, 20, 8, 0.012f);
    }
    M.Pin(V3(-0.20f, 0.f, 0.48f), 0.125f, 0.040f);
    // Stiffener along the back, rolled top lip and spill guard.
    M.Mat = ETerraMat::Paint;
    for (float S : { -1.f, 1.f }) { M.Prism({ V2(-0.145f, 0.42f), V2(-0.21f, 0.47f), V2(-0.17f, 0.58f), V2(-0.055f, 0.61f) }, S * 0.12f, S * 1.34f, 0.010f); }
    M.Tube({ V3(0.12f, -1.36f, 0.80f), V3(0.12f, 1.36f, 0.80f) }, 0.032f, 12);
    for (int32 I = 0; I < 11; ++I) { const float Y = -0.85f + 0.17f * float(I); M.Strut(V3(0.13f, Y, 0.81f), V3(0.23f, Y, 0.99f), V3(0.f, 1.f, 0.f), 0.022f, 0.008f, 0.003f); }
    M.Tube({ V3(0.12f, -1.05f, 0.81f), V3(0.23f, -0.86f, 0.99f), V3(0.23f, 0.86f, 0.99f), V3(0.12f, 1.05f, 0.81f) }, 0.018f, 8);
}
} // namespace Shovel

void BuildLoader(FTerraVehicleModel& V)
{
    using namespace Shovel;
    V.Orbit = 10.f;
    V.Exhaust = V3(-1.70f, 0.35f, 2.92f);
    { FTerraMesh& M = V.Add(EPart::Chassis); Rear(V, M, V.Detail()); }
    for (int32 I = 0; I < 4; ++I) { FTerraMesh& M = V.Add(EPart::Wheel, I, WheelR); EarthWheel(M, V.Detail(), WheelR, WheelW, (I & 1) ? 1.f : -1.f, 0.10f); }
    { FTerraMesh& M = V.Add(EPart::RearFrame); Tower(V, M, V.Detail()); }
    { FTerraMesh& M = V.Add(EPart::Arm, 0, 1.4f); Arms(M, V.Detail()); }
    { FTerraMesh& M = V.Add(EPart::Bucket, 0, 0.4f); Bucket(M, V.Detail()); }
    {
        // Rocker: heavy forked casting; tilt cylinder at the top, push link at the bottom.
        FTerraMesh& M = V.Add(EPart::Arm, 1, 1.2f);
        M.Mat = ETerraMat::Paint;
        for (float S : { -1.f, 1.f })
        {
            Plate(M, { V2(-Upper - 0.08f, -0.05f), V2(-Upper, -0.09f), V2(-0.18f, -0.13f), V2(0.f, -0.16f), V2(0.18f, -0.13f), V2(Crank, -0.085f), V2(Crank + 0.075f, -0.05f), V2(Crank + 0.075f, 0.05f), V2(Crank, 0.085f), V2(0.18f, 0.13f), V2(0.f, 0.16f), V2(-0.18f, 0.13f), V2(-Upper, 0.09f), V2(-Upper - 0.08f, 0.05f) }, S * 0.090f, 0.045f, 0.014f);
        }
        M.Box(V3(0.36f, 0.f, 0.f), V3(0.20f, 0.075f, 0.075f), 0.02f);
        M.Box(V3(-0.27f, 0.f, 0.f), V3(0.12f, 0.075f, 0.075f), 0.02f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.f, -0.125f, 0.f), V3(0.f, 0.125f, 0.f), 0.105f, 24, 0.010f);
        M.Pin(V3(Crank, 0.f, 0.f), 0.130f, 0.042f);
        M.Pin(V3(-Upper, 0.f, 0.f), 0.130f, 0.042f);
    }
    {
        FTerraMesh& M = V.Add(EPart::Arm, 2, 0.7f);
        M.Mat = ETerraMat::Paint;
        Plate(M, { V2(-0.075f, -0.045f), V2(0.f, -0.085f), V2(0.12f, -0.055f), V2(Push - 0.12f, -0.055f), V2(Push, -0.085f), V2(Push + 0.075f, -0.045f), V2(Push + 0.075f, 0.045f), V2(Push, 0.085f), V2(Push - 0.12f, 0.055f), V2(0.12f, 0.055f), V2(0.f, 0.085f), V2(-0.075f, 0.045f) }, 0.f, 0.090f, 0.016f);
    }
    for (float S : { -1.f, 1.f })
    {
        V.Rams.Add({ EPart::RearFrame, EPart::Arm, V3(0.62f, S * 0.42f, 1.02f), V3(1.35f, S * 0.42f, -0.13f), 0.070f, 0.95f });
        V.Rams.Add({ EPart::Chassis, EPart::RearFrame, V3(-0.80f, S * 0.52f, 0.84f), V3(0.58f, S * 0.52f, 0.84f), 0.045f, 0.72f });
    }
    FTerraRam Tilt{ EPart::Arm, EPart::Bucket, V3(0.62f, 0.f, 2.05f), V3(-0.20f, 0.f, 0.48f), 0.078f, 0.95f };
    Tilt.Rocker = V3(BarX, 0.f, BarZ); Tilt.Crank = Crank; Tilt.Push = Push; Tilt.Bend = -1.f; Tilt.RamEnd = V2(-Upper, 0.f); Tilt.LinkPart = EPart::Arm;
    Tilt.bBase = true; Tilt.Base = EPart::RearFrame;
    V.Rams.Add(Tilt);
}
}
