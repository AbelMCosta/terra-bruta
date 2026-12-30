// Crawler dozer of the 20 t class: 3.35 m between the axles of the tracks, 3.2 m semi-U blade, single-shank ripper.
#include "Vehicles/TerraVehicleParts.h"

using terra::EPart;

namespace TerraParts
{
namespace Crawler
{
constexpr float HoodY = 0.56f, FenderZ = 1.16f, NoseX = 1.76f;

// Hood that falls towards the nose: x, crown height, lower edge.
static const V3 HoodRows[] = { V3(-0.04f, 2.00f, 1.10f), V3(0.55f, 1.955f, 1.10f), V3(1.10f, 1.90f, 1.10f), V3(1.50f, 1.85f, 1.10f) };

static float Crown(float X)
{
    for (int32 I = 0; I < 3; ++I) { if (X <= HoodRows[I + 1].X || I == 2) { return FMath::Lerp(HoodRows[I].Y, HoodRows[I + 1].Y, (X - HoodRows[I].X) / (HoodRows[I + 1].X - HoodRows[I].X)); } }
    return HoodRows[3].Y;
}

static void Hood(FTerraMesh& M, FTerraMesh& D)
{
    TArray<V3> G;
    for (const V3& R : HoodRows)
    {
        const V2 Half[] = { V2(HoodY, R.Z), V2(HoodY, R.Y - 0.17f), V2(HoodY - 0.025f, R.Y - 0.085f), V2(HoodY - 0.09f, R.Y - 0.02f), V2(HoodY * 0.5f, R.Y + 0.008f), V2(0.f, R.Y + 0.015f) };
        for (const V2& Q : Half) { G.Add(V3(R.X, -Q.X, Q.Y)); }
        for (int32 I = 4; I >= 0; --I) { G.Add(V3(R.X, Half[I].X, Half[I].Y)); }
    }
    M.Mat = ETerraMat::Paint;
    M.Skin(G, 11, V3(0.7f, 0.f, 1.4f));
    // Engine seen under the hood: block, filters, pipes.
    M.Mat = ETerraMat::Frame;
    M.Box(V3(0.75f, 0.f, 0.97f), V3(0.78f, 0.36f, 0.22f), 0.04f);
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        // Two doors per side: louvres above, the name on a plate below.
        M.Mat = ETerraMat::Paint;
        for (const V2& X : { V2(0.02f, 0.70f), V2(0.72f, 1.42f) })
        {
            M.Slab({ V3(X.X, S * (HoodY + 0.016f), 1.13f), V3(X.Y, S * (HoodY + 0.016f), 1.13f), V3(X.Y, S * (HoodY + 0.016f), Crown(X.Y) - 0.18f), V3(X.X, S * (HoodY + 0.016f), Crown(X.X) - 0.18f) }, Off, 0.02f, 0.010f);
            const float Y = S * (HoodY + 0.022f), Z = 1.43f;
            Louvres(M, D, V3(X.X + 0.07f, Y, Z), V3(X.Y - 0.07f, Y, Z), V3(X.Y - 0.07f, Y, Crown(X.Y) - 0.23f), V3(X.X + 0.07f, Y, Crown(X.X) - 0.23f), Off, 6);
            M.Mat = ETerraMat::Paint;
            D.Mat = ETerraMat::Frame;
            const float Xh = X.X < 0.5f ? X.X + 0.03f : X.Y - 0.03f, Xl = X.X < 0.5f ? X.Y - 0.035f : X.X + 0.035f;
            for (float Zh : { 1.22f, 1.64f }) { D.Cylinder(V3(Xh, S * (HoodY + 0.028f), Zh - 0.05f), V3(Xh, S * (HoodY + 0.028f), Zh + 0.05f), 0.014f, 8); }
            for (float Zh : { 1.42f, 1.60f }) { D.Box(V3(Xl, S * (HoodY + 0.026f), Zh), V3(0.018f, 0.010f, 0.035f), 0.004f); }
        }
        Name(M, TEXT("GATERPILHA G8"), V3(0.72f, S * (HoodY + 0.018f), 1.285f), S, 0.104f, 0.f, 0.665f);
        M.Mat = ETerraMat::Paint;
        for (float X : { 0.52f, 0.68f }) { M.Cylinder(V3(X, S * 0.44f, 0.84f), V3(X, S * 0.44f, 1.08f), 0.058f, 14, 0.012f); }
        M.Mat = ETerraMat::Frame;
        M.Tube({ V3(1.45f, S * 0.40f, 1.05f), V3(1.10f, S * 0.45f, 1.02f), V3(0.90f, S * 0.45f, 0.92f), V3(0.20f, S * 0.45f, 0.92f) }, 0.030f, 8);
        // Grab rail along the hood, clear of the doors.
        Rail(M, { V3(0.02f, S * 0.45f, Crown(0.02f) - 0.02f), V3(0.02f, S * 0.45f, Crown(0.f) + 0.12f), V3(1.18f, S * 0.45f, Crown(1.18f) + 0.12f), V3(1.18f, S * 0.45f, Crown(1.18f) - 0.02f) }, 0.015f);
    }
    // Stack with heat shield, intake with cyclone bowl, filler cap, tie-down eyes.
    M.Mat = ETerraMat::Frame;
    Exhaust(M, V3(0.70f, 0.27f, Crown(0.7f)), 0.92f);
    M.Cylinder(V3(0.70f, 0.27f, Crown(0.7f) - 0.02f), V3(0.70f, 0.27f, Crown(0.7f) + 0.03f), 0.11f, 20, 0.012f);
    M.Mat = ETerraMat::Paint;
    M.Cylinder(V3(0.78f, -0.26f, Crown(0.78f) - 0.02f), V3(0.78f, -0.26f, Crown(0.78f) + 0.20f), 0.065f, 16);
    M.Mat = ETerraMat::Interior;
    M.Cylinder(V3(0.78f, -0.26f, Crown(0.78f) + 0.20f), V3(0.78f, -0.26f, Crown(0.78f) + 0.36f), 0.115f, 20, 0.03f);
    D.Mat = ETerraMat::Frame;
    D.Cylinder(V3(1.30f, -0.20f, Crown(1.3f)), V3(1.30f, -0.20f, Crown(1.3f) + 0.05f), 0.055f, 16, 0.012f);
    for (float X : { 0.12f, 1.05f }) { D.Tube({ V3(X - 0.04f, 0.f, Crown(X)), V3(X - 0.03f, 0.f, Crown(X) + 0.06f), V3(X + 0.03f, 0.f, Crown(X) + 0.06f), V3(X + 0.04f, 0.f, Crown(X)) }, 0.010f, 6); }
}

// Radiator guard: thick cheeks, hinged grille, brow; carries the lift cylinders.
static void Nose(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Paint;
        M.Prism({ V2(1.44f, 0.66f), V2(NoseX - 0.06f, 0.66f), V2(NoseX, 0.76f), V2(NoseX, 1.70f), V2(NoseX - 0.05f, 1.80f), V2(NoseX - 0.16f, 1.87f), V2(1.44f, 1.89f) }, S * 0.53f, S * 0.64f, 0.022f);
        // Trunnion block of the lift cylinder with bolted cap.
        M.Mat = ETerraMat::Frame;
        M.Box(V3(1.52f, S * 0.665f, 1.60f), V3(0.13f, 0.045f, 0.17f), 0.022f);
        M.Cylinder(V3(1.52f, S * 0.66f, 1.60f), V3(1.52f, S * 0.84f, 1.60f), 0.062f, 18, 0.012f);
        D.Mat = ETerraMat::Steel;
        for (float X : { 1.43f, 1.61f }) { for (float Z : { 1.47f, 1.73f }) { D.Bolts(V3(X, S * 0.712f, Z), 0.f, 1, 0.017f, S); } }
        // Pressure lines run up the cheek and over the hood edge, not across the name.
        D.Mat = ETerraMat::Rubber;
        for (float K : { 0.f, 0.045f }) { D.Hose(V3(1.47f + K, S * 0.70f, 1.76f), V3(1.36f + K, S * 0.50f, 1.84f), V3(-0.01f, S * 0.05f, 0.12f), 0.015f); }
        // Head lamps in guards on the shoulders.
        Lamp(M, V3(1.66f, S * 0.43f, 1.965f), 0.f, 0.070f);
        D.Mat = ETerraMat::Frame;
        D.Tube({ V3(1.74f, S * 0.33f, 1.88f), V3(1.76f, S * 0.33f, 2.06f), V3(1.76f, S * 0.53f, 2.06f), V3(1.74f, S * 0.53f, 1.88f) }, 0.010f, 6);
        V.Lamps.Add({ EPart::Chassis, V3(-0.06f, S * 0.62f, 3.18f), -9.f }); // from the roof, over the blade; the ones on the hood only glow
        // Side of the crossmember that ties the track frames together.
        M.Mat = ETerraMat::Frame;
        M.Prism({ V2(0.52f, 0.44f), V2(0.86f, 0.44f), V2(0.82f, 0.62f), V2(0.56f, 0.62f) }, S * 0.40f, S * 0.90f, 0.02f);
    }
    M.Mat = ETerraMat::Paint;
    M.Slab({ V3(1.46f, -0.54f, 1.885f), V3(1.46f, 0.54f, 1.885f), V3(NoseX - 0.14f, 0.54f, 1.87f), V3(NoseX - 0.14f, -0.54f, 1.87f) }, V3(0.f, 0.f, 1.f), 0.05f, 0.006f);
    M.Slab({ V3(NoseX - 0.16f, -0.54f, 1.868f), V3(NoseX - 0.16f, 0.54f, 1.868f), V3(NoseX - 0.02f, 0.54f, 1.765f), V3(NoseX - 0.02f, -0.54f, 1.765f) }, V3(0.6f, 0.f, 1.f), 0.05f, 0.010f);
    M.Slab({ V3(NoseX - 0.015f, -0.54f, 1.66f), V3(NoseX - 0.015f, 0.54f, 1.66f), V3(NoseX - 0.015f, 0.54f, 1.77f), V3(NoseX - 0.015f, -0.54f, 1.77f) }, V3(1.f, 0.f, 0.f), 0.05f, 0.010f);
    M.Slab({ V3(NoseX - 0.015f, -0.54f, 0.68f), V3(NoseX - 0.015f, 0.54f, 0.68f), V3(NoseX - 0.015f, 0.54f, 0.84f), V3(NoseX - 0.015f, -0.54f, 0.84f) }, V3(1.f, 0.f, 0.f), 0.06f, 0.012f);
    // Two grille wings, hinged outside, with a strong bar between them.
    for (float S : { -1.f, 1.f })
    {
        Louvres(M, D, V3(NoseX - 0.005f, S * 0.05f, 0.86f), V3(NoseX - 0.005f, S * 0.525f, 0.86f), V3(NoseX - 0.005f, S * 0.525f, 1.645f), V3(NoseX - 0.005f, S * 0.05f, 1.645f), V3(1.f, 0.f, 0.f), 13);
        D.Mat = ETerraMat::Frame;
        for (float Z : { 0.98f, 1.52f }) { D.Cylinder(V3(NoseX + 0.012f, S * 0.535f, Z - 0.06f), V3(NoseX + 0.012f, S * 0.535f, Z + 0.06f), 0.017f, 10); }
        D.Box(V3(NoseX + 0.012f, S * 0.085f, 1.26f), V3(0.012f, 0.020f, 0.055f), 0.005f);
    }
    M.Mat = ETerraMat::Paint;
    M.Box(V3(NoseX - 0.005f, 0.f, 1.25f), V3(0.022f, 0.045f, 0.42f), 0.010f);
    M.Mud([](float U, float T, V3& Q, V3& N, float& B) { Q = V3(NoseX, FMath::Lerp(-0.62f, 0.62f, U), FMath::Lerp(0.69f, 0.84f, T)); N = V3(1.f, 0.f, 0.f); B = 0.25f - 0.9f * T; }, 24, 5, 0.018f);
}

