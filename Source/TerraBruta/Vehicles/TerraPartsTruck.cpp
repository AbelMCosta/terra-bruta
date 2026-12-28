// Articulated hauler of the 30 t class, 6x6: 10.1 m long, 3.0 m wide, 3.5 m high.
#include "Vehicles/TerraVehicleParts.h"

using terra::EPart;

namespace TerraParts
{
namespace Hauler
{
constexpr float WheelR = 0.83f, WheelW = 0.72f, Tail = -0.85f, Head = 4.30f, HeadLow = 3.90f, WallTop = 2.12f, Pivot = 1.30f;

// Bonnet cross-section at x: crown height, half width of the flat top, half width of the flank, lower edge.
struct FBonnet { float X, Top, Flat, Side, Low; };
static const FBonnet Rows[] = { { 2.94f, 2.44f, 0.84f, 1.03f, 1.88f }, { 3.55f, 2.36f, 0.83f, 1.04f, 1.88f }, { 3.80f, 2.32f, 0.82f, 1.045f, 1.80f }, { 4.12f, 2.27f, 0.82f, 1.05f, 1.42f }, { 4.35f, 2.23f, 0.81f, 1.05f, 1.18f },
                                { 4.85f, 2.14f, 0.79f, 1.045f, 1.14f }, { 5.08f, 2.085f, 0.775f, 1.03f, 1.14f }, { 5.22f, 2.025f, 0.75f, 1.01f, 1.14f }, { 5.32f, 1.945f, 0.715f, 0.975f, 1.14f }, { 5.385f, 1.85f, 0.675f, 0.935f, 1.14f }, { 5.415f, 1.77f, 0.64f, 0.90f, 1.14f } };

static TArray<V3> Ring(const FBonnet& B) // 15 points, left skirt over the crown to the right skirt
{
    const float Zs = B.Top - 0.40f;
    const V2 Half[] = { V2(B.Side - 0.02f, B.Low), V2(B.Side, B.Low + 0.04f), V2(B.Side, FMath::Max(Zs, B.Low + 0.06f)), V2(B.Side - 0.035f, FMath::Max(Zs + 0.06f, B.Low + 0.10f)),
                        V2(B.Flat + 0.07f, B.Top - 0.055f), V2(B.Flat, B.Top - 0.005f), V2(B.Flat * 0.5f, B.Top + 0.022f), V2(0.f, B.Top + 0.030f) };
    TArray<V3> R;
    for (const V2& Q : Half) { R.Add(V3(B.X, -Q.X, Q.Y)); }
    for (int32 I = 6; I >= 0; --I) { R.Add(V3(B.X, Half[I].X, Half[I].Y)); }
    return R;
}

static V3 OnBonnet(float X, int32 K, float Along, const V3& Lift) // between ring points K and K + 1
{
    int32 I = 0;
    while (I < int32(UE_ARRAY_COUNT(Rows)) - 2 && Rows[I + 1].X < X) { ++I; }
    const float T = (X - Rows[I].X) / (Rows[I + 1].X - Rows[I].X);
    const TArray<V3> A = Ring(Rows[I]), B = Ring(Rows[I + 1]);
    return FMath::Lerp(FMath::Lerp(A[K], B[K], T), FMath::Lerp(A[K + 1], B[K + 1], T), Along) + Lift;
}

} // namespace Hauler

// Dark louvred panel let into a surface: A-B lower edge, C above B, E above A.
void Louvres(FTerraMesh& M, FTerraMesh& D, const V3& A, const V3& B, const V3& C, const V3& E, const V3& Out, int32 Slats)
{
    M.Mat = ETerraMat::Frame;
    M.Slab({ A, B, C, E }, Out, 0.04f, 0.008f);
    M.Mat = ETerraMat::Interior;
    auto P = [&](float U, float W, float H) { return FMath::Lerp(FMath::Lerp(A, B, U), FMath::Lerp(E, C, U), W) + Out * H; };
    M.Slab({ P(0.035f, 0.10f, 0.003f), P(0.965f, 0.10f, 0.003f), P(0.965f, 0.90f, 0.003f), P(0.035f, 0.90f, 0.003f) }, Out, 0.01f, 0.f);
    D.Mat = ETerraMat::Frame;
    for (int32 I = 0; I < Slats; ++I)
    {
        const float W = FMath::Lerp(0.14f, 0.86f, (float(I) + 0.5f) / float(Slats));
        D.Strut(P(0.045f, W, 0.012f), P(0.955f, W, 0.012f), Out + (E - A).GetSafeNormal() * 0.6f, 0.30f * (E - A).Size() / float(Slats), 0.006f, 0.f);
    }
}

namespace Hauler
{
static void Bonnet(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D)
{
    M.Mat = ETerraMat::Paint;
    TArray<V3> G;
    for (const FBonnet& B : Rows) { G.Append(Ring(B)); }
    M.Skin(G, 15, V3(4.1f, 0.f, 1.5f));
    M.Slab(Ring(Rows[UE_ARRAY_COUNT(Rows) - 1]), V3(1.f, 0.f, 0.f), 0.03f, 0.004f);
    // Raised centre between the grilles that runs out towards the nose, and a pressed crease along each flank.
    {
        TArray<V3> Hump;
        for (const V2& Q : { V2(3.10f, 0.040f), V2(3.95f, 0.040f), V2(4.18f, 0.40f), V2(4.80f, 0.34f), V2(5.02f, 0.24f) }) { Hump.Add(V3(Q.X, -Q.Y, OnBonnet(Q.X, 6, 0.5f, V3::ZeroVector).Z + 0.034f)); }
        for (int32 I = 4; I >= 0; --I) { Hump.Add(V3(Hump[I].X, -Hump[I].Y, Hump[I].Z)); }
        for (int32 I = 0; I < 4; ++I) { const V3 Q[4] = { Hump[I], Hump[I + 1], Hump[8 - I], Hump[9 - I] }; M.Slab({ Q[0], Q[1], Q[2], Q[3] }, V3(0.1f, 0.f, 1.f), 0.045f, I == 0 ? 0.004f : 0.012f); }
        for (int32 K : { 2, 11 }) { M.Strut(OnBonnet(4.40f, K, 0.55f, V3::ZeroVector), OnBonnet(5.18f, K, 0.55f, V3::ZeroVector), V3(0.f, K == 2 ? -1.f : 1.f, 0.2f), 0.035f, 0.014f, 0.008f); }
        M.Slab({ V3(5.425f, -0.94f, 1.775f), V3(5.425f, 0.94f, 1.775f), V3(5.425f, 0.80f, 1.86f), V3(5.425f, -0.80f, 1.86f) }, V3(1.f, 0.f, 0.3f), 0.06f, 0.018f); // brow over the lamps
        M.Slab({ V3(5.43f, -0.94f, 1.135f), V3(5.43f, 0.94f, 1.135f), V3(5.43f, 0.94f, 1.185f), V3(5.43f, -0.94f, 1.185f) }, V3(1.f, 0.f, 0.f), 0.06f, 0.012f); // chin
        for (float S : { -1.f, 1.f }) { M.Strut(V3(5.44f, S * 0.605f, 1.17f), V3(5.44f, S * 0.605f, 1.79f), V3(1.f, 0.f, 0.f), 0.022f, 0.026f, 0.008f); }
    }
    // Split lines of the tilting bonnet.
    D.Mat = ETerraMat::Interior;
    for (float X : { 2.99f, 4.62f })
    {
        TArray<V3> Line;
        for (int32 K = 0; K < 14; ++K) { Line.Add(OnBonnet(X, K, 0.f, V3::ZeroVector)); }
        Line.Add(OnBonnet(X, 13, 1.f, V3::ZeroVector));
        D.Tube(Line, 0.008f, 4);
    }
    // Air grilles: top, both flanks, nose.
    const V3 Up = V3(0.10f, 0.f, 1.f).GetSafeNormal(), Lift(0.f, 0.f, 0.030f);
    for (float S : { -1.f, 1.f })
    {
        auto Top = [&](float X, float Y) { const V3 A = OnBonnet(X, 5, 0.f, Lift), B = OnBonnet(X, 7, 0.f, Lift); return V3(X, S * Y, FMath::Lerp(B.Z, A.Z, Y / FMath::Abs(A.Y)) - 0.004f); };
        Louvres(M, D, Top(3.98f, 0.06f), Top(3.98f, 0.70f), Top(3.22f, 0.70f), Top(3.22f, 0.06f), Up, 9);
        const int32 K = S < 0.f ? 3 : 10;
        const float A0 = S < 0.f ? 0.12f : 0.88f, A1 = 1.f - A0;
        const V3 Out = V3(0.05f, S * 0.90f, 0.42f).GetSafeNormal(), L = Out * 0.016f;
        Louvres(M, D, OnBonnet(3.20f, K, A0, L), OnBonnet(4.42f, K, A0, L), OnBonnet(4.42f, K, A1, L), OnBonnet(3.20f, K, A1, L), Out, 5);
        // Engine side cover with latches.
        M.Mat = ETerraMat::Paint;
        M.Slab({ V3(4.24f, S * 1.066f, 1.42f), V3(4.94f, S * 1.056f, 1.30f), V3(4.94f, S * 1.056f, 1.66f), V3(4.24f, S * 1.066f, 1.76f) }, V3(0.f, S, 0.f), 0.02f, 0.010f);
        D.Mat = ETerraMat::Frame;
        for (float X : { 4.36f, 4.82f }) { D.Box(V3(X, S * 1.070f, 1.62f), V3(0.045f, 0.010f, 0.022f), 0.006f); }
        // Headlights set into the shoulders of the nose.
        M.Mat = ETerraMat::Frame;
        M.Slab({ V3(5.425f, S * 0.62f, 1.38f), V3(5.425f, S * 0.905f, 1.38f), V3(5.425f, S * 0.885f, 1.70f), V3(5.425f, S * 0.62f, 1.76f) }, V3(1.f, 0.f, 0.f), 0.06f, 0.012f);
        Lamp(M, V3(5.435f, S * 0.765f, 1.62f), 0.f, 0.085f, false);
        Lamp(M, V3(5.435f, S * 0.765f, 1.46f), 0.f, 0.055f, false);
        V.Lamps.Add({ EPart::Chassis, V3(5.50f, S * 0.765f, 1.60f), -2.f });
        Name(M, TEXT("V\u00D4V\u00D4 30T"), V3(4.59f, S * 1.068f, 1.49f), S, 0.085f);
    }
    Louvres(M, D, V3(5.43f, -0.57f, 1.20f), V3(5.43f, 0.57f, 1.20f), V3(5.43f, 0.55f, 1.74f), V3(5.43f, -0.55f, 1.74f), V3(1.f, 0.f, 0.f), 7);

    // Bumper: heavy cast beam with cropped ends, step, tow eyes and a skid plate beneath.
    M.Mat = ETerraMat::Frame;
    G.Reset();
    for (const V2& E : { V2(-1.46f, 0.36f), V2(-1.36f, 0.16f), V2(-1.02f, 0.02f), V2(1.02f, 0.02f), V2(1.36f, 0.16f), V2(1.46f, 0.36f) })
    {
        const float X = 5.53f - E.Y;
        for (const V2& Q : { V2(4.55f, 1.12f), V2(X - 0.05f, 1.12f), V2(X, 1.07f), V2(X, 0.80f), V2(X - 0.10f, 0.68f), V2(4.55f, 0.68f), V2(4.55f, 1.12f) }) { G.Add(V3(Q.X, E.X, Q.Y)); }
    }
    M.Skin(G, 7, V3(4.95f, 0.f, 0.9f));
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Frame;
        M.Slab({ V3(4.55f, S * 1.46f, 0.68f), V3(5.07f, S * 1.46f, 0.68f), V3(5.17f, S * 1.46f, 0.80f), V3(5.17f, S * 1.46f, 1.07f), V3(5.12f, S * 1.46f, 1.12f), V3(4.55f, S * 1.46f, 1.12f) }, V3(0.f, S, 0.f), 0.02f, 0.006f);
        M.Slab({ V3(3.95f, S * 0.55f, 0.62f), V3(4.60f, S * 0.55f, 0.66f), V3(4.60f, S * 0.55f, 1.20f), V3(3.95f, S * 0.55f, 1.20f) }, V3(0.f, S, 0.f), 0.05f, 0.012f);
        M.Mat = ETerraMat::Steel;
        M.Tube({ V3(5.50f, S * 0.42f, 0.98f), V3(5.61f, S * 0.42f, 0.96f), V3(5.61f, S * 0.42f, 0.86f), V3(5.50f, S * 0.42f, 0.84f) }, 0.026f, 8);
        D.Mat = ETerraMat::Steel;
        for (float X : { 4.72f, 4.92f }) { D.Bolts(V3(X, S * 1.462f, 0.9f), 0.f, 1, 0.022f, S); }
        D.Mat = ETerraMat::Frame;
        D.Box(V3(5.10f, S * 1.20f, 1.128f), V3(0.16f, 0.14f, 0.012f), 0.004f);
    }
    M.Mat = ETerraMat::Frame;
    M.Slab({ V3(5.35f, -0.60f, 0.69f), V3(5.35f, 0.60f, 0.69f), V3(3.90f, 0.60f, 0.56f), V3(3.90f, -0.60f, 0.56f) }, V3(0.f, 0.f, -1.f), 0.03f, 0.008f);
    M.Mud([](float U, float T, V3& Q, V3& N, float& B)
    {
        const float Y = FMath::Lerp(-1.40f, 1.40f, U), E = FMath::Max(0.f, FMath::Abs(Y) - 1.02f);
        Q = V3(5.51f - 0.41f * E, Y, FMath::Lerp(0.80f, 1.07f, T)); N = V3(1.f, 0.f, 0.f); B = 0.10f - 0.7f * T;
    }, 40, 6, 0.018f);
}

// Mudguard: deep pressing over the wheel, flat walkway on top, running down in front to the bumper.
static void Guard(FTerraMesh& M, FTerraMesh& D, float S)
{
    TArray<V2> Out = { V2(1.86f, 1.10f), V2(1.90f, 1.48f), V2(2.10f, 1.77f), V2(2.34f, 1.89f), V2(3.42f, 1.89f), V2(3.76f, 1.77f), V2(4.02f, 1.48f), V2(4.13f, 1.16f), V2(4.15f, 0.92f) };
    for (int32 Pass = 0; Pass < 2; ++Pass) // corners cut twice: pressed steel has round bends
    {
        TArray<V2> R = { Out[0] };
        for (int32 I = 0; I + 1 < Out.Num(); ++I) { R.Add(FMath::Lerp(Out[I], Out[I + 1], 0.25f)); R.Add(FMath::Lerp(Out[I], Out[I + 1], 0.75f)); }
        R.Add(Out.Last());
        Out = R;
    }
    TArray<V2> In;
    for (int32 I = 0; I <= 20; ++I) // follows the tyre with room for the suspension
    {
        const float A = FMath::DegreesToRadians(FMath::Lerp(-2.f, 172.f, float(I) / 20.f));
        In.Add(V2(2.9f + FMath::Cos(A) * 1.0f, 0.86f + FMath::Sin(A) * 0.97f));
    }
    constexpr int32 Steps = 32, Cols = 7;
    TArray<V3> G, Under, Over;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float T = float(I) / float(Steps), F = T * 20.f, Fo = (1.f - T) * float(Out.Num() - 1);
        const int32 K = FMath::Min(19, FMath::FloorToInt32(F)), Ko = FMath::Min(Out.Num() - 2, FMath::FloorToInt32(Fo));
        const V2 A = FMath::Lerp(In[K], In[K + 1], F - float(K)), B = FMath::Lerp(Out[Ko], Out[Ko + 1], Fo - float(Ko)), C = FMath::Lerp(A, B, 0.45f);
        const V2 Dn = (A - B).GetSafeNormal() * 0.045f;
        const V3 Row[Cols] = { V3(A.X, S * 0.76f, A.Y), V3(A.X, S * 1.455f, A.Y), V3(A.X - Dn.X * 0.6f, S * 1.49f, A.Y - Dn.Y * 0.6f), V3(C.X, S * 1.495f, C.Y), V3(B.X + Dn.X, S * 1.475f, B.Y + Dn.Y), V3(B.X, S * 1.43f, B.Y), V3(B.X, S * 0.95f, B.Y) };
        for (int32 J = 0; J < Cols; ++J) { G.Add(Row[J]); if (J < 2) { Under.Add(Row[J]); } if (J > 0) { Over.Add(Row[J]); } }
    }
    M.Mat = ETerraMat::Frame; // undersealed arch
    M.Skin(Under, 2, V3(2.9f, S * 1.1f, 0.86f), false);
    M.Mat = ETerraMat::Paint;
    M.Skin(Over, Cols - 1, V3(2.9f, S * 1.1f, 1.2f));
    for (int32 I : { 0, Steps }) { M.Slab({ G[I * Cols], G[I * Cols + 1], G[I * Cols + 5], G[I * Cols + 6] }, V3(I == 0 ? 0.f : -1.f, 0.f, -1.f), 0.01f, 0.f); }
    TArray<V3> Lip; // rubber edge that widens the guard over the tyre
    for (int32 I = 0; I <= Steps; ++I) { Lip.Add(G[I * Cols + 2] + V3(0.f, S * 0.006f, 0.f)); }
    M.Mat = ETerraMat::Rubber;
    M.Tube(Lip, 0.024f, 6);
    // Step down to the bumper, with an open tread and a bracket.
    M.Mat = ETerraMat::Frame;
    M.Box(V3(4.36f, S * 1.24f, 1.12f), V3(0.22f, 0.20f, 0.022f), 0.008f);
    M.Strut(V3(4.20f, S * 1.02f, 0.80f), V3(4.52f, S * 1.02f, 1.08f), V3(0.f, S, 0.f), 0.05f, 0.03f, 0.010f);
    for (int32 I = 0; I < 5; ++I) { D.Mat = ETerraMat::Frame; D.Box(V3(4.20f + 0.08f * float(I), S * 1.24f, 1.147f), V3(0.012f, 0.17f, 0.007f), 0.002f); }
    // Stiffening bead pressed into the outer face.
    TArray<V3> Bead;
    for (int32 I = 3; I <= Steps - 3; ++I) { Bead.Add(FMath::Lerp(G[I * Cols + 3], G[I * Cols + 4], 0.35f)); }
    M.Mat = ETerraMat::Paint;
    M.Tube(Bead, 0.012f, 6);
    D.Mat = ETerraMat::Frame; // anti-slip tread on the walkway
    D.Box(V3(2.88f, S * 1.26f, 1.893f), V3(0.52f, 0.15f, 0.006f), 0.002f);
    for (int32 I = 0; I < 11; ++I) { D.Box(V3(2.43f + 0.09f * float(I), S * 1.26f, 1.902f), V3(0.012f, 0.13f, 0.006f), 0.002f); }
    M.Mat = ETerraMat::Frame;
    Rail(M, { V3(2.50f, S * 1.43f, 1.88f), V3(2.50f, S * 1.43f, 2.42f), V3(3.42f, S * 1.43f, 2.38f), V3(3.42f, S * 1.43f, 1.88f) }, 0.017f);
    M.Mud([&](float U, float T, V3& Q, V3& N, float& B)
    {
        const float F = U * float(Steps);
        const int32 I = FMath::Min(Steps - 1, FMath::FloorToInt32(F)), K = 1 + FMath::Min(2, FMath::FloorToInt32(T * 3.f));
        const float Fi = F - float(I), Fk = T * 3.f - float(K - 1);
        Q = FMath::Lerp(FMath::Lerp(G[I * Cols + K], G[I * Cols + K + 1], Fk), FMath::Lerp(G[(I + 1) * Cols + K], G[(I + 1) * Cols + K + 1], Fk), Fi);
        N = V3(0.f, S, 0.f); B = 0.55f - 0.55f * T - 0.62f * (Q.Z - 1.1f);
    }, 64, 9, 0.020f);
    M.Mat = ETerraMat::Rubber; // flap
    M.Box(V3(1.875f, S * 1.12f, 0.92f), V3(0.012f, 0.30f, 0.24f), 0.004f);
}

