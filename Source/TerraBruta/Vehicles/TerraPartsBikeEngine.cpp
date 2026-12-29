// Single-cylinder engine of the motocross bike: cases, covers, cylinder, head, throttle body, starter, water lines.
#include "Vehicles/TerraBikeShapes.h"

namespace TerraParts
{
namespace Moto
{
// Round cover on the side of the cases. Out: +1 right, -1 left. Rows: distance from the cases, radius.
static void Cover(FTerraMesh& M, const V3& At, float Out, const TArray<V2>& Rows, int32 Seg = 44)
{
    TArray<V2> P;
    for (const V2& R : Rows) { P.Add(V2(Out * R.X, R.Y)); }
    if (Out < 0.f) { Algo::Reverse(P); }
    const FTerraMesh::FScope S(M, At);
    M.Lathe(P, Seg);
}

void Engine(FTerraMesh& M, FTerraMesh& D)
{
    const V3 Crank(0.085f, 0.f, 0.400f), Clutch(-0.018f, 0.f, 0.412f);
    // Cases in two halves with the joint between them, ribs and mounting bosses.
    const TArray<V2> Case = Rounded({ V2(0.196f, 0.338f), V2(0.200f, 0.430f), V2(0.160f, 0.500f), V2(0.020f, 0.522f), V2(-0.095f, 0.520f), V2(-0.150f, 0.480f), V2(-0.152f, 0.385f), V2(-0.110f, 0.322f), V2(-0.010f, 0.302f), V2(0.150f, 0.302f) }, 0.030f, 6);
    M.Mat = ETerraMat::Steel;
    M.Prism(Case, -0.060f, -0.0012f, 0.005f);
    M.Prism(Case, 0.0012f, 0.066f, 0.005f);
    M.Mat = ETerraMat::Interior;
    { const FTerraMesh::FScope S(M, V3(0.f, 0.f, 0.f)); TArray<V2> In; for (const V2& Q : Case) { In.Add(FMath::Lerp(Q, V2(0.03f, 0.41f), 0.012f)); } M.Prism(In, -0.004f, 0.004f, 0.f); }
    M.Mat = ETerraMat::Steel;
    for (int32 I = 0; I < 4; ++I) { const float X = 0.120f - 0.052f * float(I); M.Box(V3(X, 0.f, 0.3035f), V3(0.0035f, 0.052f, 0.0055f), 0.001f); }
    M.Cylinder(V3(0.192f, -0.040f, 0.352f), V3(0.192f, 0.040f, 0.352f), 0.0140f, 20, 0.002f);
    M.Cylinder(V3(-0.120f, -0.046f, 0.505f), V3(-0.120f, 0.046f, 0.505f), 0.0150f, 20, 0.002f);
    D.Mat = ETerraMat::Chrome;
    for (const V2& Q : { V2(0.176f, 0.455f), V2(0.120f, 0.500f), V2(-0.035f, 0.512f), V2(-0.138f, 0.440f), V2(-0.120f, 0.345f), V2(0.060f, 0.310f), V2(0.160f, 0.314f) }) { D.Cylinder(V3(Q.X, -0.064f, Q.Y), V3(Q.X, -0.058f, Q.Y), 0.0050f, 6, 0.001f); }
    // Right: primary cover, clutch cover with a dished face, water pump, oil filter, filler cap.
    M.Prism(Rounded({ V2(0.176f, 0.340f), V2(0.168f, 0.425f), V2(0.118f, 0.476f), V2(0.020f, 0.502f), V2(-0.072f, 0.494f), V2(-0.112f, 0.435f), V2(-0.104f, 0.355f), V2(-0.045f, 0.314f), V2(0.120f, 0.311f) }, 0.030f, 6), 0.0665f, 0.0900f, 0.006f);
    Cover(M, Clutch + V3(0.f, 0.090f, 0.f), 1.f, { V2(-0.003f, 0.0760f), V2(0.012f, 0.0755f), V2(0.018f, 0.0700f), V2(0.0195f, 0.0600f), V2(0.0165f, 0.0560f), V2(0.0160f, 0.0300f), V2(0.0185f, 0.0265f), V2(0.0190f, 0.f) }, 52);
    Cover(M, V3(0.128f, 0.090f, 0.368f), 1.f, { V2(-0.003f, 0.0320f), V2(0.012f, 0.0310f), V2(0.019f, 0.0250f), V2(0.026f, 0.0150f), V2(0.030f, 0.0140f), V2(0.0305f, 0.f) }, 30);
    Cover(M, V3(0.088f, 0.090f, 0.448f), 1.f, { V2(-0.003f, 0.0250f), V2(0.007f, 0.0245f), V2(0.010f, 0.0210f), V2(0.0105f, 0.f) }, 26);
    M.Mat = ETerraMat::BrakeLamp;
    Cover(M, V3(-0.082f, 0.090f, 0.470f), 1.f, { V2(-0.003f, 0.0135f), V2(0.008f, 0.0130f), V2(0.010f, 0.0110f), V2(0.0105f, 0.f) }, 14);
    D.Mat = ETerraMat::Chrome;
    for (int32 I = 0; I < 7; ++I) { const float A = 2.f * UE_PI * float(I) / 7.f + 0.3f; const V3 P = Clutch + V3(0.0685f * FMath::Cos(A), 0.1075f, 0.0685f * FMath::Sin(A)); D.Cylinder(P, P + V3(0.f, 0.0045f, 0.f), 0.0045f, 6, 0.0008f); }
    for (int32 I = 0; I < 4; ++I) { const float A = 0.5f * UE_PI * float(I) + 0.6f; const V3 P = V3(0.128f, 0.100f, 0.368f) + V3(0.0270f * FMath::Cos(A), 0.f, 0.0270f * FMath::Sin(A)); D.Cylinder(P, P + V3(0.f, 0.0060f, 0.f), 0.0038f, 6, 0.0008f); }
    // Left: ignition cover, sprocket on its shaft, shift shaft, neutral switch.
    M.Mat = ETerraMat::Steel;
    Cover(M, Crank + V3(0.f, -0.060f, 0.f), -1.f, { V2(-0.003f, 0.0740f), V2(0.016f, 0.0730f), V2(0.026f, 0.0660f), V2(0.031f, 0.0540f), V2(0.0285f, 0.0500f), V2(0.0285f, 0.0250f), V2(0.0315f, 0.0220f), V2(0.0320f, 0.f) }, 52);
    D.Mat = ETerraMat::Chrome;
    for (int32 I = 0; I < 6; ++I) { const float A = 2.f * UE_PI * float(I) / 6.f; const V3 P = Crank + V3(0.0685f * FMath::Cos(A), -0.0770f, 0.0685f * FMath::Sin(A)); D.Cylinder(P, P - V3(0.f, 0.0060f, 0.f), 0.0045f, 6, 0.0008f); }
    M.Mat = ETerraMat::Chrome;
    M.Cylinder(V3(Cog.X, -0.058f, Cog.Z), V3(Cog.X, -0.090f, Cog.Z), 0.0110f, 18, 0.001f);
    TArray<V2> Teeth;
    for (int32 I = 0; I < 78; ++I) { const float A = 2.f * UE_PI * float(I) / 78.f, R = FrontCog + ((I % 6) == 0 ? 0.0055f : ((I % 6) == 1 || (I % 6) == 5 ? 0.0010f : -0.0045f)); Teeth.Add(V2(Cog.X + R * FMath::Cos(A), Cog.Z + R * FMath::Sin(A))); }
    M.Prism(Teeth, ChainY - 0.0028f, ChainY + 0.0028f, 0.0006f);
    // Cylinder, head and cam cover, leaning a little forward.
    {
        const FTerraMesh::FScope S(M, V3(0.078f, 0.f, 0.514f), FRotator3f(-5.f, 0.f, 0.f)), Sd(D, V3(0.078f, 0.f, 0.514f), FRotator3f(-5.f, 0.f, 0.f));
        M.Mat = ETerraMat::Steel;
        Flat(M, Oval(0.066f, 0.062f, 0.020f), -0.004f, 0.012f, 0.002f);
        M.Mat = ETerraMat::Frame;
        Flat(M, Oval(0.058f, 0.054f, 0.026f), 0.0125f, 0.094f, 0.003f);
        for (float Z : { 0.030f, 0.046f, 0.062f, 0.078f }) { Flat(M, Oval(0.0605f, 0.0565f, 0.026f), Z - 0.0016f, Z + 0.0016f, 0.0006f); }
        Flat(M, Rounded({ V2(-0.026f, -0.078f), V2(0.030f, -0.078f), V2(0.030f, -0.040f), V2(-0.026f, -0.040f) }, 0.012f), 0.004f, 0.196f, 0.004f); // chain tunnel, left
        M.Mat = ETerraMat::Interior;
        Flat(M, Oval(0.0600f, 0.0560f, 0.024f), 0.0940f, 0.0965f, 0.f); // gasket
        M.Mat = ETerraMat::Frame;
        Flat(M, Oval(0.062f, 0.060f, 0.018f), 0.0965f, 0.120f, 0.003f);
        Flat(M, Oval(0.057f, 0.055f, 0.016f), 0.118f, 0.150f, 0.003f);
        Flat(M, Oval(0.068f, 0.064f, 0.018f), 0.148f, 0.176f, 0.003f);
        M.Mat = ETerraMat::Interior;
        Flat(M, Oval(0.0665f, 0.0625f, 0.017f), 0.176f, 0.1785f, 0.f);
        M.Mat = ETerraMat::BrakeLamp; // cam cover, two humps over the camshafts
        Sweep(M, { V3(-0.030f, -0.062f, 0.188f), V3(-0.030f, 0.f, 0.190f), V3(-0.030f, 0.060f, 0.188f) }, { V3(0.017f, 0.032f, 3.f), V3(0.018f, 0.033f, 3.f), V3(0.017f, 0.032f, 3.f) }, 8, 22, V3(1.f, 0.f, 0.f));
        Sweep(M, { V3(0.034f, -0.062f, 0.188f), V3(0.034f, 0.f, 0.190f), V3(0.034f, 0.060f, 0.188f) }, { V3(0.017f, 0.030f, 3.f), V3(0.018f, 0.031f, 3.f), V3(0.017f, 0.030f, 3.f) }, 8, 22, V3(1.f, 0.f, 0.f));
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(0.060f, 0.004f, 0.128f), V3(0.090f, 0.008f, 0.122f), 0.0270f, 24, 0.003f); // exhaust port
        M.Cylinder(V3(-0.058f, 0.f, 0.134f), V3(-0.078f, 0.f, 0.142f), 0.0270f, 24, 0.002f);     // inlet port
        D.Mat = ETerraMat::Chrome;
        for (float X : { -0.054f, 0.054f }) { for (float Y : { -0.052f, 0.052f }) { D.Cylinder(V3(X, Y, 0.176f), V3(X, Y, 0.187f), 0.0048f, 6, 0.001f); D.Cylinder(V3(X, Y * 1.10f, 0.0115f), V3(X, Y * 1.10f, 0.0185f), 0.0058f, 6, 0.001f); } }
        for (float Y : { -0.020f, 0.028f }) { D.Cylinder(V3(0.086f, Y, 0.146f), V3(0.099f, Y, 0.143f), 0.0045f, 6, 0.001f); }
        M.Mat = ETerraMat::Rubber; // plug cap and lead
        M.Cylinder(V3(0.002f, 0.f, 0.196f), V3(0.002f, 0.f, 0.226f), 0.0110f, 16, 0.003f);
        D.Mat = ETerraMat::Rubber;
        Pipe(D, { V3(0.002f, 0.f, 0.224f), V3(-0.012f, -0.006f, 0.244f), V3(-0.060f, -0.026f, 0.240f), V3(-0.110f, -0.040f, 0.222f) }, 0.0042f, 7, 16);
    }
    // Throttle body between its two rubber boots, injector and plug; starter motor behind the cylinder.
    M.Mat = ETerraMat::Rubber;
    Pipe(M, { V3(0.012f, 0.f, 0.660f), V3(-0.012f, 0.f, 0.670f), V3(-0.036f, 0.f, 0.680f) }, 0.0290f, 22, 5);
    Sweep(M, { V3(-0.088f, 0.f, 0.703f), V3(-0.120f, 0.f, 0.722f), V3(-0.150f, 0.f, 0.752f), V3(-0.160f, 0.f, 0.800f) }, { V3(0.032f, 0.032f, 2.f), V3(0.035f, 0.036f, 2.f), V3(0.040f, 0.044f, 2.2f), V3(0.046f, 0.052f, 2.4f) }, 12, 24);
    for (float K : { 0.10f, 0.92f }) { const V3 A = FMath::Lerp(V3(0.012f, 0.f, 0.660f), V3(-0.036f, 0.f, 0.680f), K), B = A + V3(-0.0060f, 0.f, 0.0025f); D.Mat = ETerraMat::Chrome; D.Cylinder(A, B, 0.0305f, 24, 0.0006f); }
    M.Mat = ETerraMat::Frame;
    M.Cylinder(V3(-0.034f, 0.f, 0.679f), V3(-0.090f, 0.f, 0.704f), 0.0300f, 28, 0.003f);
    M.Cylinder(V3(-0.060f, -0.046f, 0.690f), V3(-0.060f, 0.040f, 0.690f), 0.0130f, 18, 0.002f);
    M.Mat = ETerraMat::Interior;
    M.Box(V3(-0.060f, 0.046f, 0.692f), V3(0.017f, 0.012f, 0.020f), 0.004f);
    M.Cylinder(V3(-0.050f, 0.010f, 0.712f), V3(-0.030f, 0.010f, 0.756f), 0.0100f, 14, 0.002f);
    M.Mat = ETerraMat::Steel;
    M.Cylinder(V3(-0.038f, -0.050f, 0.548f), V3(-0.038f, 0.052f, 0.548f), 0.0245f, 26, 0.004f);
    // Water: from the pump up to the head by way of the radiators; breather and wiring.
    D.Mat = ETerraMat::Rubber;
    Pipe(D, { V3(0.135f, 0.112f, 0.385f), V3(0.175f, 0.112f, 0.420f), V3(0.206f, 0.108f, 0.520f), V3(0.236f, 0.110f, 0.630f) }, 0.0095f, 10, 18);
    for (float S : { -1.f, 1.f }) { Pipe(D, { V3(0.112f, S * 0.045f, 0.672f), V3(0.150f, S * 0.074f, 0.712f), V3(0.190f, S * 0.092f, 0.780f), V3(0.212f, S * 0.100f, 0.835f) }, 0.0095f, 10, 16); }
    Pipe(D, { V3(0.236f, -0.085f, 0.632f), V3(0.246f, -0.030f, 0.612f), V3(0.222f, 0.050f, 0.600f), V3(0.232f, 0.095f, 0.630f) }, 0.0085f, 9, 16);
    Pipe(D, { V3(-0.100f, -0.034f, 0.520f), V3(-0.098f, -0.066f, 0.570f), V3(-0.080f, -0.078f, 0.660f), V3(-0.090f, -0.070f, 0.770f) }, 0.0050f, 8, 16);
    Pipe(D, { V3(-0.128f, -0.060f, 0.470f), V3(-0.150f, -0.078f, 0.520f), V3(-0.130f, -0.084f, 0.620f), V3(-0.110f, -0.080f, 0.760f) }, 0.0036f, 7, 16);
    // Oil and earth on the cases.
    M.Mud([](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-0.10f, 0.17f, U), 0.0905f, FMath::Lerp(0.318f, 0.400f, T)); N = V3(0.f, 1.f, 0.f); B = -0.05f - 0.55f * T; }, 26, 9, 0.004f);
}
}
}