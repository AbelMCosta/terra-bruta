#include "Vehicles/TerraMeshKit.h"

#include "Algo/Reverse.h"

namespace TerraKit
{
constexpr float SmoothCos = 0.766f; // 40 degrees
constexpr float MaxCell = 0.30f;    // large faces are split this fine so that baked occlusion has vertices

static FVector3f AnyPerp(const FVector3f& N)
{
    return (FMath::Abs(N.Z) < 0.8f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0)).Cross(N).GetSafeNormal();
}

static FVector2f PlanarUV(const FVector3f& P, const FVector3f& N)
{
    const FVector3f A = N.GetAbs();
    if (A.X > A.Y && A.X > A.Z) { return FVector2f(P.Y, -P.Z); }
    if (A.Y > A.Z) { return FVector2f(P.X, -P.Z); }
    return FVector2f(P.X, P.Y);
}

static float SignedArea(const TArray<FVector2f>& P)
{
    float A = 0.f;
    for (int32 I = 0; I < P.Num(); ++I)
    {
        const FVector2f& U = P[I];
        const FVector2f& V = P[(I + 1) % P.Num()];
        A += U.X * V.Y - V.X * U.Y;
    }
    return 0.5f * A;
}

static float Cross2(const FVector2f& A, const FVector2f& B, const FVector2f& C)
{
    return (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
}

// Ear clipping, counter-clockwise input.
static void Triangulate(const TArray<FVector2f>& P, TArray<int32>& Result)
{
    TArray<int32> L;
    for (int32 I = 0; I < P.Num(); ++I) { L.Add(I); }
    while (L.Num() > 2)
    {
        bool bCut = false;
        for (int32 I = 0; I < L.Num() && !bCut; ++I)
        {
            const int32 A = L[(I + L.Num() - 1) % L.Num()], B = L[I], C = L[(I + 1) % L.Num()];
            if (L.Num() > 3 && Cross2(P[A], P[B], P[C]) <= 1e-9f) { continue; }
            bool bInside = false;
            for (int32 K : L)
            {
                if (K == A || K == B || K == C) { continue; }
                if (Cross2(P[A], P[B], P[K]) > 0.f && Cross2(P[B], P[C], P[K]) > 0.f && Cross2(P[C], P[A], P[K]) > 0.f) { bInside = true; break; }
            }
            if (bInside) { continue; }
            Result.Append({ A, B, C });
            L.RemoveAt(I);
            bCut = true;
        }
        if (!bCut) { return; } // self-crossing outline
    }
}
} // namespace TerraKit

int32 FTerraVehSection::Add(const FVector3f& P, const FVector3f& N, const FVector2f& T, const FColor& C)
{
    Pos.Add(FVector(P) * 100.0);
    Nrm.Add(FVector(N));
    UV.Add(FVector2D(T));
    Col.Add(C);
    // Tangent along the U direction of the planar mapping.
    const FVector3f A = N.GetAbs();
    const FVector3f U = A.X > A.Y && A.X > A.Z ? FVector3f(0, 1, 0) : FVector3f(1, 0, 0);
    Tan.Add(FProcMeshTangent(FVector((U - N * U.Dot(N)).GetSafeNormal()), false));
    return Pos.Num() - 1;
}

FVector3f FTerraMesh::WorldNormal(const FVector3f& N) const
{
    // The inverse scale keeps normals right under mirroring and uneven scale.
    const FVector3f S = X.GetScale3D();
    return X.GetRotation().RotateVector(FVector3f(N.X / S.X, N.Y / S.Y, N.Z / S.Z)).GetSafeNormal();
}

int32 FTerraMesh::Vert(const FVector3f& P, const FVector3f& N, float Wear)
{
    const FVector3f W = X.TransformPosition(P), WN = WorldNormal(N);
    const float Dirt = FMath::Clamp(0.85f - (W.Z + GroundZ) / 2.2f, 0.06f, 0.85f);
    const FColor Col(uint8(FMath::Clamp(Wear, 0.f, 1.f) * 255.f), uint8(Dirt * 255.f), 255, Piece);
    if (Turn == 0.f) { return Out().Add(W, WN, TerraKit::PlanarUV(W, WN), Col); }
    const auto Turned = [&](const FVector3f& At) { return TerraKit::PlanarUV(At, WN).GetRotated(Turn); };
    const FVector2f T = Turned(W);
    const int32 Id = Out().Add(W, WN, T, Col);
    const FVector3f Along(Turned(W + FVector3f(1.f, 0.f, 0.f)).X - T.X, Turned(W + FVector3f(0.f, 1.f, 0.f)).X - T.X, Turned(W + FVector3f(0.f, 0.f, 1.f)).X - T.X);
    Out().Tan[Id] = FProcMeshTangent(FVector((Along - WN * Along.Dot(WN)).GetSafeNormal()), false);
    return Id;
}