// Decks over the tracks with rolled edge, tread plate, boxes, steps and rails; fuel tank behind the cab.
static void Decks(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        M.Mat = ETerraMat::Paint;
        TArray<V3> G;
        for (const V2& Q : { V2(-2.08f, 0.98f), V2(-2.05f, 1.10f), V2(-1.96f, FenderZ), V2(-1.0f, FenderZ), V2(0.02f, FenderZ), V2(0.12f, FenderZ - 0.02f), V2(0.34f, 1.03f), V2(0.40f, 0.98f) })
        {
            G.Append({ V3(Q.X, S * 0.52f, Q.Y), V3(Q.X, S * 1.265f, Q.Y), V3(Q.X, S * 1.295f, Q.Y - 0.025f), V3(Q.X, S * 1.295f, Q.Y - 0.085f) });
        }
        M.Skin(G, 4, V3(-0.8f, S * 0.7f, 0.6f));
        M.Mat = ETerraMat::Frame;
        M.Slab({ V3(-1.98f, S * 0.54f, FenderZ - 0.05f), V3(0.06f, S * 0.54f, FenderZ - 0.05f), V3(0.06f, S * 1.27f, FenderZ - 0.05f), V3(-1.98f, S * 1.27f, FenderZ - 0.05f) }, V3(0.f, 0.f, -1.f), 0.03f, 0.004f);
        D.Mat = ETerraMat::Frame;
        for (int32 I = 0; I < 20; ++I) { for (int32 K = 0; K < 4; ++K) { const V3 A(-0.98f + 0.055f * float(I), S * (1.04f + 0.055f * float(K)), FenderZ + 0.003f), E((I + K) & 1 ? 0.017f : -0.017f, 0.017f, 0.f); D.Strut(A - E, A + E, V3(0.f, 0.f, 1.f), 0.005f, 0.004f, 0.f); } }
        // Under the cab: side wall down to the deck, with a service door.
        M.Mat = ETerraMat::Paint;
        M.Slab({ V3(-1.46f, S * 0.86f, FenderZ - 0.02f), V3(-0.02f, S * 0.86f, FenderZ - 0.02f), V3(-0.02f, S * 0.86f, 1.32f), V3(-1.46f, S * 0.86f, 1.32f) }, Off, 0.04f, 0.010f);
        // Box behind: batteries on the left, hydraulic oil on the right, with gauge and cap.
        M.Prism({ V2(-1.93f, FenderZ - 0.01f), V2(-1.18f, FenderZ - 0.01f), V2(-1.18f, 1.40f), V2(-1.26f, 1.50f), V2(-1.90f, 1.50f), V2(-1.93f, 1.46f) }, S * 0.93f, S * 1.26f, 0.022f);
        M.Slab({ V3(-1.86f, S * 1.272f, 1.21f), V3(-1.30f, S * 1.272f, 1.21f), V3(-1.30f, S * 1.272f, 1.42f), V3(-1.86f, S * 1.272f, 1.42f) }, Off, 0.02f, 0.008f);
        D.Mat = ETerraMat::Chrome;
        D.Box(V3(-1.58f, S * 1.282f, 1.37f), V3(0.035f, 0.008f, 0.016f), 0.003f);
        D.Mat = ETerraMat::Frame;
        for (float X : { -1.76f, -1.40f }) { D.Cylinder(V3(X - 0.04f, S * 1.278f, 1.215f), V3(X + 0.04f, S * 1.278f, 1.215f), 0.010f, 8); }
        if (S > 0.f) { D.Cylinder(V3(-1.75f, 1.10f, 1.49f), V3(-1.75f, 1.10f, 1.55f), 0.05f, 16, 0.010f); D.Mat = ETerraMat::Glass; D.Box(V3(-1.24f, 1.268f, 1.33f), V3(0.014f, 0.004f, 0.05f), 0.f); }
        // Way up: two steps on the track frame side, a hoop on the deck edge either side of them.
        M.Mat = ETerraMat::Frame;
        for (float Z : { 0.70f, 0.93f }) { M.Box(V3(-0.52f, S * 1.315f, Z), V3(0.17f, 0.035f, 0.014f), 0.005f); }
        for (float X : { -0.69f, -0.35f }) { M.Strut(V3(X, S * 1.315f, 0.66f), V3(X, S * 1.31f, FenderZ - 0.04f), Off, 0.020f, 0.012f, 0.004f); }
        for (const V2& X : { V2(-0.77f, -1.08f), V2(-0.27f, 0.f) })
        {
            const float In = X.X < X.Y ? 0.08f : -0.08f;
            Rail(M, { V3(X.X, S * 1.24f, FenderZ - 0.01f), V3(X.X, S * 1.24f, 1.82f), V3(X.X + In, S * 1.24f, 1.90f), V3(X.Y - In, S * 1.24f, 1.90f), V3(X.Y, S * 1.24f, 1.82f), V3(X.Y, S * 1.24f, FenderZ - 0.01f) }, 0.016f);
            Rail(M, { V3(X.X, S * 1.24f, 1.52f), V3(X.Y, S * 1.24f, 1.52f) }, 0.013f);
            for (float F : { X.X, X.Y }) { D.Mat = ETerraMat::Frame; D.Cylinder(V3(F, S * 1.24f, FenderZ - 0.005f), V3(F, S * 1.24f, FenderZ + 0.012f), 0.040f, 16, 0.004f); }
        }
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-1.15f, 0.30f, U), S * FMath::Lerp(0.98f, 1.26f, T), 0.f); Q.Z = Q.X > 0.05f ? FenderZ - 0.02f - 0.42f * (Q.X - 0.10f) : FenderZ; N = V3(0.f, 0.f, 1.f); B = 0.15f - 0.55f * T - 0.25f * U; }, 34, 6, 0.016f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-1.95f, 0.1f, U), S * 1.296f, FMath::Lerp(FenderZ - 0.085f, FenderZ - 0.03f, T)); N = Off; B = 0.35f - 0.8f * T; }, 40, 3, 0.014f);
    }
    // Fuel tank: rounded back, sight glass, cap, ladder rungs, tail lamps in the corners.
    M.Mat = ETerraMat::Paint;
    M.Prism({ V2(-1.52f, 1.10f), V2(-2.06f, 1.10f), V2(-2.14f, 1.16f), V2(-2.16f, 1.26f), V2(-2.16f, 1.68f), V2(-2.13f, 1.80f), V2(-2.05f, 1.89f), V2(-1.92f, 1.93f), V2(-1.52f, 1.93f) }, -0.80f, 0.80f, 0.045f);
    M.Slab({ V3(-2.165f, -0.52f, 1.22f), V3(-2.165f, 0.52f, 1.22f), V3(-2.165f, 0.52f, 1.62f), V3(-2.165f, -0.52f, 1.62f) }, V3(-1.f, 0.f, 0.f), 0.02f, 0.010f);
    D.Mat = ETerraMat::Frame;
    D.Cylinder(V3(-1.82f, -0.52f, 1.92f), V3(-1.82f, -0.52f, 1.99f), 0.065f, 18, 0.014f);
    D.Bolts(V3(-1.82f, 0.f, 1.93f), 0.f, 1, 0.02f);
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Frame;
        M.Box(V3(-2.165f, S * 0.665f, 1.60f), V3(0.022f, 0.085f, 0.13f), 0.012f);
        TailLamp(M, V3(-2.185f, S * 0.665f, 1.60f));
        Rail(M, { V3(-2.12f, S * 0.74f, 1.80f), V3(-2.26f, S * 0.74f, 1.84f), V3(-2.26f, S * 0.74f, 1.30f), V3(-2.14f, S * 0.74f, 1.26f) }, 0.015f);
    }
}

