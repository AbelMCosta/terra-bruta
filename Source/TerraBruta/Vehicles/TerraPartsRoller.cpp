// Single drum roller of the 12 t class: 2.1 m smooth drum in a heavy yoke, articulated, two wide driven tyres.
#include "Vehicles/TerraVehicleParts.h"

using terra::EPart;

namespace TerraParts
{
namespace Drummer
{
constexpr float WheelR = 0.75f, WheelW = 0.55f, AxleX = -1.45f, HoodY = 0.60f;
constexpr float DrumX = 1.50f, DrumR = 0.75f;

static void Rear(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Frame;
    for (float S : { -1.f, 1.f }) { M.Prism({ V2(-2.55f, 0.64f), V2(-0.60f, 0.56f), V2(-0.16f, 0.46f), V2(-0.16f, 1.08f), V2(-0.60f, 1.06f), V2(-2.55f, 1.04f) }, S * 0.36f - 0.035f, S * 0.36f + 0.035f, 0.010f); }
    M.Box(V3(-0.19f, 0.f, 0.77f), V3(0.040f, 0.39f, 0.30f), 0.012f);
    Axle(M, AxleX, WheelR, 0.60f, 0.125f);
    for (float Z : { 0.52f, 1.01f })
    {
        M.Prism({ V2(-0.22f, Z - 0.045f), V2(0.12f, Z - 0.040f), V2(0.12f, Z + 0.040f), V2(-0.22f, Z + 0.045f) }, -0.17f, 0.17f, 0.016f);
        M.Cylinder(V3(0.f, 0.f, Z - 0.065f), V3(0.f, 0.f, Z + 0.065f), 0.115f, 24);
    }
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(0.f, 0.f, 0.42f), V3(0.f, 0.f, 1.12f), 0.050f, 18);
    // One piece hood, high behind the cab and falling away to the rear; tilts for service.
    const V3 Rows[] = { V3(-1.13f, 1.93f, 1.06f), V3(-1.55f, 1.89f, 1.06f), V3(-2.05f, 1.78f, 1.04f), V3(-2.45f, 1.64f, 1.00f), V3(-2.70f, 1.51f, 0.96f) };
    auto Crest = [&](float X) { for (int32 I = 0; I < 4; ++I) { if (X >= Rows[I + 1].X || I == 3) { return FMath::Lerp(Rows[I].Y, Rows[I + 1].Y, (Rows[I].X - X) / (Rows[I].X - Rows[I + 1].X)); } } return 1.5f; };
    TArray<V3> G;
    for (const V3& R : Rows)
    {
        const float W = HoodY - 0.05f * FMath::Clamp((-2.05f - R.X) / 0.65f, 0.f, 1.f);
        const V2 Half[] = { V2(W, R.Z), V2(W, R.Y - 0.20f), V2(W - 0.030f, R.Y - 0.10f), V2(W - 0.11f, R.Y - 0.025f), V2(W * 0.5f, R.Y + 0.010f), V2(0.f, R.Y + 0.018f) };
        for (const V2& Q : Half) { G.Add(V3(R.X, -Q.X, Q.Y)); }
        for (int32 I = 4; I >= 0; --I) { G.Add(V3(R.X, Half[I].X, Half[I].Y)); }
    }
    M.Mat = ETerraMat::Paint;
    M.Skin(G, 11, V3(-1.9f, 0.f, 1.2f));
    TArray<V3> Tail;
    for (int32 I = 0; I < 11; ++I) { Tail.Add(G[44 + I]); }
    M.Slab(Tail, V3(-1.f, 0.f, 0.f), 0.03f, 0.004f);
    M.Slab({ V3(-2.725f, -0.50f, 1.00f), V3(-2.725f, 0.50f, 1.00f), V3(-2.725f, 0.44f, 1.42f), V3(-2.725f, -0.44f, 1.42f) }, V3(-1.f, 0.f, 0.f), 0.03f, 0.012f);
    for (float S : { -1.f, 1.f }) { Louvres(M, D, V3(-2.732f, S * 0.025f, 1.05f), V3(-2.732f, S * 0.45f, 1.05f), V3(-2.732f, S * 0.41f, 1.38f), V3(-2.732f, S * 0.025f, 1.38f), V3(-1.f, 0.f, 0.f), 7); }
    // Ballast block at the rear with rounded corners, lamps let in, hitch.
    TArray<V2> Plan = { V2(-2.20f, -0.92f), V2(-2.55f, -0.92f), V2(-2.70f, -0.87f), V2(-2.79f, -0.74f), V2(-2.84f, -0.40f), V2(-2.85f, 0.f) };
    for (int32 I = 4; I >= 0; --I) { Plan.Add(V2(Plan[I].X, -Plan[I].Y)); }
    TArray<V3> C;
    for (const V2& R : { V2(0.14f, 0.58f), V2(0.04f, 0.61f), V2(0.f, 0.68f), V2(0.f, 0.88f), V2(0.025f, 0.95f), V2(0.08f, 0.985f) }) { for (const V2& P : Plan) { C.Add(V3(-2.20f + (P.X + 2.20f) * (1.f - R.X / 0.65f), P.Y * (1.f - R.X / 0.92f), R.Y)); } }
    M.Mat = ETerraMat::Paint;
    M.Skin(C, Plan.Num(), V3(-2.4f, 0.f, 0.8f));
    TArray<V3> Lid, Under;
    for (int32 I = 0; I < Plan.Num(); ++I) { Lid.Add(C[5 * Plan.Num() + I]); Under.Add(C[I]); }
    M.Slab(Lid, V3(0.f, 0.f, 1.f), 0.03f, 0.003f);
    M.Slab(Under, V3(0.f, 0.f, -1.f), 0.03f, 0.003f);
    M.Slab({ V3(-2.202f, -0.90f, 0.62f), V3(-2.202f, 0.90f, 0.62f), V3(-2.202f, 0.90f, 0.97f), V3(-2.202f, -0.90f, 0.97f) }, V3(1.f, 0.f, 0.f), 0.03f, 0.006f);
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-2.88f, 0.f, 0.75f), V3(0.055f, 0.09f, 0.085f), 0.012f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(-2.90f, 0.f, 0.61f), V3(-2.90f, 0.f, 0.90f), 0.020f, 12);
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(-1.30f, 0.30f, Crest(-1.30f) - 0.03f), V3(-1.30f, 0.30f, Crest(-1.30f) + 0.04f), 0.10f, 20, 0.012f);
    Exhaust(M, V3(-1.30f, 0.30f, Crest(-1.30f)), 0.62f);
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        const float Y = S * (HoodY + 0.004f);
        {
            const FTerraMesh::FScope Sc(M, V3(-2.755f, S * 0.70f, 0.78f), FRotator3f(0.f, -S * 24.f, 0.f));
            M.Mat = ETerraMat::Frame;
            M.Box(V3::ZeroVector, V3(0.018f, 0.125f, 0.070f), 0.012f);
            TailLamp(M, V3(-0.016f, 0.f, 0.f));
        }
        Louvres(M, D, V3(-1.75f, Y, 1.36f), V3(-1.22f, Y, 1.36f), V3(-1.22f, Y, 1.66f), V3(-1.75f, Y, 1.61f), Off, 7);
        D.Mat = ETerraMat::Frame;
        D.Tube({ V3(-2.02f, Y, 1.08f), V3(-2.02f, Y, Crest(-2.02f) - 0.20f), V3(-2.02f, S * (HoodY - 0.10f), Crest(-2.02f) - 0.022f), V3(-2.02f, 0.f, Crest(-2.02f) + 0.018f) }, 0.006f, 5);
        D.Box(V3(-2.30f, S * (HoodY - 0.012f), 1.16f), V3(0.045f, 0.012f, 0.025f), 0.006f);
        // Rounded mudguard over the tyre with the step plate in front.
        TArray<V3> F;
        constexpr int32 Cols = 6, Steps = 16;
        const float R = WheelR + 0.10f;
        for (int32 I = 0; I <= Steps; ++I)
        {
            const float A = FMath::DegreesToRadians(FMath::Lerp(30.f, 158.f, float(I) / Steps));
            for (const V2& Q : { V2(0.56f, 0.f), V2(0.82f, 0.012f), V2(1.05f, 0.f), V2(1.09f, -0.018f), V2(1.105f, -0.050f), V2(1.105f, -0.10f) }) { F.Add(V3(AxleX + FMath::Cos(A) * (R + Q.Y), S * Q.X, WheelR + FMath::Sin(A) * (R + Q.Y))); }
        }
        M.Mat = ETerraMat::Paint;
        M.Sheet(F, Cols, 0.016f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { const float A = FMath::DegreesToRadians(FMath::Lerp(30.f, 158.f, U)); N = V3(FMath::Cos(A), 0.f, FMath::Sin(A)); Q = V3(AxleX, S * FMath::Lerp(0.60f, 1.03f, T), WheelR) + N * (R + 0.012f); B = -0.25f - 0.3f * T + 0.35f * FMath::Abs(FMath::Cos(A)); }, 28, 7, 0.012f);
        M.Mat = ETerraMat::Paint;
        M.Prism({ V2(-0.76f, 0.86f), V2(-0.12f, 0.86f), V2(-0.05f, 0.94f), V2(-0.05f, 1.20f), V2(-0.76f, 1.20f) }, S * 0.46f, S * 0.99f, 0.022f);
        M.Mat = ETerraMat::Frame;
        M.Box(V3(-0.40f, S * 0.87f, 1.212f), V3(0.37f, 0.17f, 0.014f), 0.005f);
        D.Mat = ETerraMat::Frame;
        for (int32 I = 0; I < 9; ++I) { D.Box(V3(-0.72f + 0.080f * float(I), S * 0.87f, 1.229f), V3(0.010f, 0.145f, 0.004f), 0.001f); }
        for (float X : { -0.58f, -0.20f }) { M.Strut(V3(X, S * 1.09f, 0.40f), V3(X, S * 1.01f, 1.20f), Off, 0.024f, 0.011f, 0.004f); }
        for (float Z : { 0.44f, 0.78f }) { M.Box(V3(-0.39f, S * (1.075f - 0.10f * (Z - 0.40f)), Z), V3(0.19f, 0.058f, 0.013f), 0.005f); }
        Rail(M, { V3(-0.70f, S * 1.01f, 1.22f), V3(-0.70f, S * 1.01f, 1.98f), V3(-0.78f, S * 0.97f, 2.05f), V3(-0.95f, S * 0.86f, 2.05f) }, 0.016f);
        Rail(M, { V3(-0.10f, S * 1.01f, 1.22f), V3(-0.10f, S * 1.01f, 1.94f), V3(-0.05f, S * 0.96f, 2.02f), V3(0.03f, S * 0.80f, 2.02f) }, 0.016f);
        M.Mat = ETerraMat::Frame;
        M.Pin(V3(-0.62f, S * 0.45f, 0.78f), 0.065f, 0.026f);
        D.Mat = ETerraMat::Rubber;
        for (float K : { 0.f, 0.055f }) { D.Hose(V3(-0.18f, S * (0.12f + K), 1.02f), V3(0.40f, S * (0.14f + K), 1.02f), V3(0.f, S * 0.06f, 0.16f), 0.015f); }
    }
    FWideCab Cab;
    Cab.Rear = -1.10f; Cab.Front = 0.16f; Cab.Half = 0.76f; Cab.Floor = 1.20f; Cab.Waist = 1.68f; Cab.Top = 2.86f; Cab.Screen = 1.80f; Cab.Guard = 1.28f; Cab.Hips = V3(-0.55f, 0.f, 1.70f);
    for (float Z : { 1.38f, 1.63f, 1.88f }) { for (float X : { -0.70f, -0.10f }) { V.Holds.Add({ EPart::Chassis, V3(X, -1.01f, Z) }); } } // rails either side of the ladder
    for (const V3& Q : WideCab(V, M, D, Cab)) { V.Holds.Add({ EPart::Chassis, Q }); }
    for (const V3& Q : { V3(-0.39f, -1.071f, 0.453f), V3(-0.39f, -1.037f, 0.793f), V3(-0.40f, -0.87f, 1.233f), V3(-0.42f, -0.54f, Cab.Mat()) }) { V.Steps.Add({ EPart::Chassis, Q }); }
    FCockpit P;
    P.Hips = Cab.Hips; P.Floor = Cab.Mat(); P.Front = Cab.Reach(); P.WheelZ = 0.29f;
    P.Right = { { ETerraGive::Throttle, V3(0.f, 1.f, 0.f), 14.f } };
    P.bGauges = false; P.bTablet = true; P.Room = [&](float Z) { return Cab.Room(Z); };
    P.Tablet = V3(0.57f, 0.43f, 0.40f); P.TabletRoll = 9.f; P.Mount = V3(0.62f, 0.50f, 0.13f); // beside the drum, on a stalk from the sill
    V.ViewBack = 0.12f; V.ViewUp = 0.10f; V.ViewWide = 20.f; V.ViewPitch = -27.f;
    Cockpit(V, M, D, P);
}

