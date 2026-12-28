// Bare rock in the drawn terrain. The ground the machines feel is a height field, whose steep faces are only a few
// quads tall; here those quads are divided and pushed in and out along beds and joints, by at most kRelief to each side.
// The same pattern of blocks is evaluated per pixel by M_Terrain (BLOCKS in Tools/Editor/build_terrain.py): change both.
#include "Terrain/TerraTerrainActor.h"

#include "Async/ParallelFor.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr float kRelief = 0.24f;                 // m
constexpr float kSpacing[3] = {0.28f, 0.55f, 1.1f}; // m between vertices, by detail level
constexpr int32 kMaxSplit = 14;

uint32 RockHash(int32 A, int32 B, int32 C)
{
    uint32 H = uint32(A) * 0x85EBCA77u ^ uint32(B) * 0xC2B2AE3Du ^ uint32(C) * 0x9E3779B1u;
    H ^= H >> 15; H *= 0x2C1B3C6Du; H ^= H >> 12; H *= 0x297A2D39u; H ^= H >> 15;
    return H;
}
float Rock01(int32 A, int32 B, int32 C) { return float(RockHash(A, B, C) >> 12) / 1048576.f; }
float Ease(float T) { T = FMath::Clamp(T, 0.f, 1.f); return T * T * (3.f - 2.f * T); }

// Outward relief in metres at a point of the rock (world metres, core axes).
float BlockRelief(const FVector3f& P)
{
    constexpr float Thick = 1.35f;
    const float Zz = (P.Z + 0.17f * P.X - 0.12f * P.Y + 0.75f * FMath::Sin(P.X * 0.23f + P.Y * 0.17f) + 0.22f * FMath::Sin(P.Y * 0.83f - P.X * 0.6f)) / Thick;
    const auto Border = [](int32 K) { return float(K) + 0.8f * (Rock01(K, 3, 5) - 0.5f); };
    const auto Joined = [](int32 K) { return (K & 1) && Rock01(K, 9, 4) < 0.55f; }; // no parting below this bed: one thick bed
    int32 K = FMath::FloorToInt32(Zz);
    if (Zz < Border(K)) { --K; }
    else if (Zz >= Border(K + 1)) { ++K; }
    float Low = Border(K), High = Border(K + 1);
    if (Joined(K)) { --K; Low = Border(K); }
    else if (Joined(K + 1)) { High = Border(K + 2); }
    const float F = (Zz - Low) / (High - Low), Bed = FMath::Min(Zz - Low, High - Zz) * Thick;
    const float Size = 1.3f + 4.f * FMath::Square(Rock01(K, 7, 1)), Lx = 1.1f * (Rock01(K, 13, 1) - 0.5f), Ly = 1.1f * (Rock01(K, 14, 1) - 0.5f);
    const float X = (P.X + Lx * P.Z + 0.3f * FMath::Sin(P.Y * 0.9f + 1.f)) / Size + 17.31f * float(K & 63), Y = (P.Y + Ly * P.Z + 0.3f * FMath::Sin(P.X * 0.8f)) / Size + 5.77f * float(K & 31);
    const int32 Ix = FMath::FloorToInt32(X), Iy = FMath::FloorToInt32(Y);
    float D1 = 9.f, D2 = 9.f, Id = 0.f;
    FVector2f R1(0.f, 0.f), R2(1.f, 0.f);
    for (int32 Oy = -1; Oy <= 1; ++Oy)
    {
        for (int32 Ox = -1; Ox <= 1; ++Ox)
        {
            const uint32 H = RockHash(Ix + Ox, Iy + Oy, K);
            const FVector2f R(float(Ox) + 0.1f + 0.8f * float(H & 1023u) / 1023.f - (X - float(Ix)), float(Oy) + 0.1f + 0.8f * float((H >> 10) & 1023u) / 1023.f - (Y - float(Iy)));
            const float D = R.SizeSquared();
            if (D < D1) { D2 = D1; R2 = R1; D1 = D; R1 = R; Id = float(H >> 20) / 4095.f; }
            else if (D < D2) { D2 = D; R2 = R; }
        }
    }
    const float Edge = (D2 - D1) / (2.f * FMath::Max(0.05f, (R2 - R1).Size())) * Size;
    const float Off = 1.25f * (Id - 0.5f) + 0.75f * (Rock01(K, 11, 2) - 0.5f);
    // Each block stands out or lies back as one piece, its upper edge a little further out than its foot.
    return kRelief * ((Off + 0.4f * (F - 0.5f)) * Ease(Edge / 0.24f) * Ease(Bed / 0.2f) - 0.3f * (1.f - Ease(FMath::Min(Edge, Bed) / 0.13f)));
}
}