static TArray<V2> Section(float Floor, float Top, float Out) // half section (y, z); Out: plate thickness added outside
{
    const float Z1 = FMath::Max(Floor + 0.02f, 0.48f);
    return { V2(0.f, Floor - Out), V2(TerraTruckHalf(Floor) + 0.2f * Out, Floor - Out), V2(TerraTruckHalf(Z1) + 0.8f * Out, Z1 - 0.5f * Out), V2(TerraTruckHalf(0.92f) + Out, 0.92f - 0.6f * Out), V2(TerraTruckHalf(Top) + Out, Top) };
}

static float FrontX(float Z) { return FMath::Lerp(HeadLow, Head, FMath::Clamp((Z - 0.1f) / 0.9f, 0.f, 1.f)); }

static void Bed(FTerraMesh& M, FTerraMesh& D)
{
    // Stations along the body: rising chute, level run, front wall leaning forward.
    struct FAt { float X, Top; };
    const FAt At[] = { { Tail, 1.02f }, { Tail + 0.25f, 1.28f }, { Tail + 0.75f, 1.62f }, { 0.05f, 1.68f }, { 0.60f, TerraTruckTop }, { 1.90f, TerraTruckTop }, { 3.10f, TerraTruckTop }, { HeadLow, TerraTruckTop } };
    constexpr int32 Num = UE_ARRAY_COUNT(At);
    for (float Out : { 0.f, 0.040f })
    {
        TArray<V3> G, W;
        for (int32 I = 0; I < Num; ++I)
        {
            const TArray<V2> Q = Section(TerraTruckFloor + TerraTruckRise(At[I].X), At[I].Top, Out);
            for (int32 K = -4; K <= 4; ++K)
            {
                if (K == 0) { continue; }
                const V2& P = Q[FMath::Abs(K)];
                G.Add(V3(I == Num - 1 ? FrontX(P.Y) + Out : At[I].X, K < 0 ? -P.X : P.X, P.Y));
            }
        }
        M.Mat = Out > 0.f ? ETerraMat::Paint : ETerraMat::Steel;
        M.Skin(G, 8, V3(1.8f, 0.f, 1.0f), Out > 0.f);
        const TArray<V2> Q = Section(TerraTruckFloor, TerraTruckTop, Out);
        for (int32 K = 1; K <= 4; ++K) { for (int32 J = 0; J <= 4; ++J) { W.Add(V3(FrontX(Q[K].Y) + Out, Q[K].X * (0.5f * float(J) - 1.f), Q[K].Y)); } }
        M.Skin(W, 5, V3(1.8f, 0.f, 0.9f), Out > 0.f);
    }
    M.Mat = ETerraMat::Paint;
    // Raised head wall with a spill lip over the joint.
    const float Hy = 1.47f;
    M.Slab({ V3(Head + 0.04f, -Hy, TerraTruckTop - 0.04f), V3(Head + 0.04f, Hy, TerraTruckTop - 0.04f), V3(Head + 0.07f, Hy - 0.10f, WallTop), V3(Head + 0.07f, -Hy + 0.10f, WallTop) }, V3(1.f, 0.f, 0.f), 0.045f, 0.010f);
    M.Slab({ V3(Head + 0.02f, -Hy + 0.10f, WallTop), V3(Head + 0.02f, Hy - 0.10f, WallTop), V3(Head + 0.36f, 0.98f, WallTop + 0.10f), V3(Head + 0.36f, -0.98f, WallTop + 0.10f) }, V3(0.f, 0.f, 1.f), 0.04f, 0.010f);
    M.Tube({ V3(Head + 0.02f, -Hy + 0.10f, WallTop), V3(Head + 0.36f, -0.98f, WallTop + 0.08f), V3(Head + 0.36f, 0.98f, WallTop + 0.08f), V3(Head + 0.02f, Hy - 0.10f, WallTop) }, 0.034f, 8);
    for (float Y : { -0.90f, -0.30f, 0.30f, 0.90f }) // stiffeners
    {
        M.Strut(V3(HeadLow + 0.09f, Y * 0.55f, 0.18f), V3(Head + 0.07f, Y, 1.02f), V3(1.f, 0.f, -0.3f), 0.055f, 0.040f, 0.014f);
        M.Strut(V3(Head + 0.08f, Y, 0.98f), V3(Head + 0.11f, Y, WallTop - 0.02f), V3(1.f, 0.f, 0.f), 0.055f, 0.040f, 0.014f);
        M.Slab({ V3(Head + 0.08f, Y - 0.02f, WallTop - 0.16f), V3(Head + 0.30f, Y - 0.02f, WallTop + 0.06f), V3(Head + 0.08f, Y - 0.02f, WallTop) }, V3(0.f, -1.f, 0.f), 0.03f, 0.004f);
    }
    for (float S : { -1.f, 1.f })
    {
        M.Mat = ETerraMat::Paint;
        const V3 Off(0.f, S, 0.f);
        auto Side = [&](float X, int32 K, float Push) { const V2 Q = Section(TerraTruckFloor + TerraTruckRise(X), TerraTruckTop, 0.040f)[K]; return V3(X, S * (Q.X + Push), Q.Y); };
        TArray<V3> Edge; // thick rolled top edge
        for (int32 I = 0; I < Num - 1; ++I) { Edge.Add(V3(At[I].X, S * (TerraTruckHalf(At[I].Top) + 0.035f), At[I].Top)); }
        Edge.Add(V3(Head, S * 1.495f, TerraTruckTop));
        M.Tube(Edge, 0.062f, 12);
        M.Slab({ V3(Head - 0.62f, S * 1.50f, TerraTruckTop), V3(Head + 0.05f, S * 1.50f, TerraTruckTop), V3(Head + 0.07f, S * 1.39f, WallTop) }, Off, 0.04f, 0.010f); // corner gusset
        for (float X : { 0.35f, 1.45f, 2.55f, 3.62f }) // few strong ribs that follow the bends of the plate
        {
            const V3 A = Side(X, 1, 0.035f), B = Side(X, 2, 0.03f), C = Side(X, 3, 0.035f), E = Side(X, 4, 0.030f);
            M.Strut(A - V3(0.f, 0.f, 0.015f), B, V3(0.f, S, -0.5f), 0.075f, 0.030f, 0.012f);
            M.Strut(B - V3(0.f, 0.f, 0.01f), C, V3(0.f, S * 0.55f, -0.85f), 0.085f, 0.050f, 0.018f);
            M.Strut(C - V3(0.f, 0.f, 0.02f), E - V3(0.f, 0.f, 0.03f), Off, 0.085f, 0.050f, 0.018f);
            D.Mat = ETerraMat::Paint;
            for (float K : { -0.088f, 0.088f }) { D.Weld(C + V3(K, -S * 0.032f, 0.f), E + V3(K, -S * 0.028f, -0.05f), 0.007f); }
        }
        M.Strut(Side(0.10f, 3, 0.01f), Side(3.96f, 3, 0.01f), V3(0.f, S, -0.4f), 0.050f, 0.040f, 0.016f); // sill along the bend
        // Hinge and ram brackets, bearers.
        M.Mat = ETerraMat::Frame;
        for (float Y : { 0.38f, 0.58f }) { Plate(M, { V2(-0.22f, 0.16f), V2(0.45f, 0.08f), V2(0.10f, -0.09f), V2(-0.08f, -0.09f), V2(-0.20f, 0.f) }, S * Y, 0.030f); }
        M.Pin(V3(0.f, S * 0.48f, 0.f), 0.13f, 0.045f);
        for (float Y : { 0.63f, 0.79f }) { const float Zt = Y < 0.7f ? 0.17f : 0.38f; Plate(M, { V2(1.42f, Zt), V2(2.08f, Zt), V2(1.86f, -0.08f), V2(1.64f, -0.08f) }, S * Y, 0.028f); }
        M.Pin(V3(1.75f, S * 0.71f, 0.f), 0.12f, 0.042f);
        M.Box(V3(1.95f, S * 0.45f, 0.010f), V3(1.65f, 0.045f, 0.045f), 0.014f);
        Name(M, TEXT("V\u00D4V\u00D4 30T"), V3(3.085f, S * 1.500f, 1.40f), S, 0.088f);
        // Mud on the flare above the wheels and the lower side.
        M.Mud([&](float U, float T, V3& Q, V3& N, float& B)
        {
            const float X = FMath::Lerp(-0.75f, 3.85f, U), F = T * 2.f;
            const int32 K = F < 1.f ? 2 : 3;
            Q = FMath::Lerp(Side(X, K, 0.f), Side(X, K + 1, 0.f), F - float(K - 2)); N = K == 2 ? V3(0.f, S * 0.54f, -0.84f) : V3(0.f, S, 0.f);
            B = K == 2 ? 0.35f : 0.12f - 1.5f * (F - 1.f);
        }, 56, 12, 0.018f);
    }
    M.Mat = ETerraMat::Frame;
    for (float X : { 0.35f, 1.45f, 2.55f, 3.62f }) { M.Box(V3(X, 0.f, 0.030f), V3(0.075f, 0.56f, 0.040f), 0.014f); }
    M.Mat = ETerraMat::Steel; // wear strip on the chute
    const float Zt = TerraTruckFloor + TerraTruckRise(Tail);
    M.Strut(V3(Tail - 0.01f, -TerraTruckHalf(Zt), Zt - 0.02f), V3(Tail - 0.01f, TerraTruckHalf(Zt), Zt - 0.02f), V3(0.f, 0.f, 1.f), 0.07f, 0.030f, 0.010f);
    M.Mud([](float U, float T, V3& Q, V3& N, float& B) // leftovers on the floor
    {
        const float X = FMath::Lerp(-0.7f, 3.8f, U), Z = TerraTruckFloor + TerraTruckRise(X);
        Q = V3(X, FMath::Lerp(-1.f, 1.f, T) * TerraTruckHalf(Z), Z); N = V3(0.f, 0.f, 1.f); B = 0.05f;
    }, 24, 7, 0.020f);
}
} // namespace Hauler

