// Shapes for the motocross bike: smooth curves, swept sections, rounded outlines, moulded panels with graphics on them.
#pragma once

#include "Vehicle/BikeGeometry.h"
#include "Vehicles/TerraVehicleParts.h"

namespace TerraParts
{
namespace Moto
{
constexpr float ChainY = -0.078f, FrontCog = 0.0332f, RearCog = 0.1239f; // m, middle of the chain and radius of its pins on the sprockets
const V3 Cog(-0.115f, ChainY, 0.42f);                                    // front sprocket

// Smooth curve through the points, T 0..1 over all of them.
inline V3 Curve(const TArray<V3>& P, float T)
{
    const int32 Last = P.Num() - 1, I = FMath::Clamp(int32(T * float(Last)), 0, Last - 1);
    const float U = T * float(Last) - float(I);
    const V3 A = P[FMath::Max(I - 1, 0)], B = P[I], C = P[I + 1], D = P[FMath::Min(I + 2, Last)];
    return 0.5f * (2.f * B + (C - A) * U + (2.f * A - 5.f * B + 4.f * C - D) * U * U + (3.f * B - A - 3.f * C + D) * U * U * U);
}

inline void Pipe(FTerraMesh& M, const TArray<V3>& P, float Radius, int32 Sides, int32 Steps)
{
    TArray<V3> Path;
    for (int32 I = 0; I <= Steps; ++I) { Path.Add(Curve(P, float(I) / float(Steps))); }
    M.Tube(Path, Radius, Sides);
}

// Rounded bar along a curve. Size: half height, half width (along Across), exponent (2 round, 4 nearly square).
inline void Sweep(FTerraMesh& M, const TArray<V3>& Path, const TArray<V3>& Size, int32 Steps, int32 Sides, const V3& Across = V3(0.f, 1.f, 0.f))
{
    TArray<V3> G;
    const auto Ring = [&](float T, float K)
    {
        const V3 C = Curve(Path, T), Z = Curve(Size, T), Along = (Curve(Path, FMath::Min(1.f, T + 0.01f)) - Curve(Path, FMath::Max(0.f, T - 0.01f))).GetSafeNormal();
        const V3 S = (Across - Along * Across.Dot(Along)).GetSafeNormal(), U = Along.Cross(S);
        const float P = 2.f / FMath::Max(1.f, Z.Z);
        for (int32 I = 0; I <= Sides; ++I)
        {
            const float A = 2.f * UE_PI * float(I % Sides) / float(Sides) + 0.7f, Cs = FMath::Cos(A), Sn = FMath::Sin(A);
            G.Add(C + U * (K * Z.X * FMath::Sign(Cs) * FMath::Pow(FMath::Abs(Cs), P)) + S * (K * Z.Y * FMath::Sign(Sn) * FMath::Pow(FMath::Abs(Sn), P)));
        }
    };
    Ring(0.f, 0.f);
    Ring(0.f, 0.80f);
    for (int32 I = 0; I <= Steps; ++I) { Ring(I == 0 ? 0.12f / float(Steps) : I == Steps ? 1.f - 0.12f / float(Steps) : float(I) / float(Steps), 1.f); }
    Ring(1.f, 0.80f);
    Ring(1.f, 0.f);
    M.Skin(G, Sides + 1, Path[0]);
}

// Outline with its corners rounded.
inline TArray<V2> Rounded(const TArray<V2>& P, float R, int32 Steps = 5)
{
    TArray<V2> Out;
    const int32 N = P.Num();
    for (int32 I = 0; I < N; ++I)
    {
        const V2 A = P[(I + N - 1) % N] - P[I], B = P[(I + 1) % N] - P[I];
        const V2 S = P[I] + A.GetSafeNormal() * FMath::Min(R, 0.45f * A.Size()), E = P[I] + B.GetSafeNormal() * FMath::Min(R, 0.45f * B.Size());
        for (int32 K = 0; K <= Steps; ++K) { const float T = float(K) / float(Steps); Out.Add(S * ((1.f - T) * (1.f - T)) + P[I] * (2.f * T * (1.f - T)) + E * (T * T)); }
    }
    return Out;
}

inline TArray<V2> Oval(float X, float Y, float R) { return Rounded({ V2(-X, -Y), V2(X, -Y), V2(X, Y), V2(-X, Y) }, R); }

// Plate lying in XY from Z0 to Z1.
inline void Flat(FTerraMesh& M, const TArray<V2>& Outline, float Z0, float Z1, float Bevel)
{
    TArray<V2> P;
    for (const V2& Q : Outline) { P.Add(V2(Q.X, -Q.Y)); }
    const FTerraMesh::FScope S(M, V3::ZeroVector, FRotator3f(0.f, 0.f, -90.f)); // local Y up, local Z to the left
    M.Prism(P, Z0, Z1, Bevel);
}

// Moulded plastic between two curves that run from the rear to the front; bulges out, creased, its edges rolled in.
struct FPanel
{
    TArray<V3> Top, Low;
    float Side = 1.f, Bulge = 0.01f, Crease = 0.f, CreaseAt = 0.4f, CreaseTilt = 0.f, Lip = 0.012f;