// Orients the triangle so that its front faces along N (Unreal: clockwise seen from the front).
void FTerraMesh::Tri(int32 A, int32 B, int32 C, const FVector3f& N)
{
    FTerraVehSection& D = Out();
    const FVector Side = (D.Pos[B] - D.Pos[A]).Cross(D.Pos[C] - D.Pos[A]);
    if (Side.Dot(FVector(WorldNormal(N))) > 0.0) { D.Tri.Append({ A, C, B }); }
    else { D.Tri.Append({ A, B, C }); }
}

void FTerraMesh::Face(TArrayView<const FVector3f> P, const FVector3f& N, float Wear)
{
    if (P.Num() == 4)
    {
        Strip(P[0], P[1], P[2], P[3], N, N, N, N, Wear);
        return;
    }
    TArray<int32, TInlineAllocator<16>> Id;
    for (const FVector3f& V : P) { Id.Add(Vert(V, N, Wear)); }
    for (int32 I = 2; I < Id.Num(); ++I) { Tri(Id[0], Id[I - 1], Id[I], N); }
}

// A quad with its own normal at each corner, split into cells when large.
void FTerraMesh::Strip(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D, const FVector3f& Na, const FVector3f& Nb,
                       const FVector3f& Nc, const FVector3f& Nd, float Wear)
{
    const int32 Nu = FMath::Clamp(FMath::CeilToInt32(FMath::Max((B - A).Size(), (C - D).Size()) / TerraKit::MaxCell), 1, 12);
    const int32 Nv = FMath::Clamp(FMath::CeilToInt32(FMath::Max((D - A).Size(), (C - B).Size()) / TerraKit::MaxCell), 1, 12);
    TArray<int32, TInlineAllocator<64>> Id;
    for (int32 V = 0; V <= Nv; ++V)
    {
        for (int32 U = 0; U <= Nu; ++U)
        {
            const float S = float(U) / float(Nu), T = float(V) / float(Nv);
            Id.Add(Vert(FMath::Lerp(FMath::Lerp(A, B, S), FMath::Lerp(D, C, S), T),
                        FMath::Lerp(FMath::Lerp(Na, Nb, S), FMath::Lerp(Nd, Nc, S), T).GetSafeNormal(), Wear));
        }
    }
    const FVector3f N = Na + Nb + Nc + Nd;
    for (int32 V = 0; V < Nv; ++V)
    {
        for (int32 U = 0; U < Nu; ++U)
        {
            const int32 I = V * (Nu + 1) + U;
            Tri(Id[I], Id[I + 1], Id[I + Nu + 2], N);
            Tri(Id[I], Id[I + Nu + 2], Id[I + Nu + 1], N);
        }
    }
}

void FTerraMesh::Box(const FVector3f& Centre, const FVector3f& Half, float Bevel)
{
    NextPiece();
    // Broad bevels that catch the light: big pieces get at least 3.5 cm.
    const float Small = FMath::Min3(Half.X, Half.Y, Half.Z), B = FMath::Min(FMath::Max(Bevel * 1.8f, FMath::Min(0.035f, 0.14f * Small)), 0.45f * Small);
    const FVector3f In = Half - FVector3f(B, B, B);
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        const int32 U = (Axis + 1) % 3, V = (Axis + 2) % 3;
        for (float S : { -1.f, 1.f })
        {
            FVector3f N = FVector3f::ZeroVector;
            N[Axis] = S;
            FVector3f P[4];
            const float Su[4] = { -1, 1, 1, -1 }, Sv[4] = { -1, -1, 1, 1 };
            for (int32 I = 0; I < 4; ++I)
            {
                P[I] = Centre;
                P[I][Axis] += S * Half[Axis];
                P[I][U] += Su[I] * In[U];
                P[I][V] += Sv[I] * In[V];
            }
            Face(MakeArrayView(P, 4), N, 0.f);
        }
        if (B <= 0.f) { continue; }
        // Four chamfers running along this axis.
        for (float Su : { -1.f, 1.f })
        {
            for (float Sv : { -1.f, 1.f })
            {
                FVector3f N = FVector3f::ZeroVector;
                N[U] = Su;
                N[V] = Sv;
                FVector3f P[4] = { Centre, Centre, Centre, Centre };
                for (int32 I = 0; I < 4; ++I)
                {
                    P[I][Axis] += (I == 0 || I == 3 ? -1.f : 1.f) * In[Axis];
                    P[I][U] += Su * (I < 2 ? Half[U] : In[U]);
                    P[I][V] += Sv * (I < 2 ? In[V] : Half[V]);
                }
                Face(MakeArrayView(P, 4), N.GetSafeNormal(), 1.f);
            }
        }
    }
    if (B <= 0.f) { return; }
    for (int32 K = 0; K < 8; ++K)
    {
        const FVector3f S((K & 1) ? 1.f : -1.f, (K & 2) ? 1.f : -1.f, (K & 4) ? 1.f : -1.f);
        FVector3f P[3];
        for (int32 I = 0; I < 3; ++I)
        {
            P[I] = Centre + S * In;
            P[I][I] += S[I] * B;
        }
        Face(MakeArrayView(P, 3), S.GetSafeNormal(), 1.f);
    }
}