void BuildTruck(FTerraVehicleModel& V)
{
    using namespace Hauler;
    V.Orbit = 13.f;
    V.Exhaust = V3(1.30f, 0.82f, 3.25f);
    {
        FTerraMesh& M = V.Add(EPart::Chassis);
        FTerraMesh& D = V.Detail();
        M.Mat = ETerraMat::Frame;
        for (float S : { -1.f, 1.f }) { M.Prism({ V2(1.32f, 0.84f), V2(4.9f, 0.82f), V2(4.9f, 1.14f), V2(1.32f, 1.18f) }, S * 0.42f - 0.05f, S * 0.42f + 0.05f, 0.014f); }
        for (float X : { 1.75f, 2.45f, 3.5f, 4.5f }) { M.Box(V3(X, 0.f, 1.0f), V3(0.07f, 0.40f, 0.10f), 0.014f); }
        M.Mat = ETerraMat::Frame;
        M.Box(V3(3.75f, 0.f, 1.28f), V3(0.62f, 0.38f, 0.26f), 0.05f); // engine block seen from below
        Bonnet(V, M, D);
        for (float S : { -1.f, 1.f })
        {
            Guard(M, D, S);
            M.Mat = ETerraMat::Frame; // trailing arms and dampers of the front axle
            M.Strut(V3(2.9f, S * 0.62f, 0.72f), V3(3.95f, S * 0.50f, 0.84f), V3(0.f, 0.f, 1.f), 0.07f, 0.055f, 0.018f);
            M.Cylinder(V3(3.05f, S * 0.66f, 0.86f), V3(3.22f, S * 0.60f, 1.50f), 0.055f, 16);
            Ladder(M, V3(1.66f, S * 1.36f, 0.52f), V3(1.66f, S * 1.16f, 1.50f), 0.17f, 4);
            Tank(M, V3(1.62f, S * 0.82f, 1.06f), V3(0.20f, 0.20f, 0.28f), S);
            M.Pin(V3(1.95f, S * 0.56f, 1.02f), 0.09f, 0.036f);
            M.Mat = ETerraMat::Frame;
            for (float Dy : { -0.07f, 0.07f }) { Plate(M, { V2(1.80f, 0.90f), V2(2.15f, 0.90f), V2(2.05f, 1.12f), V2(1.86f, 1.12f) }, S * 0.56f + Dy, 0.026f); }
            for (int32 I = 0; I < 3; ++I) { D.Hose(V3(1.62f, S * (0.10f + 0.09f * float(I)), 1.30f), V3(0.42f, S * (0.12f + 0.08f * float(I)), 1.22f), V3(0.f, S * 0.05f, 0.20f + 0.05f * float(I)), 0.018f); }
        }
        const FWideCab Cab;
        for (const V3& Q : { V3(0.f, -1.243f, 1.09f), V3(0.f, -1.202f, 1.29f), V3(0.f, -1.168f, 1.46f) }) { for (float X : { 1.49f, 1.83f }) { V.Holds.Add({ EPart::Chassis, V3(X, Q.Y, Q.Z) }); } } // side bars of the ladder
    for (const V3& Q : WideCab(V, M, D, Cab)) { V.Holds.Add({ EPart::Chassis, Q }); }
        for (int32 I = 0; I < 4; ++I) { V.Steps.Add({ EPart::Chassis, FMath::Lerp(V3(1.66f, -1.36f, 0.52f), V3(1.66f, -1.16f, 1.50f), (float(I) + 0.3f) / 4.f) + V3(0.f, 0.f, 0.016f) }); } // treads of the ladder
        V.Steps.Add({ EPart::Chassis, V3(1.95f, -0.72f, Cab.Mat()) });
        FCockpit P;
        P.Hips = Cab.Hips; P.Floor = Cab.Mat(); P.Front = Cab.Reach();
        P.Right = { { ETerraGive::Tool0, V3(0.f, 1.f, 0.f), -14.f }, { ETerraGive::Tool2, V3(0.f, 0.f, 1.f), 16.f } }; // turning the grip tips the trailer
        Cockpit(V, M, D, P);
        // Service deck behind the cab with exhaust and air intake.
        M.Mat = ETerraMat::Frame;
        M.Box(V3(1.37f, 0.f, 1.50f), V3(0.14f, 0.98f, 0.035f), 0.012f);
        M.Cylinder(V3(1.36f, 0.82f, 1.52f), V3(1.36f, 0.82f, 2.36f), 0.115f, 24, 0.03f); // silencer
        Exhaust(M, V3(1.36f, 0.82f, 2.36f), 0.90f);
        M.Mat = ETerraMat::Frame;
        M.Cylinder(V3(1.36f, -0.80f, 1.52f), V3(1.36f, -0.80f, 2.30f), 0.130f, 24, 0.03f); // air filter
        M.Tube({ V3(1.36f, -0.80f, 2.28f), V3(1.36f, -0.80f, 2.95f) }, 0.060f, 16);
        M.Cylinder(V3(1.36f, -0.80f, 2.95f), V3(1.36f, -0.80f, 3.02f), 0.115f, 24, 0.02f);
        M.Cylinder(V3(1.36f, -0.80f, 3.05f), V3(1.36f, -0.80f, 3.11f), 0.125f, 24, 0.03f);
        M.Box(V3(1.37f, 0.f, 1.70f), V3(0.10f, 0.42f, 0.17f), 0.03f); // hydraulic tank
        D.Mat = ETerraMat::Steel;
        for (float Z : { 1.75f, 2.15f }) { for (float Y : { -0.80f, 0.82f }) { D.Cylinder(V3(1.36f, Y, Z), V3(1.36f, Y, Z + 0.03f), Y < 0.f ? 0.137f : 0.122f, 24, 0.004f); } }
        // Front half of the steering joint.
        M.Mat = ETerraMat::Frame;
        for (float Z : { 0.78f, 1.22f }) { M.Prism({ V2(1.02f, Z - 0.05f), V2(1.70f, Z - 0.05f), V2(1.70f, Z + 0.05f), V2(1.02f, Z + 0.05f) }, -0.27f, 0.27f, 0.022f); }
        M.Box(V3(1.62f, 0.f, 1.0f), V3(0.10f, 0.40f, 0.27f), 0.03f);
        M.Mat = ETerraMat::Steel;
        M.Cylinder(V3(1.2f, 0.f, 0.68f), V3(1.2f, 0.f, 1.32f), 0.085f, 24);
    }
    for (int32 I = 0; I < 6; ++I)
    {
        FTerraMesh& M = V.Add(EPart::Wheel, I, WheelR);
        EarthWheel(M, V.Detail(), WheelR, WheelW, (I & 1) ? 1.f : -1.f, I < 2 ? 0.10f : 0.42f);
    }
    {
        FTerraMesh& M = V.Add(EPart::RearFrame);
        FTerraMesh& D = V.Detail();
        M.Mat = ETerraMat::Frame;
        M.Prism({ V2(1.30f, 0.85f), V2(1.30f, 1.15f), V2(1.05f, 1.17f), V2(0.72f, 1.24f), V2(0.72f, 0.76f), V2(1.05f, 0.83f) }, -0.20f, 0.20f, 0.03f);
        M.Cylinder(V3(0.28f, 0.f, 1.0f), V3(0.78f, 0.f, 1.0f), 0.30f, 36, 0.02f); // slewing ring that lets the halves roll
        M.Cylinder(V3(0.60f, 0.f, 1.0f), V3(0.68f, 0.f, 1.0f), 0.36f, 36, 0.01f);
        D.Mat = ETerraMat::Steel;
        for (int32 I = 0; I < 16; ++I) { const float A = 2.f * UE_PI * float(I) / 16.f; const V3 P(0.68f, FMath::Cos(A) * 0.33f, 1.f + FMath::Sin(A) * 0.33f); D.Cylinder(P, P + V3(0.02f, 0.f, 0.f), 0.017f, 6, 0.003f); }
        for (float S : { -1.f, 1.f })
        {
            M.Mat = ETerraMat::Frame;
            M.Prism({ V2(0.45f, 0.80f), V2(-0.60f, 0.86f), V2(-3.98f, 0.90f), V2(-4.10f, 0.98f), V2(-4.10f, 1.20f), V2(0.45f, 1.22f) }, S * 0.45f - 0.055f, S * 0.45f + 0.055f, 0.016f);
            Plate(M, { V2(-2.32f, 0.96f), V2(-1.95f, 0.96f), V2(-2.05f, 0.70f), V2(-2.22f, 0.70f) }, S * 0.545f, 0.05f); // carries the pin of the walking beam
            // Steering and lift ram brackets.
            for (float Dy : { -0.07f, 0.07f }) { Plate(M, { V2(0.16f, 0.90f), V2(0.62f, 0.94f), V2(0.56f, 1.10f), V2(0.16f, 1.14f) }, S * 0.56f + Dy, 0.026f); }
            M.Pin(V3(0.48f, S * 0.56f, 1.02f), 0.09f, 0.036f);
            M.Box(V3(-0.17f, S * 0.56f, 0.86f), V3(0.13f, 0.08f, 0.14f), 0.03f);
            M.Pin(V3(-0.17f, S * 0.71f, 0.80f), 0.11f, 0.045f);
            // Body hinge towers, stop pads, tail lamps, flaps.
            M.Mat = ETerraMat::Frame;
            Plate(M, { V2(-3.45f, 1.14f), V2(-4.02f, 1.14f), V2(-3.90f, 1.36f), V2(-3.75f, 1.40f), V2(-3.60f, 1.36f) }, S * 0.48f, 0.12f);
            M.Box(V3(-0.30f, S * 0.45f, 1.245f), V3(0.16f, 0.07f, 0.035f), 0.012f);
            M.Box(V3(-4.08f, S * 0.92f, 0.96f), V3(0.05f, 0.46f, 0.07f), 0.016f);
            for (float Y : { 0.86f, 1.12f }) { TailLamp(M, V3(-4.15f, S * Y, 0.97f)); }
            M.Mat = ETerraMat::Rubber;
            M.Box(V3(-4.02f, S * 1.12f, 0.66f), V3(0.012f, 0.29f, 0.24f), 0.004f);
            D.Hose(V3(0.30f, S * 0.36f, 1.18f), V3(-0.17f, S * 0.66f, 0.98f), V3(0.f, S * 0.06f, 0.12f), 0.016f);
            M.Mud([&](float U, float T, V3& Q, V3& N, float& B) { Q = V3(FMath::Lerp(-3.9f, 0.35f, U), S * 0.507f, FMath::Lerp(0.90f, 1.20f, T)); N = V3(0.f, S, 0.f); B = 0.15f; }, 44, 4, 0.016f);
        }
        M.Mat = ETerraMat::Frame;
        for (float X : { 0.20f, -0.60f, -2.135f, -3.95f }) { M.Box(V3(X, 0.f, 1.04f), V3(0.09f, 0.42f, 0.11f), 0.018f); }
        M.Mat = ETerraMat::Frame;
        M.Tube({ V3(0.30f, 0.f, 0.86f), V3(-1.08f, 0.f, 0.84f) }, 0.065f, 14); // drive shafts
        M.Tube({ V3(-1.52f, 0.f, 0.84f), V3(-2.75f, 0.f, 0.84f) }, 0.065f, 14);
        M.Box(V3(-4.24f, 0.f, 0.80f), V3(0.16f, 0.15f, 0.10f), 0.02f);
        M.Mat = ETerraMat::Steel;
        M.Cylinder(V3(-4.36f, 0.f, 0.60f), V3(-4.36f, 0.f, 0.86f), 0.026f, 12);
    }
    // Axles and walking beams move with their wheels.
    constexpr float HalfTrack = 1.125f;
    struct FAx { EPart Frame; int32 Index, Wheel; float X; };
    for (const FAx& A : { FAx{ EPart::Chassis, 1, 0, 2.9f }, FAx{ EPart::RearFrame, 3, 2, -1.30f }, FAx{ EPart::RearFrame, 4, 4, -2.97f } })
    {
        Axle(V.Add(A.Frame, A.Index), A.X, WheelR, 0.84f, 0.13f);
        V.Links.Add({ A.Frame, A.Index, A.Wheel, A.Wheel + 1, V3(A.X, -HalfTrack, WheelR), V3(A.X, HalfTrack, WheelR) });
    }
    for (float S : { -1.f, 1.f })
    {
        const int32 W = S > 0.f ? 3 : 2, Index = S > 0.f ? 2 : 1;
        FTerraMesh& M = V.Add(EPart::RearFrame, Index);
        M.Mat = ETerraMat::Frame;
        M.Prism({ V2(-1.10f, 0.68f), V2(-1.85f, 0.58f), V2(-2.42f, 0.58f), V2(-3.17f, 0.68f), V2(-3.17f, 0.86f), V2(-2.45f, 0.94f), V2(-1.82f, 0.94f), V2(-1.10f, 0.86f) }, S * 0.66f - 0.075f, S * 0.66f + 0.075f, 0.024f);
        M.Pin(V3(-2.135f, S * 0.66f, 0.78f), 0.12f, 0.06f);
        M.Mat = ETerraMat::Rubber; // springs between axle and beam
        for (float X : { -1.30f, -2.97f }) { M.Cylinder(V3(X, S * 0.66f, 0.80f), V3(X, S * 0.66f, 1.02f), 0.085f, 16, 0.012f); }
        V.Links.Add({ EPart::RearFrame, Index, W, W + 2, V3(-1.30f, S * HalfTrack, WheelR), V3(-2.97f, S * HalfTrack, WheelR) });
    }
    V.Add(EPart::Bed, 0, Pivot);
    Bed(V.Parts.Last()->Mesh, V.Detail());
    for (float S : { -1.f, 1.f })
    {
        V.Rams.Add({ EPart::RearFrame, EPart::Bed, V3(-0.17f, S * 0.71f, 0.80f), V3(1.75f, S * 0.71f, 0.f), 0.080f, 1.62f });
        V.Rams.Add({ EPart::Chassis, EPart::RearFrame, V3(1.95f, S * 0.56f, 1.02f), V3(0.48f, S * 0.56f, 1.02f), 0.055f, 0.86f });
    }
}
}