static void Hull(FTerraMesh& M, FTerraMesh& D)
{
    // Main case with belly guard, bevel case behind, bolted covers.
    M.Mat = ETerraMat::Frame;
    M.Prism({ V2(-1.95f, 0.50f), V2(-1.80f, 0.42f), V2(1.40f, 0.42f), V2(1.68f, 0.64f), V2(1.68f, 0.80f), V2(-1.95f, 0.80f) }, -0.50f, 0.50f, 0.025f);
    M.Prism({ V2(-1.98f, 0.78f), V2(0.05f, 0.78f), V2(0.05f, 1.12f), V2(-1.98f, 1.12f) }, -0.56f, 0.56f, 0.02f);
    M.Cylinder(V3(-1.675f, -0.72f, 0.45f), V3(-1.675f, 0.72f, 0.45f), 0.19f, 26, 0.02f);
    D.Mat = ETerraMat::Steel;
    for (float X : { -1.4f, -0.7f, 0.f, 0.7f }) { for (float Y : { -0.42f, 0.42f }) { D.Cylinder(V3(X, Y, 0.42f), V3(X, Y, 0.408f), 0.020f, 6, 0.f); } }
    // Rear frame: ripper hinges, drawbar box, protected hoses.
    M.Mat = ETerraMat::Frame;
    M.Box(V3(-1.99f, 0.f, 0.80f), V3(0.045f, 0.56f, 0.30f), 0.014f);
    for (float S : { -1.f, 1.f })
    {
        for (float Dy : { -0.075f, 0.075f })
        {
            Plate(M, { V2(-1.98f, 0.42f), V2(-2.14f, 0.45f), V2(-2.20f, 0.55f), V2(-2.14f, 0.67f), V2(-1.98f, 0.72f) }, S * 0.40f + Dy, 0.030f);
            Plate(M, { V2(-1.98f, 0.92f), V2(-2.10f, 0.95f), V2(-2.20f, 1.03f), V2(-2.17f, 1.10f), V2(-1.98f, 1.10f) }, S * 0.35f + Dy * 0.85f, 0.026f);
        }
        M.Pin(V3(-2.13f, S * 0.40f, 0.56f), 0.115f, 0.036f);
        M.Pin(V3(-2.13f, S * 0.35f, 1.03f), 0.095f, 0.030f);
        D.Mat = ETerraMat::Rubber;
        for (float K : { 0.f, 0.05f }) { D.Hose(V3(-2.03f, S * (0.14f + K), 1.02f), V3(-2.22f, S * (0.30f + K * 0.4f), 0.98f), V3(-0.10f, 0.f, -0.10f), 0.014f); }
    }
    M.Mat = ETerraMat::Frame;
    M.Prism({ V2(-1.9f, 0.70f), V2(-3.02f, 0.70f), V2(-3.16f, 0.72f), V2(-3.16f, 0.78f), V2(-1.9f, 0.80f) }, -0.055f, 0.055f, 0.01f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(-3.10f, 0.f, 0.66f), V3(-3.10f, 0.f, 0.88f), 0.024f, 14);
    M.Cylinder(V3(-3.10f, 0.f, 0.88f), V3(-3.10f, 0.f, 0.90f), 0.036f, 14);
}