// Replaces the quads with rock in them by finer ones. RockTriangles is the new index list; false: none, use the plain grid.
bool ATerraTerrainActor::CarveRock(int32 C, int32 Stride, int32 P)
{
    if (Stride > 4) { return false; }
    const int32 Quads = ChunkCells / Stride, N = Quads + 1, Level = Stride == 1 ? 0 : Stride == 2 ? 1 : 2;
    constexpr int32 Rock = int32(terra::ESoil::Bedrock);
    // A steep face is rock all over, even where its few vertices are shared with the earth above and below.
    const auto Weight = [&](int32 X, int32 Y) { return Ease((SoilShare[((Y + 2) * P + X + 2) * terra::kSoilCount + Rock] * (1.f + 2.f * Ease((0.8f - float(Data.Normal[Y * N + X].Z)) / 0.3f)) - 0.12f) / 0.4f); };
    struct FQuad { int32 I[4]; float W[4]; int32 Edge[4]; int32 First; int32 Hem[4]; };  // edges: y = 0, y = 1, x = 0, x = 1
    TArray<FQuad> Rocks;
    TArray<float> W;
    W.SetNumUninitialized(N * N);
    float Most = 0.f;
    for (int32 Y = 0; Y < N; ++Y) { for (int32 X = 0; X < N; ++X) { Most = FMath::Max(Most, W[Y * N + X] = Weight(X, Y)); } }
    if (Most <= 0.f) { return false; }

    const auto Split = [&](int32 A, int32 B) { return FMath::Clamp(FMath::CeilToInt32(float(FVector::Dist(Data.Position[A], Data.Position[B])) * 0.01f / kSpacing[Level]), 1, kMaxSplit); };
    int32 Next = Data.Position.Num();
    RockTriangles.Reset();
    const TArray<int32>& Plain = GridTriangles(Quads, true);
    for (int32 Y = 0; Y < Quads; ++Y)
    {
        for (int32 X = 0; X < Quads; ++X)
        {
            const int32 A = Y * N + X;
            FQuad Q = {{A, A + 1, A + N, A + N + 1}};
            float Best = 0.f;
            for (int32 K = 0; K < 4; ++K) { Q.W[K] = W[Q.I[K]]; Best = FMath::Max(Best, Q.W[K]); }
            if (Best <= 0.f) { RockTriangles.Append(&Plain[(Y * Quads + X) * 6], 6); continue; }
            Q.Edge[0] = Split(Q.I[0], Q.I[1]); Q.Edge[1] = Split(Q.I[2], Q.I[3]);
            Q.Edge[2] = Split(Q.I[0], Q.I[2]); Q.Edge[3] = Split(Q.I[1], Q.I[3]);
            // All points lie on the four edges, which neighbours share, and are joined by the shortest links: they run level
            // along the beds even where one edge is much taller than the other, and a grid of points would make slivers.
            int32 First[4];
            for (int32 K = 0; K < 4; ++K) { First[K] = Next; Next += Q.Edge[K] + 1; }
            Q.First = First[0];
            const auto Spot = [&](int32 K, int32 I) { const float U = float(I) / float(Q.Edge[K]); return K < 2 ? FVector2f(U, float(K)) : FVector2f(float(K - 2), U); };
            const auto On = [&](int32 K, int32 I)
            {
                static constexpr int32 Ends[4][2] = {{0, 1}, {2, 3}, {0, 2}, {1, 3}};
                return FMath::Lerp(Data.Position[Q.I[Ends[K][0]]], Data.Position[Q.I[Ends[K][1]]], double(I) / double(Q.Edge[K]));
            };
            const auto Face = [&](int32 Ka, int32 Ia, int32 Kb, int32 Ib, int32 Kc, int32 Ic)
            {
                const FVector2f Pa = Spot(Ka, Ia), Pb = Spot(Kb, Ib) - Pa, Pc = Spot(Kc, Ic) - Pa;
                const float Turn = Pb.X * Pc.Y - Pb.Y * Pc.X;
                const int32 Va = First[Ka] + Ia, Vb = First[Kb] + Ib, Vc = First[Kc] + Ic;
                if (Turn < 0.f) { RockTriangles.Append({Va, Vb, Vc}); } else { RockTriangles.Append({Va, Vc, Vb}); }
            };
            // Two edges, each from its start (or its end, if turned round) to the other side.
            // Edges that start in one corner first take a step each: a triangle along a single edge is flat only before the
            // rock is pushed out, and leaving it away would open a hole.
            const auto Zip = [&](int32 Ka, bool bTurnA, int32 Kb, bool bTurnB)
            {
                const int32 Na = Q.Edge[Ka], Nb = Q.Edge[Kb], From = (Ka < 2) != (Kb < 2) ? 1 : 0;
                if (From) { Face(Ka, bTurnA ? Na : 0, Ka, bTurnA ? Na - 1 : 1, Kb, bTurnB ? Nb - 1 : 1); }
                for (int32 I = From, J = From; I < Na || J < Nb;)
                {
                    const int32 Ia = bTurnA ? Na - I : I, Jb = bTurnB ? Nb - J : J, NextA = bTurnA ? Ia - 1 : Ia + 1, NextB = bTurnB ? Jb - 1 : Jb + 1;
                    if (J >= Nb || (I < Na && FVector::DistSquared(On(Ka, NextA), On(Kb, Jb)) <= FVector::DistSquared(On(Ka, Ia), On(Kb, NextB)))) { Face(Ka, Ia, Kb, Jb, Ka, NextA); ++I; }
                    else { Face(Ka, Ia, Kb, Jb, Kb, NextB); ++J; }
                }
            };
            if (Q.Edge[0] == 1 && Q.Edge[1] == 1) { Zip(2, false, 3, false); }
            else if (Q.Edge[2] == 1 && Q.Edge[3] == 1) { Zip(0, false, 1, false); }
            else if (FVector::DistSquared(Data.Position[Q.I[1]], Data.Position[Q.I[2]]) < FVector::DistSquared(Data.Position[Q.I[0]], Data.Position[Q.I[3]]))
            {
                Zip(0, false, 2, false);   // from corner 0 to the diagonal 1-2
                Zip(3, true, 1, true);     // from corner 3
            }
            else
            {
                Zip(0, true, 3, false);    // from corner 1 to the diagonal 0-3
                Zip(2, true, 1, false);    // from corner 2
            }
            // Along the border of the chunk a strip leads into the rock: the neighbour may be drawn with other detail.
            const bool Border[4] = {Y == 0, Y == Quads - 1, X == 0, X == Quads - 1};
            for (int32 K = 0; K < 4; ++K)
            {
                Q.Hem[K] = Border[K] ? Next : INDEX_NONE;
                if (!Border[K]) { continue; }
                for (int32 I = 0; I < Q.Edge[K]; ++I)
                {
                    const int32 V0 = Next + 2 * I, V1 = V0 + 1, V2 = V0 + 2, V3 = V0 + 3;
                    RockTriangles.Append({V0, V1, V2, V2, V1, V3, V0, V2, V1, V2, V3, V1});
                }
                Next += 2 * (Q.Edge[K] + 1);
            }
            Rocks.Add(Q);
        }
    }
    RockTriangles.Append(&Plain[Quads * Quads * 6], Plain.Num() - Quads * Quads * 6);

    Data.Resize(Next);
    const FVector At = SoilMeshes[C]->GetComponentLocation();
    const float Amount = Level == 2 ? 0.6f : 1.f;
    ParallelFor(TEXT("TerraRock"), Rocks.Num(), 48, [&](int32 R)
    {
        const FQuad& Q = Rocks[R];
        struct FPoint { FVector Pos; FVector3f Normal; float Cavity; };
        const auto Eval = [&](float S, float T)
        {
            const float B[4] = {(1.f - S) * (1.f - T), S * (1.f - T), (1.f - S) * T, S * T};
            FVector Pos = FVector::ZeroVector, Normal = FVector::ZeroVector;
            float Here = 0.f;
            for (int32 K = 0; K < 4; ++K) { Pos += Data.Position[Q.I[K]] * B[K]; Normal += Data.Normal[Q.I[K]] * B[K]; Here += Q.W[K] * B[K]; }
            FPoint Out;
            FVector3f Nn = FVector3f(Normal.GetSafeNormal());
            // On ledges one walks and drives: hardly any difference between what is seen and what is felt.
            const float K = Here * Amount * FMath::Lerp(1.f, 0.22f, Ease((Nn.Z - 0.55f) / 0.35f));
            const FVector3f M = FVector3f((At + Pos) * 0.01);
            constexpr float Step = 0.11f;
            const float D = BlockRelief(M);
            const FVector3f Slope = FVector3f(BlockRelief(M + FVector3f(Step, 0.f, 0.f)) - D, BlockRelief(M + FVector3f(0.f, Step, 0.f)) - D, BlockRelief(M + FVector3f(0.f, 0.f, Step)) - D) * (K / Step);
            Out.Pos = Pos + FVector(Nn) * (100.f * K * D);
            Out.Normal = (Nn - (Slope - Nn * FVector3f::DotProduct(Slope, Nn)) * 0.9f).GetSafeNormal();
            Out.Cavity = FMath::Clamp(0.5f + 0.5f * Here * D / kRelief, 0.f, 1.f);
            return Out;
        };
        const auto Put = [&](int32 To, float S, float T, float Behind)
        {
            const FPoint V = Eval(S, T);
            const float B[4] = {(1.f - S) * (1.f - T), S * (1.f - T), (1.f - S) * T, S * T};
            Data.Position[To] = V.Pos - FVector(V.Normal) * Behind;
            Data.Normal[To] = FVector(V.Normal);
            FVector2D U0 = FVector2D::ZeroVector, U1 = U0, U2 = U0, U3 = U0;
            float Rgba[4] = {};
            for (int32 K = 0; K < 4; ++K)
            {
                const int32 F = Q.I[K];
                U0 += Data.UV0[F] * B[K]; U1 += Data.UV1[F] * B[K]; U2 += Data.UV2[F] * B[K]; U3 += Data.UV3[F] * B[K];
                const FColor Col = Data.Color[F];
                Rgba[0] += Col.R * B[K]; Rgba[1] += Col.G * B[K]; Rgba[2] += Col.B * B[K]; Rgba[3] += Col.A * B[K];
            }
            Data.UV0[To] = U0; Data.UV1[To] = U1; Data.UV2[To] = U2;
            if (U3.X < 0.02) { U3.Y = -(0.02 + 0.36 * V.Cavity); }   // how far this spot stands out, for the material
            Data.UV3[To] = U3;
            Data.Color[To] = FColor(uint8(Rgba[0] + 0.5f), uint8(Rgba[1] + 0.5f), uint8(Rgba[2] + 0.5f), uint8(Rgba[3] + 0.5f));
            Data.Along[To] = Data.Along[Q.I[0]];
        };
        for (int32 K = 0; K < 4; ++K)
        {
            for (int32 I = 0; Q.Hem[K] != INDEX_NONE && I <= Q.Edge[K]; ++I)
            {
                const float U = float(I) / float(Q.Edge[K]), S = K < 2 ? U : float(K - 2), T = K < 2 ? float(K) : U;
                Put(Q.Hem[K] + 2 * I, S, T, 0.f);
                Put(Q.Hem[K] + 2 * I + 1, S, T, 90.f);
            }
        }
        for (int32 K = 0, To = Q.First; K < 4; ++K)
        {
            for (int32 I = 0; I <= Q.Edge[K]; ++I) { const float U = float(I) / float(Q.Edge[K]); Put(To++, K < 2 ? U : float(K - 2), K < 2 ? float(K) : U, 0.f); }
        }
    });
    // The skirt, which hides gaps to a neighbour of other detail, stands back so that it does not stick out of a hollow.
    for (int32 Side = 0; Side < 4; ++Side)
    {
        for (int32 K = 0; K < N; ++K)
        {
            const int32 Top = Side == 0 ? K : Side == 1 ? Quads * N + K : Side == 2 ? K * N : K * N + Quads;
            if (W[Top] <= 0.f) { continue; }
            const FVector Back = Data.Normal[Top] * (-130.f * kRelief * W[Top] * Amount);
            Data.Position[N * N + Side * N + K] += Back;
            if (Side < 2 || (K > 0 && K < Quads)) { Data.Position[Top] += Back; }   // corners belong to two sides
        }
    }
    return true;
}