void FTerraMesh::Prism(const TArray<FVector2f>& Outline, float Y0, float Y1, float Bevel)
{
    NextPiece();
    TArray<FVector2f> P = Outline;
    if (TerraKit::SignedArea(P) < 0.f) { Algo::Reverse(P); }
    const int32 N = P.Num();
    if (N < 3) { return; }
    if (Y0 > Y1) { Swap(Y0, Y1); }
    const float B = FMath::Min(Bevel * 1.9f, 0.4f * (Y1 - Y0));

    TArray<FVector2f> EdgeN, Inset;
    for (int32 I = 0; I < N; ++I)
    {
        const FVector2f D = (P[(I + 1) % N] - P[I]).GetSafeNormal();
        EdgeN.Add(FVector2f(D.Y, -D.X)); // outward for counter-clockwise
    }
    for (int32 I = 0; I < N; ++I)
    {
        const FVector2f& C = EdgeN[I];
        const FVector2f Mid = (EdgeN[(I + N - 1) % N] + C).GetSafeNormal();
        Inset.Add(P[I] - Mid * (B / FMath::Max(0.35f, Mid.Dot(C))));
    }
    auto P3 = [](const FVector2f& V, float Y) { return FVector3f(V.X, Y, V.Y); };
    for (int32 I = 0; I < N; ++I)
    {
        const int32 J = (I + 1) % N;
        const FVector2f& Prev = EdgeN[(I + N - 1) % N];
        const FVector2f& Next = EdgeN[J];
        const FVector2f& E = EdgeN[I];
        const FVector3f A = P3(Prev.Dot(E) > TerraKit::SmoothCos ? (Prev + E).GetSafeNormal() : E, 0.f);
        const FVector3f C = P3(Next.Dot(E) > TerraKit::SmoothCos ? (Next + E).GetSafeNormal() : E, 0.f);
        Strip(P3(P[I], Y0 + B), P3(P[J], Y0 + B), P3(P[J], Y1 - B), P3(P[I], Y1 - B), A, C, C, A, 0.1f);
        if (B <= 0.f) { continue; }
        for (float S : { -1.f, 1.f })
        {
            const float Side = S < 0.f ? Y0 : Y1;
            const FVector3f Na = (A + FVector3f(0, S, 0)).GetSafeNormal(), Nc = (C + FVector3f(0, S, 0)).GetSafeNormal();
            Strip(P3(P[I], Side - S * B), P3(P[J], Side - S * B), P3(Inset[J], Side), P3(Inset[I], Side), Na, Nc, Nc, Na, 1.f);
        }
    }
    TArray<int32> T;
    TerraKit::Triangulate(Inset, T);
    for (float S : { -1.f, 1.f })
    {
        const FVector3f Nrm(0, S, 0);
        TArray<int32> Id;
        for (const FVector2f& V : Inset) { Id.Add(Vert(P3(V, S < 0.f ? Y0 : Y1), Nrm, 0.f)); }
        for (int32 I = 0; I + 2 < T.Num(); I += 3) { Tri(Id[T[I]], Id[T[I + 1]], Id[T[I + 2]], Nrm); }
    }
}