// Yoke round the drum: deep welded beams, scrapers front and back.
static void Yoke(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        M.Mat = ETerraMat::Paint;
        M.Prism({ V2(0.36f, 0.50f), V2(0.72f, 0.47f), V2(1.20f, 0.52f), V2(1.80f, 0.52f), V2(2.28f, 0.60f), V2(2.44f, 0.70f), V2(2.46f, 0.92f), V2(2.38f, 1.02f), V2(1.86f, 1.05f), V2(1.62f, 1.10f), V2(1.30f, 1.10f), V2(1.10f, 1.05f), V2(0.36f, 1.05f) }, S * 1.09f, S * 1.22f, 0.024f);
        // Bearing carrier with rubber mounts seen from outside.
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(DrumX, S * 1.05f, DrumR), V3(DrumX, S * 1.255f, DrumR), 0.235f, 36, 0.018f);
        M.Cylinder(V3(DrumX, S * 1.25f, DrumR), V3(DrumX, S * 1.295f, DrumR), 0.125f, 28, 0.016f);
        D.Mat = ETerraMat::Steel;
        D.Bolts(V3(DrumX, S * 1.255f, DrumR), 0.185f, 10, 0.015f, S);
        D.Bolts(V3(DrumX, S * 1.295f, DrumR), 0.080f, 6, 0.010f, S);
        M.Weld(V3(0.40f, S * 1.222f, 1.035f), V3(1.10f, S * 1.222f, 1.035f), 0.008f);
        Name(M, TEXT("BOMASSA"), V3(0.80f, S * 1.220f, 0.775f), S, 0.105f, 0.f, 0.40f);
        Name(M, TEXT("12"), V3(2.06f, S * 1.220f, 0.80f), S, 0.17f, 0.f, 0.17f);
        // Vibration motor lines on the right, water tank sight on the left.
        if (S > 0.f) { D.Mat = ETerraMat::Rubber; for (float K : { 0.f, 0.05f }) { D.Hose(V3(0.62f, 1.10f - K, 1.06f), V3(1.42f, 1.18f, 0.96f - K), V3(0.f, 0.10f, 0.14f), 0.016f); } }
        M.Mat = ETerraMat::Frame;
        M.Tube({ V3(2.34f, S * 0.95f, 1.00f), V3(2.34f, S * 0.95f, 1.16f) }, 0.022f, 8);
        M.Box(V3(2.35f, S * 0.95f, 1.22f), V3(0.040f, 0.085f, 0.070f), 0.018f);
        Lamp(M, V3(2.395f, S * 0.95f, 1.22f), 0.f, 0.055f, false);
        V.Lamps.Add({ EPart::Chassis, V3(0.10f, S * 0.62f, 3.02f), -9.f }); // on the roof, over the drum
        M.Mat = ETerraMat::Frame;
        M.Pin(V3(0.46f, S * 0.45f, 0.78f), 0.065f, 0.026f);
        for (float Dy : { -0.055f, 0.055f }) { Plate(M, { V2(0.34f, 0.72f), V2(0.44f, 0.70f), V2(0.51f, 0.74f), V2(0.51f, 0.82f), V2(0.44f, 0.86f), V2(0.34f, 0.84f) }, S * 0.45f + Dy, 0.020f, 0.005f); }
        // Tie-down eyes, soil on the ledge of the beam.
        M.Tube({ V3(2.12f, S * 1.155f, 1.03f), V3(2.12f, S * 1.155f, 1.11f), V3(2.24f, S * 1.155f, 1.11f), V3(2.24f, S * 1.155f, 1.03f) }, 0.016f, 7);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(0.45f, 2.35f, U), S * 1.228f, FMath::Lerp(0.53f, 0.70f, T)); N = Off; B = 0.10f - 0.85f * T; }, 40, 6, 0.014f);
    }
    M.Mat = ETerraMat::Paint;
    M.Turn = 37.f;
    M.Prism({ V2(2.32f, 0.66f), V2(2.45f, 0.70f), V2(2.47f, 0.92f), V2(2.40f, 1.01f), V2(2.32f, 1.01f) }, -1.10f, 1.10f, 0.020f);
    M.Turn = 0.f;
    M.Prism({ V2(0.34f, 0.56f), V2(0.60f, 0.56f), V2(0.60f, 0.98f), V2(0.54f, 1.05f), V2(0.34f, 1.05f) }, -1.10f, 1.10f, 0.022f);
    M.Mat = ETerraMat::Frame;
    M.Box(V3(0.20f, 0.f, 0.77f), V3(0.16f, 0.15f, 0.17f), 0.02f);
    // Scrapers: spring steel carriers with rubber blades just off the drum.
    for (float E : { -1.f, 1.f })
    {
        const float X = DrumX + E * (DrumR + 0.012f);
        M.Mat = ETerraMat::Frame;
        for (float Y : { -0.86f, -0.43f, 0.f, 0.43f, 0.86f }) { M.Strut(V3(DrumX + E * 0.84f, Y, 0.92f), V3(X + E * 0.020f, Y, 0.80f), V3(0.f, 1.f, 0.f), 0.012f, 0.022f, 0.004f); }
        M.Box(V3(X + E * 0.030f, 0.f, 0.79f), V3(0.010f, 1.02f, 0.045f), 0.003f);
        M.Mat = ETerraMat::Rubber;
        M.Box(V3(X + E * 0.008f, 0.f, 0.765f), V3(0.011f, 1.03f, 0.045f), 0.003f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(X + E * 0.045f, FMath::Lerp(-1.0f, 1.0f, U), FMath::Lerp(0.755f, 0.84f, T)); N = V3(E, 0.f, 0.4f).GetSafeNormal(); B = 0.05f - 0.6f * T; }, 40, 4, 0.016f);
    }
    // Top cover between the beams behind the drum carries the frame number plate and the horn.
    M.Mat = ETerraMat::Paint;
    M.Prism({ V2(0.36f, 1.04f), V2(0.60f, 1.04f), V2(0.56f, 1.17f), V2(0.40f, 1.17f) }, -0.46f, 0.46f, 0.020f);
}

