// Inside of the cabs: door trims, covers of the pillars, wheel housings, lining of the walls and the panel over the windscreen.
#include "Vehicles/TerraVehicleParts.h"

namespace TerraParts
{
namespace
{
// Moulded door panel: roll under the window, armrest, pocket and latch. X0..X1 along the door, Y its inner face.
void DoorTrim(FTerraMesh& M, FTerraMesh& D, float X0, float X1, float Z0, float Z1, float Y, float S)
{
    const float Xm = 0.5f * (X0 + X1), Hx = 0.5f * (X1 - X0), Arm = Z1 - 0.15f, Low = FMath::Max(Z0, Z1 - 0.50f);
    const auto P = [&](float X, float In, float Z) { return V3(X, S * (Y - In), Z); };
    M.Mat = ETerraMat::Interior;
    M.Box(P(Xm, 0.014f, Z1 - 0.028f), V3(Hx - 0.02f, 0.022f, 0.022f), 0.012f);
    M.Box(P(Xm, 0.040f, Arm), V3(Hx * 0.62f, 0.038f, 0.024f), 0.016f);
    M.Mat = ETerraMat::Rubber;
    M.Box(P(Xm, 0.040f, Arm + 0.024f), V3(Hx * 0.56f, 0.030f, 0.004f), 0.003f); // soft top of the armrest
    M.Mat = ETerraMat::Interior;
    M.Box(P(Xm - 0.02f, 0.034f, Low + 0.075f), V3(Hx * 0.56f, 0.030f, 0.060f), 0.014f);
    M.Mat = ETerraMat::Rubber;
    M.Box(P(Xm - 0.02f, 0.034f, Low + 0.1355f), V3(Hx * 0.52f, 0.022f, 0.002f), 0.f);
    D.Mat = ETerraMat::Chrome;
    D.Tube({ P(X0 + 0.10f, 0.02f, Arm + 0.060f), P(X0 + 0.10f, 0.050f, Arm + 0.062f), P(X0 + 0.20f, 0.050f, Arm + 0.062f) }, 0.007f, 8);
    D.Mat = ETerraMat::Frame;
    for (float X : { X0 + 0.05f, X1 - 0.05f }) { for (float Z : { Low + 0.03f, Arm - 0.04f }) { D.Cylinder(P(X, -0.002f, Z), P(X, 0.006f, Z), 0.008f, 10, 0.002f); } }
}
}

void Overhead(FTerraMesh& M, FTerraMesh& D, float X, float Y0, float Half, float Z)
{
    M.Mat = ETerraMat::Interior;
    M.Prism({ V2(X - 0.30f, Z), V2(X - 0.02f, Z), V2(X - 0.02f, Z - 0.075f), V2(X - 0.07f, Z - 0.085f), V2(X - 0.28f, Z - 0.030f) }, Y0 - Half, Y0 + Half, 0.012f);
    const V3 At(X - 0.175f, Y0, Z - 0.0575f);
    const FTerraMesh::FScope Sm(M, At, FRotator3f(-14.7f, 0.f, 0.f)), Sd(D, At, FRotator3f(-14.7f, 0.f, 0.f)); // Z points up into the panel
    M.Mat = ETerraMat::Rubber;
    M.Box(V3(0.f, 0.f, -0.002f), V3(0.030f, 0.092f, 0.006f), 0.003f); // radio
    M.Mat = ETerraMat::Accent;
    M.Box(V3(0.f, -Half * 0.62f, -0.002f), V3(0.024f, 0.050f, 0.005f), 0.004f); // lamp
    D.Mat = ETerraMat::Chrome;
    for (float Y : { -0.070f, 0.070f }) { D.Cylinder(V3(0.f, Y, -0.006f), V3(0.f, Y, -0.020f), 0.011f, 14, 0.002f); }
    D.Mat = ETerraMat::Accent;
    D.Box(V3(0.006f, 0.f, -0.0085f), V3(0.010f, 0.044f, 0.001f), 0.f);
    D.Mat = ETerraMat::Rubber;
    for (int32 I = 0; I < 4; ++I) { D.Box(V3(0.f, Half * 0.44f + 0.034f * float(I), -0.004f), V3(0.016f, 0.012f, 0.006f), 0.003f); }
    M.Mat = ETerraMat::Rubber;
    M.Cylinder(V3(0.142f, -Half * 0.85f, -0.012f), V3(0.142f, Half * 0.85f, -0.012f), 0.016f, 12, 0.003f); // rolled sun blind
}

void LineWideCab(FTerraMesh& M, FTerraMesh& D, FTerraMesh& Door, const FWideCab& C, TFunctionRef<V3(float, float, float)> Side, TFunctionRef<float(float)> Front)
{
    const float Xr = C.Rear, Xq = C.Front - 0.44f, Xd = Xr + 0.13f, Zs = C.Waist + 0.16f, Zt = C.Top - 0.10f, Notch = C.Guard + 0.05f, Xt = Front(C.Top);
    const float In = C.Half - 0.048f, Mat = C.Mat(), Yf = C.Half - 0.17f, Yb = C.Half - 0.10f;
    for (float S : { -1.f, 1.f })
    {
        const V3 Off(0.f, S, 0.f);
        FTerraMesh& Dm = S < 0.f ? Door : M;
        M.Mat = Dm.Mat = ETerraMat::Interior;
        // Whole inner face of the door, then the panel ahead of it.
        Dm.Prism({ V2(Xd + 0.01f, C.Floor + 0.04f), V2(Xd + 0.33f, C.Floor + 0.04f), V2(Xd + 0.50f, Notch), V2(Xq - 0.015f, Notch), V2(Xq - 0.015f, Zs - 0.005f), V2(Xd + 0.01f, Zs - 0.005f) }, S * (In - 0.012f), S * In, 0.004f);
        const auto Q = [&](float X, float Z) { return Side(X, Z, S) - Off * 0.058f; };
        M.Slab({ Q(Xq - 0.012f, C.Floor + 0.06f), Q(C.Front - 0.07f, C.Floor + 0.06f), Q(C.Front - 0.07f, C.Screen - 0.008f), Q(Xq - 0.012f, C.Screen - 0.008f) }, Off, 0.012f, 0.004f);
        // Covers of the pillars and of the roof rail.
        const auto Cover = [&](const V3& A, const V3& B, const V3& Out, float Half) { const V3 Inward = -Out.GetSafeNormal() * 0.052f; M.Strut(A + Inward, B + Inward, Out, Half, 0.007f, 0.004f); };
        Cover(Side(Xr + 0.05f, C.Floor, S), Side(Xr + 0.05f, C.Waist, S), Off, 0.066f);
        Cover(Side(Xr + 0.05f, C.Waist - 0.02f, S), Side(Xr + 0.09f, C.Top, S), Off, 0.066f);
        Cover(Side(C.Front - 0.05f, C.Screen - 0.03f, S), Side(Xt - 0.05f, C.Top, S), V3(0.6f, S, 0.f), 0.052f);
        Cover(Side(Xr + 0.04f, C.Top - 0.04f, S), Side(Xt - 0.02f, C.Top - 0.04f, S), Off, 0.057f);
        for (const float X : { Xd + 0.04f, Xq - 0.04f }) // uprights of the door
        {
            const V3 A = Side(X, Zs - 0.02f, S) - Off * 0.020f, B = Side(X == Xd + 0.04f ? Xd + 0.05f : X, Zt, S) - Off * 0.020f;
            Dm.Strut(A, B, Off, 0.035f, 0.006f, 0.003f);
        }
        DoorTrim(Dm, S < 0.f ? Door : D, Xd + 0.02f, Xq - 0.02f, FMath::Max(Notch, C.Floor + 0.12f), Zs, In - 0.012f, S);
        // Housing over the wheel or track, where the door is cut away.
        if (Notch > Mat + 0.04f)
        {
            M.Mat = ETerraMat::Interior;
            M.Prism({ V2(Xd + 0.30f, C.Floor + 0.04f), V2(C.Front - 0.05f, C.Floor + 0.04f), V2(C.Front - 0.05f, Notch + 0.012f), V2(Xd + 0.49f, Notch + 0.012f) }, S * (In - 0.16f), S * (In + 0.02f), 0.020f);
        }
        // Grab handle on the front pillar.
        D.Mat = ETerraMat::Rubber;
        const V3 Ga = Side(C.Front - 0.11f, C.Screen + 0.16f, S) - Off * 0.05f, Gb = Side(Front(C.Screen + 0.42f) - 0.11f, C.Screen + 0.42f, S) - Off * 0.05f;
        D.Tube({ Ga, Ga - Off * 0.045f + V3(0.f, 0.f, 0.03f), Gb - Off * 0.045f - V3(0.f, 0.f, 0.03f), Gb }, 0.011f, 8);
    }
    M.Mat = ETerraMat::Interior;
    M.Box(V3(Xr + 0.058f, 0.f, 0.5f * (C.Floor + Zs) + 0.02f), V3(0.007f, Yb - 0.03f, 0.5f * (Zs - C.Floor) - 0.03f), 0.004f);           // rear wall
    M.Box(V3(C.Front - 0.058f, 0.f, 0.5f * (C.Floor + C.Screen)), V3(0.007f, Yf - 0.01f, 0.5f * (C.Screen - C.Floor) - 0.03f), 0.004f); // front wall
    M.Box(V3(C.Front - 0.035f, 0.f, C.Screen - 0.002f), V3(0.045f, Yf, 0.007f), 0.004f);                                                  // sill of the windscreen
    for (float X : { Xr + 0.10f, Xt - 0.06f }) { M.Box(V3(X, 0.f, C.Top - 0.055f), V3(0.052f, C.Half - 0.18f, 0.052f), 0.018f); }        // cross members of the roof
    D.Mat = ETerraMat::Rubber; // storage net on the rear wall
    for (int32 I = 0; I < 5; ++I) { D.Tube({ V3(Xr + 0.070f, -0.44f + 0.05f * float(I), Zs - 0.40f), V3(Xr + 0.085f, -0.42f + 0.05f * float(I), Zs - 0.14f) }, 0.0025f, 5); }
    for (int32 I = 0; I < 4; ++I) { D.Tube({ V3(Xr + 0.075f, -0.46f, Zs - 0.38f + 0.075f * float(I)), V3(Xr + 0.075f, -0.22f, Zs - 0.38f + 0.075f * float(I)) }, 0.0025f, 5); }
    Overhead(M, D, Xt + 0.02f, C.Hips.Y, FMath::Min(0.52f, C.Half - 0.26f), C.Top - 0.012f);
}
}