void FTerraMesh::Lathe(const TArray<FVector2f>& Profile, int32 Segments)
{
    NextPiece();
    const int32 N = Profile.Num();
    TArray<FVector2f> SegN;
    TArray<float> Along; // metres along the profile, for V
    Along.Add(0.f);
    for (int32 I = 0; I + 1 < N; ++I)
    {
        const FVector2f D = (Profile[I + 1] - Profile[I]).GetSafeNormal();
        SegN.Add(FVector2f(-D.Y, D.X)); // (along Y, radial)
        Along.Add(Along[I] + (Profile[I + 1] - Profile[I]).Size());
    }
    for (int32 I = 0; I + 1 < N; ++I)
    {
        const float Length = Along[I + 1] - Along[I];
        if (Length < 1e-5f) { continue; }
        const FVector2f& E = SegN[I];
        const FVector2f Na = I > 0 && SegN[I - 1].Dot(E) > TerraKit::SmoothCos ? (SegN[I - 1] + E).GetSafeNormal() : E;
        const FVector2f Nb = I + 2 < N && SegN[I + 1].Dot(E) > TerraKit::SmoothCos ? (SegN[I + 1] + E).GetSafeNormal() : E;
        const float Wear = Length < 0.02f ? 0.8f : 0.05f;
        const float Around = FMath::Max(Profile[I].Y, Profile[I + 1].Y);
        TArray<int32> A, B;
        for (int32 K = 0; K <= Segments; ++K)
        {
            const float T = 2.f * UE_PI * float(K) / float(Segments), C = FMath::Cos(T), S = FMath::Sin(T);
            A.Add(Vert(FVector3f(C * Profile[I].Y, Profile[I].X, S * Profile[I].Y), FVector3f(C * Na.Y, Na.X, S * Na.Y), Wear));
            B.Add(Vert(FVector3f(C * Profile[I + 1].Y, Profile[I + 1].X, S * Profile[I + 1].Y), FVector3f(C * Nb.Y, Nb.X, S * Nb.Y), Wear));
            const FProcMeshTangent Tangent(FVector(X.GetRotation().RotateVector(FVector3f(-S, 0.f, C))), false);
            Out().UV[A[K]] = FVector2D(T * Around, Along[I]);
            Out().UV[B[K]] = FVector2D(T * Around, Along[I + 1]);
            Out().Tan[A[K]] = Out().Tan[B[K]] = Tangent;
        }
        for (int32 K = 0; K < Segments; ++K)
        {
            const float T = 2.f * UE_PI * (float(K) + 0.5f) / float(Segments);
            const FVector3f Nrm(FMath::Cos(T) * E.Y, E.X, FMath::Sin(T) * E.Y);
            if (Profile[I].Y > 1e-4f) { Tri(A[K], A[K + 1], B[K + 1], Nrm); }
            if (Profile[I + 1].Y > 1e-4f) { Tri(A[K], B[K + 1], B[K], Nrm); }
        }
    }
}

void FTerraMesh::Cylinder(const FVector3f& A, const FVector3f& B, float R, int32 Segments, float Bevel)
{
    const FVector3f D = B - A;
    const float L = D.Size();
    if (L < 1e-4f) { return; }
    const FScope S(*this, A, FQuat4f::FindBetweenNormals(FVector3f(0, 1, 0), D / L).Rotator());
    const float C = FMath::Min3(Bevel * 1.7f, 0.4f * R, 0.4f * L);
    if (C <= 0.f) { Lathe({ { 0.f, 0.f }, { 0.f, R }, { L, R }, { L, 0.f } }, Segments); return; }
    Lathe({ { 0.f, 0.f }, { 0.f, R - C }, { C, R }, { L - C, R }, { L, R - C }, { L, 0.f } }, Segments);
}

void FTerraMesh::Tube(const TArray<FVector3f>& Path, float R, int32 Sides)
{
    NextPiece();
    const int32 N = Path.Num();
    if (N < 2) { return; }
    FVector3f U = TerraKit::AnyPerp((Path[1] - Path[0]).GetSafeNormal());
    TArray<int32> Prev;
    float Along = 0.f;
    for (int32 I = 0; I < N; ++I)
    {
        const FVector3f In = I > 0 ? (Path[I] - Path[I - 1]).GetSafeNormal() : (Path[1] - Path[0]).GetSafeNormal();
        const FVector3f Next = I + 1 < N ? (Path[I + 1] - Path[I]).GetSafeNormal() : In;
        const FVector3f T = (In + Next).GetSafeNormal(1e-6f, In);
        if (I > 0) { Along += (Path[I] - Path[I - 1]).Size(); }
        U = (U - T * U.Dot(T)).GetSafeNormal();
        const FVector3f V = T.Cross(U);
        const float Miter = 1.f / FMath::Max(0.6f, T.Dot(In));
        TArray<int32> Ring;
        TArray<FVector3f> Dir;
        for (int32 K = 0; K <= Sides; ++K)
        {
            const float A = 2.f * UE_PI * float(K) / float(Sides);
            const FVector3f D = U * FMath::Cos(A) + V * FMath::Sin(A);
            Dir.Add(D);
            const int32 Id = Vert(Path[I] + D * (R * Miter), D, 0.1f);
            Out().UV[Id] = FVector2D(Along, A * R);
            Out().Tan[Id] = FProcMeshTangent(FVector(X.GetRotation().RotateVector(T)), false);
            Ring.Add(Id);
        }
        if (I > 0)
        {
            for (int32 K = 0; K < Sides; ++K)
            {
                const FVector3f Mid = Dir[K] + Dir[K + 1];
                Tri(Prev[K], Prev[K + 1], Ring[K + 1], Mid);
                Tri(Prev[K], Ring[K + 1], Ring[K], Mid);
            }
        }
        if (I == 0 || I == N - 1)
        {
            TArray<int32> Cap;
            const FVector3f Nrm = I == 0 ? -T : T;
            for (int32 K = 0; K < Sides; ++K) { Cap.Add(Vert(Path[I] + Dir[K] * (R * Miter), Nrm, 0.3f)); }
            for (int32 K = 2; K < Sides; ++K) { Tri(Cap[0], Cap[K - 1], Cap[K], Nrm); }
        }
        Prev = MoveTemp(Ring);
    }
}