// What the shared track frame lacks on a dozer: rock guards along the rollers, recoil housing, trunnion of the push arm, packed mud.
static void Sides(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        const float Yo = S * 1.165f, Yi = S * 0.785f;
        for (float Y : { Yo, Yi })
        {
            const float Face = Y == Yo ? 1.f : -1.f;
            M.Mat = ETerraMat::Frame;
            M.Slab({ V3(-1.18f, Y, 0.175f), V3(1.18f, Y, 0.175f), V3(1.28f, Y, 0.25f), V3(1.28f, Y, 0.31f), V3(-1.28f, Y, 0.31f), V3(-1.28f, Y, 0.25f) }, Off * Face, 0.025f, 0.008f);
            D.Mat = ETerraMat::Steel;
            for (int32 I = 0; I < 7; ++I) { D.Bolts(V3(-1.08f + 0.36f * float(I), Y + S * Face * 0.002f, 0.265f), 0.f, 1, 0.016f, S * Face); }
        }
        // Recoil spring housing with bolted cover on top of the frame.
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.32f, S * 0.975f, 0.565f), V3(1.22f, S * 0.975f, 0.545f), 0.100f, 20, 0.02f);
        M.Box(V3(0.62f, S * 0.975f, 0.63f), V3(0.20f, 0.085f, 0.035f), 0.012f);
        M.Prism({ V2(-0.42f, 0.36f), V2(0.12f, 0.36f), V2(0.05f, 0.62f), V2(-0.35f, 0.62f) }, S * 1.12f, S * 1.325f, 0.02f); // trunnion of the push arm
        M.Cylinder(V3(-0.15f, S * 1.30f, 0.55f), V3(-0.15f, S * 1.345f, 0.55f), 0.155f, 26, 0.012f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B)
        {
            Q = V3(FMath::Lerp(-1.22f, 1.30f, U), S * FMath::Lerp(1.135f, 1.02f, T), FMath::Lerp(0.50f, 0.605f, T)); N = (Off * (1.f - T) + V3(0.f, 0.f, 1.f)).GetSafeNormal();
            B = 0.55f - 0.5f * FMath::Abs(T - 0.55f);
        }, 44, 6, 0.030f);
    }
}