    V3 At(float U, float T) const
    {
        V3 P = FMath::Lerp(Curve(Top, U), Curve(Low, U), T);
        const float Round = FMath::Pow(FMath::Max(0.f, 4.f * T * (1.f - T)), 0.6f) * FMath::Lerp(0.45f, 1.f, FMath::Sin(U * UE_PI));
        const float Ridge = FMath::Max(0.f, 1.f - FMath::Abs(T - CreaseAt - CreaseTilt * (U - 0.5f)) * 6.f);
        P.Y = Side * (P.Y + Bulge * Round + Crease * Ridge * FMath::Sin(U * UE_PI));
        return P;
    }
    V3 Out(float U, float T) const
    {
        const V3 A = At(FMath::Min(1.f, U + 0.02f), T) - At(FMath::Max(0.f, U - 0.02f), T), B = At(U, FMath::Min(1.f, T + 0.02f)) - At(U, FMath::Max(0.f, T - 0.02f));
        const V3 N = A.Cross(B).GetSafeNormal();
        return N.Y * Side < 0.f ? -N : N;
    }
    void Draw(FTerraMesh& M, int32 Cols, int32 Rows) const
    {
        TArray<V3> G;
        for (int32 R = -1; R <= Rows + 1; ++R)
        {
            for (int32 C = -1; C <= Cols + 1; ++C)
            {
                const float U = FMath::Clamp(float(C) / float(Cols), 0.f, 1.f), T = FMath::Clamp(float(R) / float(Rows), 0.f, 1.f);
                V3 P = At(U, T);
                if (R < 0 || R > Rows || C < 0 || C > Cols)
                {
                    const V3 Mid = At(0.5f, 0.5f);
                    P += (Mid - P).GetSafeNormal() * (0.25f * Lip);
                    P.Y -= Side * Lip;
                }
                G.Add(P);
            }
        }
        M.Sheet(G, Cols + 3, 0.0026f);
    }
    // Film on the panel. Where: (a, b) in 0..1 -> (u, t) of the panel.
    void Film(FTerraMesh& M, int32 Na, int32 Nb, TFunctionRef<V2(float, float)> Where, float Lift = 0.0022f) const
    {
        TArray<V3> G;
        V3 Mid = V3::ZeroVector;
        for (int32 B = 0; B <= Nb; ++B)
        {
            for (int32 A = 0; A <= Na; ++A)
            {
                const V2 W = Where(float(A) / float(Na), float(B) / float(Nb));
                G.Add(At(W.X, W.Y) + Out(W.X, W.Y) * Lift);
                Mid += G.Last();
            }
        }
        Mid *= 1.f / float(G.Num());
        M.Skin(G, Na + 1, V3(Mid.X, Mid.Y - Side * 0.4f, Mid.Z));
    }
    // Stroke letters on the panel, U0/T0 the middle of the text, Height in m, leaning forward, turned up by Rise degrees.
    void Write(FTerraMesh& M, const TCHAR* Text, float U0, float T0, float Height, float Rise = 0.f, float Bold = 0.62f, float Lift = 0.0032f) const
    {
        const float K = Height / 6.f, Step = 5.9f * K, Half = Bold * K;
        const float Du = 0.04f / FMath::Max(1e-4f, (At(U0 + 0.02f, T0) - At(U0 - 0.02f, T0)).Size()), Dt = 0.04f / FMath::Max(1e-4f, (At(U0, T0 + 0.02f) - At(U0, T0 - 0.02f)).Size());
        const float Cs = FMath::Cos(FMath::DegreesToRadians(Rise)), Sn = FMath::Sin(FMath::DegreesToRadians(Rise));
        const int32 Len = FCString::Strlen(Text);
        M.bOnePiece = true;
        const auto Place = [&](const V2& P) // m from the middle, as read from outside
        {
            const V2 Q(P.X * Cs - P.Y * Sn, P.X * Sn + P.Y * Cs);
            return V2(U0 + Side * Q.X * Du, T0 - Q.Y * Dt);
        };
        for (int32 I = 0; I < Len; ++I)
        {
            const TCHAR* P = Strokes(Text[I]);
            bool bPen = false;
            V2 Last = V2::ZeroVector;
            for (; *P; ++P)
            {
                if (*P == ' ') { bPen = false; continue; }
                const float Gx = float(P[0] - '0'), Gy = float(P[1] - '0');
                ++P;
                const V2 At2((float(I) - 0.5f * float(Len)) * Step + 0.95f * K + Gx * K + 0.22f * (Gy - 3.f) * K, (Gy - 3.f) * K);
                if (bPen)
                {
                    const V2 D = (At2 - Last).GetSafeNormal(), N(-D.Y, D.X), A = Last, B = At2;
                    Film(M, FMath::Max(1, FMath::CeilToInt32((B - A).Size() / 0.02f)), 1, [&](float U, float V) { return Place(FMath::Lerp(A, B, U) + N * (Half * (2.f * V - 1.f))); }, Lift);
                }
                // Round ends and corners.
                Film(M, 4, 4, [&](float U, float V) { const V2 Q(2.f * U - 1.f, 2.f * V - 1.f); return Place(At2 + V2(Q.X * FMath::Sqrt(1.f - 0.5f * Q.Y * Q.Y), Q.Y * FMath::Sqrt(1.f - 0.5f * Q.X * Q.X)) * Half); }, Lift);
                Last = At2;
                bPen = true;
            }
        }
        M.bOnePiece = false;
    }
};

inline V3 ToHead(const V3& World) // point of the bike at rest, bars straight, in the space of the steering head
{
    const terra::Vec3 H = terra::bike::Head();
    const float C = FMath::Cos(terra::bike::kRake), S = FMath::Sin(terra::bike::kRake), Dx = World.X - H.x, Dz = World.Z - H.z;
    return V3(Dx * C + Dz * S, World.Y, -Dx * S + Dz * C);
}

void Engine(FTerraMesh& M, FTerraMesh& D);                        // TerraPartsBikeEngine.cpp
void Tyre(FTerraMesh& M, FTerraMesh& D, int32 Which);             // TerraPartsBikeFront.cpp: wheel 0 front, 1 rear
void Bars(FTerraVehicleModel& V, FTerraMesh& M, FTerraMesh& D);   // everything above the fork that steers
void Legs(FTerraMesh& M, FTerraMesh& D);                          // what slides on the fork
}
}