void FTerraMesh::Hose(const FVector3f& A, const FVector3f& B, const FVector3f& Bulge, float R)
{
    R *= 1.3f; // hoses and bolts are drawn a little stout so that they read from a distance
    const ETerraMat Old = Mat;
    TArray<FVector3f> Path;
    constexpr int32 Steps = 12;
    for (int32 I = 0; I <= Steps; ++I)
    {
        const float T = float(I) / float(Steps);
        Path.Add(FMath::Lerp(A, B, T) + Bulge * (4.f * T * (1.f - T)));
    }
    Mat = ETerraMat::Rubber;
    Tube(Path, R, 8);
    Mat = ETerraMat::Steel;
    const FVector3f Da = (Path[1] - Path[0]).GetSafeNormal(), Db = (Path[Steps - 1] - Path[Steps]).GetSafeNormal();
    Cylinder(A - Da * 0.01f, A + Da * 0.05f, R * 1.35f, 8, 0.003f);
    Cylinder(A - Da * 0.03f, A - Da * 0.005f, R * 1.7f, 6, 0.003f);
    Cylinder(B - Db * 0.01f, B + Db * 0.05f, R * 1.35f, 8, 0.003f);
    Cylinder(B - Db * 0.03f, B - Db * 0.005f, R * 1.7f, 6, 0.003f);
    Mat = Old;
}

void FTerraMesh::Weld(const FVector3f& A, const FVector3f& B, float R)
{
    NextPiece();
    const float L = (B - A).Size();
    const int32 N = FMath::Clamp(FMath::CeilToInt32(L / 0.034f), 2, 60);
    const FVector3f T = (B - A).GetSafeNormal(), U = TerraKit::AnyPerp(T), V = T.Cross(U);
    constexpr int32 Sides = 4;
    TArray<int32> Prev;
    for (int32 I = 0; I <= N; ++I)
    {
        const float Rr = R * ((I & 1) ? 1.12f : 0.86f);
        const FVector3f C = FMath::Lerp(A, B, float(I) / float(N));
        TArray<int32> Ring;
        for (int32 K = 0; K <= Sides; ++K)
        {
            const float Ang = 2.f * UE_PI * float(K) / float(Sides);
            const FVector3f D = U * FMath::Cos(Ang) + V * FMath::Sin(Ang);
            Ring.Add(Vert(C + D * Rr, (D + T * ((I & 1) ? 0.3f : -0.3f)).GetSafeNormal(), 0.35f));
        }
        for (int32 K = 0; K < Sides && I > 0; ++K)
        {
            const float Ang = 2.f * UE_PI * (float(K) + 0.5f) / float(Sides);
            const FVector3f D = U * FMath::Cos(Ang) + V * FMath::Sin(Ang);
            Tri(Prev[K], Prev[K + 1], Ring[K + 1], D);
            Tri(Prev[K], Ring[K + 1], Ring[K], D);
        }
        Prev = MoveTemp(Ring);
    }
}