// Push arms outside the tracks. Origin at the pivot 0.55 m above ground.
static void Arms(FTerraMesh& M, FTerraMesh& D)
{
    for (float S : { -1.f, 1.f })
    {
        const float Y = S * 1.405f;
        const V3 Off(0.f, S, 0.f);
        M.Mat = ETerraMat::Paint;
        // Deep in the middle, tapering to both ends; closed by flanges with weld beads.
        const TArray<V2> Side = { V2(-0.10f, -0.085f), V2(0.45f, -0.125f), V2(1.85f, -0.135f), V2(2.62f, -0.18f), V2(2.62f, -0.02f), V2(1.95f, 0.10f), V2(0.55f, 0.115f), V2(-0.10f, 0.085f) };
        M.Prism(Side, Y - 0.055f, Y + 0.055f, 0.010f);
        for (int32 I : { 0, 1, 2, 4, 5, 6 }) { const V2 A = Side[I], B = Side[I + 1]; M.Strut(V3(A.X, Y, A.Y), V3(B.X, Y, B.Y), V3(0.f, 0.f, I < 3 ? -1.f : 1.f), 0.072f, 0.012f, 0.005f); D.Weld(V3(A.X, Y + S * 0.058f, A.Y + (I < 3 ? 0.018f : -0.018f)), V3(B.X, Y + S * 0.058f, B.Y + (I < 3 ? 0.018f : -0.018f)), 0.007f); }
        M.Slab({ V3(0.62f, Y + S * 0.060f, -0.075f), V3(1.45f, Y + S * 0.060f, -0.08f), V3(1.38f, Y + S * 0.060f, 0.055f), V3(0.69f, Y + S * 0.060f, 0.06f) }, Off, 0.02f, 0.008f); // doubler
        // Ball cap at the trunnion, forked end at the blade, bracket of the brace.
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.f, S * 1.325f, 0.f), V3(0.f, S * 1.50f, 0.f), 0.150f, 28, 0.028f);
        D.Mat = ETerraMat::Steel;
        D.Bolts(V3(0.f, S * 1.50f, 0.f), 0.105f, 8, 0.014f, S);
        M.Pin(V3(2.55f, Y, -0.10f), 0.115f, 0.045f);
        for (float K : { -0.045f, 0.045f }) { Plate(M, { V2(1.52f, 0.09f), V2(1.88f, 0.09f), V2(1.78f, 0.21f), V2(1.62f, 0.21f) }, S * 1.39f + K, 0.026f); }
        M.Pin(V3(1.70f, S * 1.39f, 0.16f), 0.080f, 0.032f);
        D.Mat = ETerraMat::Rubber;
        D.Hose(V3(0.25f, S * 1.36f, 0.14f), V3(1.66f, S * 1.35f, 0.25f), V3(0.f, S * 0.01f, 0.05f), 0.015f);
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(0.15f, 2.5f, U), Y + S * 0.062f, FMath::Lerp(-0.13f, 0.07f, T) - 0.05f * FMath::Max(0.f, U - 0.75f)); N = Off; B = 0.30f - 0.95f * T; }, 40, 6, 0.016f);
    }
}