static void Drum(FTerraMesh& M, FTerraMesh& D)
{
    // Rolled shell, brushed round its circumference by the ground.
    constexpr int32 Around = 72, Cols = 13;
    TArray<V3> G;
    for (int32 I = 0; I <= Around; ++I)
    {
        const float A = 2.f * UE_PI * float(I) / Around;
        for (int32 C = 0; C < Cols; ++C)
        {
            const float Y = 1.05f * (2.f * float(C) / float(Cols - 1) - 1.f), R = DrumR - 0.0125f - (C == 0 || C == Cols - 1 ? 0.010f : 0.f);
            G.Add(V3(FMath::Cos(A) * R, Y, FMath::Sin(A) * R));
        }
    }
    M.Mat = ETerraMat::Steel;
    M.bWorn = true;
    M.Sheet(G, Cols, 0.025f);
    M.bWorn = false;
    M.Smear = [](const FVector& P) { return 0.75f * FMath::SmoothStep(0.05f, 0.45f, float(FMath::PerlinNoise3D(P * 2.4 + 6.1) + 0.5 * FMath::PerlinNoise3D(P * 6.3 + 1.9))) + (FMath::Abs(P.Y) > 1.0 ? 0.25f : 0.f); };
    for (float S : { -1.f, 1.f })
    {
        // Head plate set back in the shell, ribs, hub and drive flange.
        M.Mat = ETerraMat::Paint;
        M.Cylinder(V3(0.f, S * 0.90f, 0.f), V3(0.f, S * 0.93f, 0.f), DrumR - 0.03f, 64, 0.004f);
        for (int32 I = 0; I < 8; ++I)
        {
            const float A = UE_PI * (float(I) + 0.5f) / 4.f;
            M.Strut(V3(FMath::Cos(A) * 0.28f, S * 0.95f, FMath::Sin(A) * 0.28f), V3(FMath::Cos(A) * 0.69f, S * 0.95f, FMath::Sin(A) * 0.69f), V3(0.f, S, 0.f), 0.014f, 0.030f, 0.004f);
        }
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.f, S * 0.92f, 0.f), V3(0.f, S * 1.05f, 0.f), 0.27f, 32, 0.02f);
        D.Mat = ETerraMat::Steel;
        D.Bolts(V3(0.f, S * 0.93f, 0.f), 0.40f, 12, 0.018f, S);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { const float A = 2.f * UE_PI * U, R = FMath::Lerp(0.70f, 0.52f, T); Q = V3(FMath::Cos(A) * R, S * 0.935f, FMath::Sin(A) * R); N = V3(0.f, S, 0.f); B = 0.20f - 0.8f * T; }, 48, 5, 0.025f);
    }
}
} // namespace Drummer

void BuildCompactor(FTerraVehicleModel& V)
{
    using namespace Drummer;
    V.Orbit = 8.f;
    V.Exhaust = V3(-1.38f, 0.30f, 2.52f);
    { FTerraMesh& M = V.Add(EPart::Chassis); Rear(V, M, V.Detail()); }
    for (int32 I = 0; I < 2; ++I) { FTerraMesh& M = V.Add(EPart::Wheel, I, WheelR); EarthWheel(M, V.Detail(), WheelR, WheelW, (I & 1) ? 1.f : -1.f, 0.10f); }
    { FTerraMesh& M = V.Add(EPart::RearFrame); Yoke(V, M, V.Detail()); }
    { FTerraMesh& M = V.Add(EPart::Drum, 2, DrumR); Drum(M, V.Detail()); }
    for (float S : { -1.f, 1.f }) { V.Rams.Add({ EPart::Chassis, EPart::RearFrame, V3(-0.62f, S * 0.45f, 0.78f), V3(0.46f, S * 0.45f, 0.78f), 0.040f, 0.55f }); }
}
}