void FTerraMesh::Sheet(const TArray<FVector3f>& Grid, int32 Columns, float Thickness)
{
    NextPiece();
    const int32 Rows = Grid.Num() / FMath::Max(1, Columns);
    if (Rows < 2 || Columns < 2) { return; }
    TArray<FVector3f> N;
    N.SetNum(Grid.Num());
    for (int32 R = 0; R < Rows; ++R)
    {
        for (int32 C = 0; C < Columns; ++C)
        {
            const FVector3f Du = Grid[R * Columns + FMath::Min(C + 1, Columns - 1)] - Grid[R * Columns + FMath::Max(C - 1, 0)];
            const FVector3f Dv = Grid[FMath::Min(R + 1, Rows - 1) * Columns + C] - Grid[FMath::Max(R - 1, 0) * Columns + C];
            N[R * Columns + C] = Du.Cross(Dv).GetSafeNormal(1e-10f, FVector3f(1, 0, 0));
        }
    }
    TArray<float> Run; // way the soil slides, along the middle column
    for (int32 R = 0; R < Rows; ++R) { const int32 I = R * Columns + Columns / 2; Run.Add(R ? Run.Last() + (Grid[I] - Grid[I - Columns]).Size() : 0.f); }
    for (float S : { 1.f, -1.f })
    {
        TArray<int32> Id;
        for (int32 I = 0; I < Grid.Num(); ++I)
        {
            const int32 C = I % Columns, R = I / Columns;
            const bool bRim = C == 0 || R == 0 || C == Columns - 1 || R == Rows - 1;
            Id.Add(Vert(Grid[I] + N[I] * (S * 0.5f * Thickness), N[I] * S, bRim ? 0.7f : 0.05f));
            if (bWorn && Mat == ETerraMat::Steel)
            {
                // Stretched along the way of the soil: the grain of the material becomes brushed streaks.
                const FVector3f Along = X.TransformVector(Grid[FMath::Min(R + 1, Rows - 1) * Columns + C] - Grid[FMath::Max(R - 1, 0) * Columns + C]);
                Out().UV[Id.Last()] = FVector2D(Run[R] * 0.09f, X.TransformPosition(Grid[I]).Y * 1.9f);
                Out().Tan[Id.Last()] = FProcMeshTangent(FVector(Along.GetSafeNormal()), false);
                Worn.Add(Id.Last());
            }
        }
        for (int32 R = 0; R + 1 < Rows; ++R)
        {
            for (int32 C = 0; C + 1 < Columns; ++C)
            {
                const int32 I = R * Columns + C;
                Tri(Id[I], Id[I + 1], Id[I + Columns + 1], N[I] * S);
                Tri(Id[I], Id[I + Columns + 1], Id[I + Columns], N[I] * S);
            }
        }
    }
    TArray<int32> Loop;
    for (int32 C = 0; C < Columns; ++C) { Loop.Add(C); }
    for (int32 R = 1; R < Rows; ++R) { Loop.Add(R * Columns + Columns - 1); }
    for (int32 C = Columns - 2; C >= 0; --C) { Loop.Add((Rows - 1) * Columns + C); }
    for (int32 R = Rows - 2; R > 0; --R) { Loop.Add(R * Columns); }
    FVector3f Mid = FVector3f::ZeroVector;
    for (int32 I : Loop) { Mid += Grid[I] / float(Loop.Num()); }
    for (int32 I = 0; I < Loop.Num(); ++I)
    {
        const int32 A = Loop[I], B = Loop[(I + 1) % Loop.Num()];
        const FVector3f Ha = N[A] * (0.5f * Thickness), Hb = N[B] * (0.5f * Thickness);
        FVector3f Side = (Grid[B] - Grid[A]).Cross(N[A]).GetSafeNormal();
        if (Side.Dot((Grid[A] + Grid[B]) * 0.5f - Mid) < 0.f) { Side = -Side; }
        const FVector3f P[4] = { Grid[A] - Ha, Grid[B] - Hb, Grid[B] + Hb, Grid[A] + Ha };
        Face(MakeArrayView(P, 4), Side, 1.f);
    }
}

void FTerraMesh::Quad(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D)
{
    NextPiece();
    const FVector3f N = (B - A).Cross(C - A).GetSafeNormal();
    const FVector3f P[4] = { A, B, C, D };
    Face(MakeArrayView(P, 4), N, 0.f);
    Face(MakeArrayView(P, 4), -N, 0.f);
}

void FTerraMesh::Bolts(const FVector3f& Centre, float Ring, int32 Count, float Size, float OutDir)
{
    Size *= 1.3f;
    for (int32 I = 0; I < Count; ++I)
    {
        const float A = 2.f * UE_PI * float(I) / float(Count);
        const FVector3f P = Centre + FVector3f(FMath::Cos(A) * Ring, 0.f, FMath::Sin(A) * Ring);
        Cylinder(P, P + FVector3f(0.f, OutDir * Size * 0.25f, 0.f), Size * 1.35f, 6, 0.f); // washer
        Cylinder(P + FVector3f(0.f, OutDir * Size * 0.25f, 0.f), P + FVector3f(0.f, OutDir * Size, 0.f), Size, 6, Size * 0.18f);
    }
}

void FTerraMesh::Grille(const FVector3f& C, const FVector2f& H, int32 Slats, float Depth)
{
    const float Step = 2.f * H.Y / float(Slats);
    for (int32 I = 0; I < Slats; ++I)
    {
        const FScope S(*this, C + FVector3f(0.f, 0.f, -H.Y + (float(I) + 0.5f) * Step), FRotator3f(-32.f, 0.f, 0.f));
        Box(FVector3f::ZeroVector, FVector3f(Depth, H.X, Step * 0.16f), 0.002f);
    }
}

void FTerraMesh::GrilleSide(const FVector3f& C, const FVector2f& H, int32 Slats, float OutDir)
{
    const float Step = 2.f * H.Y / float(Slats);
    for (int32 I = 0; I < Slats; ++I)
    {
        const FScope S(*this, C + FVector3f(0.f, 0.f, -H.Y + (float(I) + 0.5f) * Step), FRotator3f(0.f, 0.f, OutDir * 32.f));
        Box(FVector3f::ZeroVector, FVector3f(H.X, 0.025f, Step * 0.16f), 0.002f);
    }
}