// Semi-U blade. The working face is the one the soil simulation uses (AddBlade in VehicleSoil.cpp): change both together.
static void Blade(FTerraMesh& M, FTerraMesh& D)
{
    auto Wing = [](float Y) { return 0.55f * FMath::Max(0.f, FMath::Abs(Y) - 1.05f); };
    auto Face = [&](float Y, float T) { return V3(-0.02f - 0.21f * FMath::Sin(UE_PI * (0.12f + 0.80f * T)) + 0.10f * T * T + Wing(Y), Y, 0.10f + 1.16f * T); };
    constexpr int32 Rows = 25, Cols = 49;
    // Soil polishes the middle; it stays in the corners and above the edge, in smears of every size.
    auto Caked = [](float Y, float Z)
    {
        const float Corner = FMath::Clamp((FMath::Abs(Y) - 0.75f) / 0.8f, 0.f, 1.f), Low = FMath::Clamp(1.f - (Z - 0.05f) / 0.55f, 0.f, 1.f);
        const float Bend = 0.25f * FMath::PerlinNoise2D(FVector2D(Y * 1.3 + 4.1, Z * 1.7 + 8.3));
        return -0.42f + 0.50f * Corner * Corner + 0.42f * Low * Low + 0.75f * FMath::PerlinNoise2D(FVector2D((Y + Bend) * 1.15 + 11.7, (Z + Bend) * 1.9 + 3.3)) + 0.35f * FMath::PerlinNoise2D(FVector2D((Y - Bend) * 3.7 + 2.9, Z * 4.9 + 6.1));
    };
    M.Smear = [Caked](const FVector& P) { return FMath::SmoothStep(-0.10f, 0.22f, Caked(float(P.Y), float(P.Z))); };
    TArray<V3> G, Rear;
    for (int32 R = 0; R < Rows; ++R) { for (int32 C = 0; C < Cols; ++C) { const V3 Q = Face(3.2f * (float(C) / float(Cols - 1) - 0.5f), float(R) / float(Rows - 1)); G.Add(Q); Rear.Add(Q - V3(0.030f, 0.f, 0.f)); } }
    M.Mat = ETerraMat::Steel; // ground bare by the soil
    M.bWorn = true;
    M.Sheet(G, Cols, 0.022f);
    M.bWorn = false;
    M.Mat = ETerraMat::Paint;
    M.Skin(Rear, Cols, V3(1.f, 0.f, 0.7f));
    M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { const float Y = FMath::Lerp(-1.57f, 1.57f, U); Q = Face(Y, FMath::Lerp(0.10f, 0.95f, T)) + V3(0.012f, 0.f, 0.f); N = V3(1.f, Y > 1.05f ? -0.5f : (Y < -1.05f ? 0.5f : 0.f), 0.f).GetSafeNormal(); B = Caked(Y, Q.Z) - 0.22f; }, 80, 24, 0.024f);
    // Cutting edge in three sections and two end bits, bolted.
    for (int32 K = 0; K < 5; ++K)
    {
        const float Y0 = -1.6f + 0.64f * float(K), Yc = Y0 + 0.32f, X = 0.5f * (Wing(Y0) + Wing(Y0 + 0.64f)), Yaw = FMath::RadiansToDegrees(-FMath::Atan2(Wing(Y0 + 0.64f) - Wing(Y0), 0.64f));
        const bool bEnd = K == 0 || K == 4;
        const FTerraMesh::FScope S(M, V3(X, Yc, 0.10f), FRotator3f(8.f, Yaw, 0.f)), Sd(D, V3(X, Yc, 0.10f), FRotator3f(8.f, Yaw, 0.f));
        M.Mat = ETerraMat::Steel;
        M.Box(V3(0.f, 0.f, bEnd ? 0.02f : 0.f), V3(bEnd ? 0.024f : 0.018f, bEnd ? 0.345f : 0.317f, bEnd ? 0.125f : 0.105f), 0.006f);
        D.Mat = ETerraMat::Frame;
        for (int32 I = 0; I < 4; ++I) { for (float Z : { -0.015f, 0.060f }) { D.Cylinder(V3(0.012f, -0.24f + 0.16f * float(I), Z), V3(bEnd ? 0.027f : 0.021f, -0.24f + 0.16f * float(I), Z), 0.017f, 6, 0.f); } }
    }
    // Back: two box beams that follow the wings, ribs between them.
    M.Mat = ETerraMat::Paint;
    struct FBeam { float T, Hz, Deep; };
    for (const FBeam& B : { FBeam{ 0.13f, 0.115f, 0.115f }, FBeam{ 0.84f, 0.085f, 0.090f } })
    {
        const float Back = B.Deep + 0.065f;
        const V3 L(-Back, 0.f, 0.f);
        M.Strut(Face(-1.05f, B.T) + L, Face(1.05f, B.T) + L, V3(-1.f, 0.f, 0.f), B.Hz, B.Deep, 0.020f);
        for (float S : { -1.f, 1.f })
        {
            M.Strut(Face(S * 1.04f, B.T) + L, Face(S * 1.585f, B.T) + L, V3(-1.f, S * 0.55f, 0.f), B.Hz, B.Deep, 0.020f);
            D.Weld(Face(S * 1.05f, B.T) + V3(-2.f * Back + 0.012f, 0.f, -B.Hz), Face(S * 1.05f, B.T) + V3(-2.f * Back + 0.012f, 0.f, B.Hz), 0.008f);
        }
    }
    for (float Y : { -1.30f, -0.92f, -0.20f, 0.20f, 0.92f, 1.30f })
    {
        const float X = Wing(Y);
        Plate(M, { V2(X - 0.215f, 0.33f), V2(X - 0.29f, 0.36f), V2(X - 0.275f, 0.72f), V2(X - 0.20f, 1.03f), V2(X - 0.14f, 1.03f), V2(X - 0.24f, 0.70f) }, Y, 0.026f);
        D.Mat = ETerraMat::Paint;
        for (float K : { -0.018f, 0.018f }) { D.Weld(V3(X - 0.235f, Y + K, 0.42f), V3(X - 0.235f, Y + K, 0.95f), 0.007f); }
    }
    for (float S : { -1.f, 1.f })
    {
        // End plates with a thick leading edge and wear strip.
        M.Mat = ETerraMat::Paint;
        Plate(M, { V2(0.32f, 0.02f), V2(0.34f, 0.20f), V2(0.18f, 1.24f), V2(0.05f, 1.28f), V2(-0.05f, 0.95f), V2(0.02f, 0.02f) }, S * 1.605f, 0.028f);
        M.Mat = ETerraMat::Steel;
        M.Strut(V3(0.325f, S * 1.605f, 0.12f), V3(0.20f, S * 1.605f, 1.15f), V3(0.f, S, 0.f), 0.020f, 0.024f, 0.006f);
        M.Mat = ETerraMat::Paint;
        M.Slab({ Face(S * 1.60f, 0.90f) + V3(-0.04f, 0.f, 0.02f), Face(S * 1.05f, 0.90f) + V3(-0.04f, 0.f, 0.02f), Face(S * 1.05f, 1.f) + V3(0.03f, 0.f, 0.035f), Face(S * 1.60f, 1.f) + V3(0.03f, 0.f, 0.035f) }, V3(-0.3f, 0.f, 1.f), 0.03f, 0.008f); // stiff corner
        // Brackets: lift rod near the middle, push arm and brace at the ends.
        M.Mat = ETerraMat::Frame;
        for (float K : { -0.060f, 0.060f })
        {
            Plate(M, { V2(-0.19f, 0.36f), V2(-0.33f, 0.48f), V2(-0.35f, 0.56f), V2(-0.32f, 0.64f), V2(-0.21f, 0.76f) }, S * 0.50f + K, 0.028f);
            // Their front ends stay behind the working face, which comes forward with the wing.
            const float Wa = Wing(1.405f + S * K * 1.65f - 0.015f), Wb = Wing(1.33f + S * K * 0.9f - 0.013f);
            Plate(M, { V2(Wa - 0.13f, 0.03f), V2(-0.36f, 0.04f), V2(-0.41f, 0.12f), V2(-0.38f, 0.28f), V2(Wa - 0.25f, 0.40f) }, S * 1.405f + K * 1.65f, 0.030f);
            Plate(M, { V2(Wb - 0.26f, 0.60f), V2(-0.24f, 0.70f), V2(-0.28f, 0.78f), V2(-0.24f, 0.86f), V2(Wb - 0.19f, 0.94f) }, S * 1.33f + K * 0.9f, 0.026f);
        }
        M.Pin(V3(-0.28f, S * 0.50f, 0.56f), 0.095f, 0.034f);
        M.Pin(V3(-0.22f, S * 1.33f, 0.78f), 0.085f, 0.030f);
    }
    // Rock guard on the top edge: bars between two rails, so that the driver sees through.
    M.Mat = ETerraMat::Paint;
    M.Strut(V3(0.055f, -1.10f, 1.385f), V3(0.055f, 1.10f, 1.385f), V3(1.f, 0.f, 0.f), 0.018f, 0.014f, 0.005f);
    M.Strut(V3(0.012f, -1.13f, 1.265f), V3(0.012f, 1.13f, 1.265f), V3(1.f, 0.f, 0.3f), 0.022f, 0.022f, 0.006f);
    for (int32 I = 0; I <= 11; ++I) { const float Y = -1.08f + 0.1964f * float(I); M.Strut(V3(0.012f, Y, 1.26f), V3(0.055f, Y, 1.385f), V3(1.f, 0.f, 0.f), 0.011f, 0.011f, 0.003f); }
    M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { const float Y = FMath::Lerp(-1.5f, 1.5f, U); Q = Face(Y, 0.13f) + V3(-0.268f + 0.13f * T, 0.f, 0.117f); N = V3(0.f, 0.f, 1.f); B = 0.45f; }, 48, 4, 0.030f);
}

// Ripper: heavy beam with a pocket, one shank with wear shroud and tooth. Heights above the tip at rest depth.
static void Ripper(FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Paint;
    M.Prism({ V2(-0.37f, 0.70f), V2(0.f, 0.70f), V2(0.09f, 0.78f), V2(0.09f, 0.98f), V2(0.02f, 1.05f), V2(-0.37f, 1.05f), V2(-0.41f, 1.01f), V2(-0.41f, 0.74f) }, -0.60f, 0.60f, 0.022f);
    for (float S : { -1.f, 1.f })
    {
        M.Slab({ V3(-0.40f, S * 0.605f, 0.72f), V3(0.08f, S * 0.605f, 0.78f), V3(0.08f, S * 0.605f, 0.98f), V3(-0.40f, S * 0.605f, 1.03f) }, V3(0.f, S, 0.f), 0.03f, 0.010f);
        M.Mat = ETerraMat::Frame;
        for (float K : { -0.045f, 0.045f }) { Plate(M, { V2(0.f, 0.70f), V2(0.12f, 0.72f), V2(0.14f, 0.80f), V2(0.05f, 0.88f) }, S * 0.40f + K, 0.024f); Plate(M, { V2(-0.14f, 1.02f), V2(0.03f, 1.02f), V2(0.f, 1.12f), V2(-0.08f, 1.12f) }, S * 0.35f + K, 0.022f); }
        M.Pin(V3(0.06f, S * 0.40f, 0.78f), 0.075f, 0.032f);
        M.Pin(V3(-0.05f, S * 0.35f, 1.05f), 0.07f, 0.028f);
        M.Slab({ V3(-0.46f, S * 0.085f, 0.66f), V3(-0.12f, S * 0.085f, 0.66f), V3(-0.12f, S * 0.085f, 1.10f), V3(-0.46f, S * 0.085f, 1.10f) }, V3(0.f, S, 0.f), 0.035f, 0.010f); // pocket
        M.Mat = ETerraMat::Paint;
        D.Mat = ETerraMat::Paint;
        D.Weld(V3(-0.43f, S * 0.09f, 0.72f), V3(-0.43f, S * 0.09f, 1.03f), 0.009f);
    }
    M.Mat = ETerraMat::Frame;
    M.Prism({ V2(-0.38f, 1.26f), V2(-0.17f, 1.26f), V2(-0.17f, 0.45f), V2(-0.13f, 0.20f), V2(-0.20f, 0.10f), V2(-0.33f, 0.24f), V2(-0.38f, 0.50f) }, -0.045f, 0.045f, 0.014f);
    M.Pin(V3(-0.27f, 0.f, 0.90f), 0.135f, 0.034f);
    D.Mat = ETerraMat::Steel;
    for (float Z : { 0.60f, 1.16f }) { D.Cylinder(V3(-0.27f, -0.05f, Z), V3(-0.27f, 0.05f, Z), 0.026f, 12); }
    M.Mat = ETerraMat::Steel;
    M.Prism({ V2(-0.15f, 0.24f), V2(-0.115f, 0.24f), V2(-0.145f, 0.50f), V2(-0.18f, 0.50f) }, -0.055f, 0.055f, 0.008f);
    M.Prism({ V2(-0.25f, 0.f), V2(-0.12f, 0.17f), V2(-0.13f, 0.30f), V2(-0.21f, 0.16f), V2(-0.30f, 0.04f) }, -0.060f, 0.060f, 0.010f);
}
} // namespace Crawler