void FTerraMesh::Lug(const FVector3f& Centre, const FVector3f& Half, const FQuat4f& Rot, float Taper)
{
    // Narrows outwards and is open at the bottom, where it meets the carcass.
    NextPiece();
    auto At = [&](float Sx, float Sy, float Z)
    {
        const float K = Z > 0.f ? Taper : 1.f;
        return Centre + Rot.RotateVector(FVector3f(Sx * Half.X * K, Sy * Half.Y * (0.5f + 0.5f * K), Z * Half.Z));
    };
    const FVector3f Top[4] = { At(-1, -1, 1), At(1, -1, 1), At(1, 1, 1), At(-1, 1, 1) };
    const FVector3f Low[4] = { At(-1, -1, -1), At(1, -1, -1), At(1, 1, -1), At(-1, 1, -1) };
    Face(MakeArrayView(Top, 4), Rot.RotateVector(FVector3f(0, 0, 1)), 0.6f);
    for (int32 I = 0; I < 4; ++I)
    {
        const int32 J = (I + 1) % 4;
        const FVector3f P[4] = { Low[I], Low[J], Top[J], Top[I] };
        const FVector3f N = (P[1] - P[0]).Cross(P[3] - P[0]).GetSafeNormal();
        const FVector3f Away = (Low[I] + Low[J]) * 0.5f - (Low[0] + Low[2]) * 0.5f;
        Face(MakeArrayView(P, 4), N.Dot(Away) < 0.f ? -N : N, 0.2f);
    }
}

void FTerraMesh::Pin(const FVector3f& C, float H, float R)
{
    const ETerraMat Old = Mat;
    Mat = ETerraMat::Steel;
    Cylinder(C - FVector3f(0, H, 0), C + FVector3f(0, H, 0), R, 20, 0.006f);
    for (float S : { -1.f, 1.f })
    {
        const FVector3f E = C + FVector3f(0, S * H, 0);
        Mat = ETerraMat::Frame;
        Cylinder(E - FVector3f(0, S * 0.035f, 0), E - FVector3f(0, S * 0.006f, 0), R * 1.55f, 24, 0.006f); // welded boss
        Mat = ETerraMat::Steel;
        const FScope K(*this, E, FRotator3f(35.f, 0.f, 0.f));
        Box(FVector3f(R * 0.9f, S * 0.004f, 0.f), FVector3f(R * 1.1f, 0.006f, R * 0.32f), 0.002f); // keeper plate
        Cylinder(FVector3f(R * 1.6f, S * 0.008f, 0.f), FVector3f(R * 1.6f, S * 0.022f, 0.f), R * 0.2f, 6, 0.002f);
        Cylinder(FVector3f(0.f, S * 0.004f, 0.f), FVector3f(0.f, S * 0.026f, 0.f), R * 0.13f, 8, 0.002f); // grease fitting
    }
    Mat = Old;
}