void BuildDozer(FTerraVehicleModel& V)
{
    using namespace Crawler;
    V.Track = { true, 1.675f, 0.39f, 0.975f, 0.6f, 0.203f, 0.06f };
    V.Orbit = 8.5f;
    V.ExhaustPart = EPart::Chassis;
    V.Exhaust = V3(0.62f, 0.27f, 2.86f);
    {
        FTerraMesh& M = V.Add(EPart::Chassis);
        FTerraMesh& D = V.Detail();
        for (float S : { -1.f, 1.f }) { TrackFrame(M, D, V.Track, S); }
        Sides(M, D);
        Crawler::Hull(M, D);
        Crawler::Hood(M, D);
        Nose(V, M, D);
        Decks(M, D);
        FWideCab C;
        C.Rear = -1.48f; C.Front = 0.f; C.Half = 0.94f;
        C.Floor = 1.28f; C.Waist = 1.80f; C.Top = 3.02f; C.Screen = 2.06f; C.Guard = 1.27f; // deck below the floor: the door is not cut
        C.Hips = V3(-0.75f, 0.f, 1.95f);
        for (float Z : { 1.32f, 1.56f, 1.80f }) { for (float X : { -0.77f, -0.27f }) { V.Holds.Add({ EPart::Chassis, V3(X, -1.24f, Z) }); } }
        for (const V3& Q : WideCab(V, M, D, C)) { V.Holds.Add({ EPart::Chassis, Q }); }
        for (const V3& Q : { V3(-0.52f, -1.315f, 0.714f), V3(-0.52f, -1.315f, 0.944f), V3(-0.62f, -1.12f, FenderZ), V3(-0.70f, -0.70f, C.Mat()) }) { V.Steps.Add({ EPart::Chassis, Q }); }
        FCockpit P;
        P.Hips = C.Hips; P.Floor = C.Mat(); P.Front = C.Reach(); P.bWheel = false; P.Lever = V3(0.10f, 0.f, 0.035f);
        P.bGauges = false; P.bTablet = true; P.Room = [&](float Z) { return C.Room(Z); }; P.FeetAt = 0.50f; P.FeetWide = 0.082f;
        P.Tablet = V3(0.61f, 0.485f, 0.40f); P.TabletRoll = 9.f; P.Mount = V3(0.66f, 0.56f, 0.13f); // beside the blade, on a stalk from the sill
        V.ViewBack = 0.12f; V.ViewUp = 0.10f; V.ViewWide = 20.f; V.ViewPitch = -27.f;
        const V3 Fore(0.f, 1.f, 0.f), Right(-1.f, 0.f, 0.f), Twist(0.f, 0.f, 1.f); // axes that lean a lever forward, to the right, and turn it to the right
        P.Left = { { ETerraGive::Throttle, Fore, 14.f }, { ETerraGive::Steer, Right, 13.f } };
        P.Right = { { ETerraGive::Tool0, Fore, -14.f }, { ETerraGive::Tool1, Right, 12.f }, { ETerraGive::Tool2, Twist, 14.f }, { ETerraGive::Tool3, Twist, -14.f } };
        Cockpit(V, M, D, P);
        V.Edge = V3::ZeroVector;
    }
    {
        FTerraMesh& M = V.Add(EPart::Arm, 0, 0.55f);
        Arms(M, V.Detail());
    }
    {
        FTerraMesh& M = V.Add(EPart::Blade);
        Crawler::Blade(M, V.Detail());
    }
    {
        FTerraMesh& M = V.Add(EPart::Ripper, 0, 0.f);
        Crawler::Ripper(M, V.Detail());
    }
    for (float S : { -1.f, 1.f })
    {
        V.Rams.Add({ EPart::Chassis, EPart::Blade, V3(1.52f, S * 0.78f, 1.60f), V3(-0.28f, S * 0.50f, 0.56f), 0.062f, 0.72f });
        V.Rams.Add({ EPart::Arm, EPart::Blade, V3(1.70f, S * 1.39f, 0.16f), V3(-0.22f, S * 1.33f, 0.78f), 0.055f, 0.52f });
        V.Rams.Add({ EPart::Chassis, EPart::Ripper, V3(-2.13f, S * 0.35f, 1.03f), V3(-0.05f, S * 0.35f, 1.05f), 0.045f, 0.20f });
        V.Rams.Add({ EPart::Chassis, EPart::Ripper, V3(-2.13f, S * 0.40f, 0.56f), V3(0.06f, S * 0.40f, 0.78f), 0.036f, 0.12f });
    }
}
}