void FTerraMesh::Finish()
{
    // Occupancy grid of the whole part; every vertex looks along the directions of its hemisphere.
    FBox Bounds(ForceInit);
    for (const FTerraVehSection& D : Sections) { for (const FVector& P : D.Pos) { Bounds += P; } }
    if (!Bounds.IsValid) { return; }
    const double Cell = FMath::Max(double(Fine), Bounds.GetSize().GetMax() / 160.0);
    const FVector Origin = Bounds.Min - FVector(Cell * 2.0);
    const FIntVector Dim(int32(Bounds.GetSize().X / Cell) + 5, int32(Bounds.GetSize().Y / Cell) + 5, int32(Bounds.GetSize().Z / Cell) + 5);
    TBitArray<> Solid(false, Dim.X * Dim.Y * Dim.Z);
    auto Index = [&](const FVector& P)
    {
        const FVector L = (P - Origin) / Cell;
        const int32 Ix = FMath::FloorToInt32(L.X), Iy = FMath::FloorToInt32(L.Y), Iz = FMath::FloorToInt32(L.Z);
        return Ix < 0 || Iy < 0 || Iz < 0 || Ix >= Dim.X || Iy >= Dim.Y || Iz >= Dim.Z ? int32(INDEX_NONE) : (Iz * Dim.Y + Iy) * Dim.X + Ix;
    };
    for (int32 M = 0; M < TerraMatCount; ++M)
    {
        if (ETerraMat(M) == ETerraMat::Glass) { continue; } // lets light through
        const FTerraVehSection& D = Sections[M];
        for (int32 T = 0; T + 2 < D.Tri.Num(); T += 3)
        {
            const FVector A = D.Pos[D.Tri[T]], B = D.Pos[D.Tri[T + 1]], C = D.Pos[D.Tri[T + 2]];
            const int32 N = FMath::Clamp(FMath::CeilToInt32(FMath::Max3((B - A).Size(), (C - A).Size(), (C - B).Size()) / (Cell * 0.7)), 1, 40);
            for (int32 I = 0; I <= N; ++I)
            {
                for (int32 J = 0; I + J <= N; ++J)
                {
                    const int32 K = Index(A + (B - A) * (double(I) / N) + (C - A) * (double(J) / N));
                    if (K != INDEX_NONE) { Solid[K] = true; }
                }
            }
        }
    }
    TArray<FVector> Dirs;
    for (int32 K = 0; K < 27; ++K)
    {
        if (K != 13) { Dirs.Add(FVector(K % 3 - 1, (K / 3) % 3 - 1, K / 9 - 1).GetSafeNormal()); }
    }
    const double Reach[4] = { 2.2, 4.0, 7.0, 12.0 }; // cells
    for (int32 M = 0; M < TerraMatCount; ++M)
    {
        if (ETerraMat(M) == ETerraMat::Mud) { continue; } // its colours are the soil itself
        FTerraVehSection& D = Sections[M];
        for (int32 V = 0; V < D.Pos.Num(); ++V)
        {
            double Sum = 0.0, Hidden = 0.0, Near = 0.0;
            for (const FVector& Dir : Dirs)
            {
                const double W = Dir.Dot(D.Nrm[V]);
                if (W < 0.2) { continue; }
                Sum += W;
                for (int32 R = 0; R < 4; ++R)
                {
                    const int32 K = Index(D.Pos[V] + D.Nrm[V] * (Cell * 0.9) + Dir * (Cell * Reach[R]));
                    if (K == INDEX_NONE || !Solid[K]) { continue; }
                    Hidden += W * (1.0 - 0.2 * R);
                    if (R < 2) { Near += W; }
                    break;
                }
            }
            if (Sum <= 0.0) { continue; }
            D.Col[V].B = uint8(FMath::Clamp(1.0 - 0.85 * Hidden / Sum, 0.08, 1.0) * 255.0);
            // Mud and grease collect where pieces meet, never on exposed edges.
            const double Cavity = FMath::Clamp(1.6 * Near / Sum, 0.0, 1.0), Dirt = double(D.Col[V].G) / 255.0;
            D.Col[V].G = uint8(FMath::Clamp(FMath::Max(Dirt, Dirt * 0.5 + Cavity * 0.7), 0.0, 1.0) * 255.0);
            if (Smear && ETerraMat(M) == ETerraMat::Steel && FMath::Abs(D.Nrm[V].Y) < 0.6 && D.Nrm[V].Z < 0.95 && D.Tan[V].TangentX.Z < 0.5)
            {
                // Loose pieces of the same face, such as cutting edges, follow it.
                D.UV[V] = FVector2D(D.Pos[V].Z * 0.004, D.Pos[V].Y * 0.013);
                D.Tan[V] = FProcMeshTangent((FVector::UpVector - D.Nrm[V] * D.Nrm[V].Z).GetSafeNormal(), false);
                Worn.AddUnique(V);
            }
        }
    }
    FTerraVehSection& Bare = Sections[int32(ETerraMat::Steel)];
    for (int32 V : Worn)
    {
        const FVector Q = Bare.Pos[V] * 0.01;
        const float Cloud = FMath::PerlinNoise3D(Q * 2.3 + 7.7), Soil = FMath::Clamp(Smear ? Smear(Q) : FMath::SmoothStep(0.05f, 0.55f, float(FMath::PerlinNoise3D(Q * 2.9 + 3.1))), 0.f, 1.f);
        FColor& C = Bare.Col[V];
        C.G = uint8(FMath::Clamp(FMath::Lerp(0.30f + 0.12f * Cloud, 1.f, Soil), 0.f, 1.f) * 255.f);
        C.R = uint8(FMath::Clamp(FMath::Lerp(0.52f + 0.18f * Cloud, 0.05f, Soil), 0.f, 1.f) * 255.f);
        C.A = 255; // the dull end of the piece variation
    }
}

void FTerraMesh::Create(UProceduralMeshComponent* Mesh) const
{
    for (int32 I = 0; I < TerraMatCount; ++I)
    {
        const FTerraVehSection& D = Sections[I];
        if (D.Tri.Num() > 0) { Mesh->CreateMeshSection(I, D.Pos, D.Tri, D.Nrm, D.UV, D.Col, D.Tan, false); }
    }
}

int32 FTerraMesh::NumTriangles() const
{
    int32 N = 0;
    for (const FTerraVehSection& D : Sections) { N += D.Tri.Num() / 3; }
    return N;
}
