// Panel work for the mesh kit: bevelled slabs, creased skins, struts and caked mud.
#include "Vehicles/TerraMeshKit.h"

void FTerraMesh::Slab(const TArray<FVector3f>& P, const FVector3f& OutDir, float Thick, float Bevel)
{
    const int32 N = P.Num();
    if (N < 3) { return; }
    NextPiece();
    FVector3f Nrm = FVector3f::ZeroVector, Mid = FVector3f::ZeroVector;
    for (int32 I = 0; I < N; ++I) { Nrm += P[I].Cross(P[(I + 1) % N]); Mid += P[I] / float(N); }
    Nrm = Nrm.GetSafeNormal();
    if (Nrm.Dot(OutDir) < 0.f) { Nrm = -Nrm; }
    const float B = FMath::Min(Bevel * 1.8f, 0.8f * Thick);
    TArray<FVector3f> Edge, Top, Low, Back;
    for (int32 I = 0; I < N; ++I)
    {
        FVector3f E = (P[(I + 1) % N] - P[I]).Cross(Nrm).GetSafeNormal();
        if (E.Dot(0.5f * (P[I] + P[(I + 1) % N]) - Mid) < 0.f) { E = -E; }
        Edge.Add(E);
    }
    for (int32 I = 0; I < N; ++I)
    {
        const FVector3f M = (Edge[(I + N - 1) % N] + Edge[I]).GetSafeNormal();
        Top.Add(P[I] - M * (B / FMath::Max(0.4f, M.Dot(Edge[I]))));
        Low.Add(P[I] - Nrm * B);
        Back.Add(P[I] - Nrm * Thick);
    }
    Face(MakeArrayView(Top), Nrm, 0.f);
    Face(MakeArrayView(Back), -Nrm, 0.f);
    for (int32 I = 0; I < N; ++I)
    {
        const int32 J = (I + 1) % N;
        const FVector3f C[4] = { Low[I], Low[J], Top[J], Top[I] }, S[4] = { Back[I], Back[J], Low[J], Low[I] };
        Face(MakeArrayView(C, 4), (Edge[I] + Nrm).GetSafeNormal(), 0.9f);
        Face(MakeArrayView(S, 4), Edge[I], 0.1f);
    }
}

void FTerraMesh::Strut(const FVector3f& A, const FVector3f& B, const FVector3f& OutDir, float HalfWidth, float HalfDepth, float Bevel)
{
    const FScope S(*this, 0.5f * (A + B), FRotationMatrix44f::MakeFromXZ(B - A, OutDir).Rotator());
    Box(FVector3f::ZeroVector, FVector3f(0.5f * (B - A).Size(), HalfWidth, HalfDepth), Bevel);
}

void FTerraMesh::Skin(const TArray<FVector3f>& G, int32 Cols, const FVector3f& Inside, bool bOutward)
{
    NextPiece();
    const int32 Rows = G.Num() / FMath::Max(1, Cols);
    if (Rows < 2 || Cols < 2) { return; }
    TArray<FVector3f> F;
    float Sign = 0.f;
    for (int32 R = 0; R + 1 < Rows; ++R)
    {
        for (int32 C = 0; C + 1 < Cols; ++C)
        {
            const FVector3f &A = G[R * Cols + C], &B = G[R * Cols + C + 1], &D = G[(R + 1) * Cols + C + 1], &E = G[(R + 1) * Cols + C];
            const FVector3f Cr = (D - A).Cross(E - B);
            Sign += Cr.Dot(0.25f * (A + B + D + E) - Inside);
            F.Add(Cr.GetSafeNormal(1.e-12f, FVector3f::ZeroVector));
        }
    }
    if ((Sign < 0.f) == bOutward) { for (FVector3f& N : F) { N = -N; } }
    // A corner is shaded smooth with the neighbours that bend less than 40 degrees.
    auto Corner = [&](int32 R, int32 C, const FVector3f& Own)
    {
        FVector3f Sum = FVector3f::ZeroVector;
        for (int32 Dr = -1; Dr <= 0; ++Dr)
        {
            for (int32 Dc = -1; Dc <= 0; ++Dc)
            {
                if (R + Dr < 0 || C + Dc < 0 || R + Dr >= Rows - 1 || C + Dc >= Cols - 1) { continue; }
                const FVector3f& N = F[(R + Dr) * (Cols - 1) + C + Dc];
                if (N.Dot(Own) > 0.766f) { Sum += N; }
            }
        }
        return Sum.GetSafeNormal(1.e-8f, Own);
    };
    for (int32 R = 0; R + 1 < Rows; ++R)
    {
        for (int32 C = 0; C + 1 < Cols; ++C)
        {
            const FVector3f& N = F[R * (Cols - 1) + C];
            if (N.IsNearlyZero()) { continue; }
            Strip(G[R * Cols + C], G[R * Cols + C + 1], G[(R + 1) * Cols + C + 1], G[(R + 1) * Cols + C],
                  Corner(R, C, N), Corner(R, C + 1, N), Corner(R + 1, C + 1, N), Corner(R + 1, C, N), 0.05f);
        }
    }
}

// A crust that sinks into the surface where there is no mud: its outline is where the two meet, so it is always organic.
void FTerraMesh::Mud(TFunctionRef<void(float, float, FVector3f&, FVector3f&, float&)> Surface, int32 Nu, int32 Nv, float Thick)
{
    const ETerraMat Old = Mat;
    Mat = ETerraMat::Mud;
    TArray<FVector3f> P, Dir, N;
    TArray<float> H;
    for (int32 V = 0; V <= Nv; ++V)
    {
        for (int32 U = 0; U <= Nu; ++U)
        {
            FVector3f Q, M;
            float Bias = 0.f;
            Surface(float(U) / float(Nu), float(V) / float(Nv), Q, M, Bias);
            // Bent coordinates keep the edges from lining up with the noise grid.
            const FVector W0 = FVector(X.TransformPosition(Q)), W = W0 + 0.11 * FVector(FMath::PerlinNoise3D(W0 * 5.1 + 9.2), FMath::PerlinNoise3D(W0 * 5.1 + 21.7), FMath::PerlinNoise3D(W0 * 5.1 + 33.4));
            const double A = Bias + 0.9 * FMath::PerlinNoise3D(W * 2.7 + 5.3) + 0.5 * FMath::PerlinNoise3D(W * 7.9 + 1.7) + 0.10 * FMath::PerlinNoise3D(W * 14.0);
            H.Add(float(A));
            Dir.Add(M);
            P.Add(Q + M * (Thick * FMath::Clamp(float(A) * 2.4f, -0.7f, 1.f)));
        }
    }
    N.SetNumZeroed(P.Num());
    TArray<int32> T;
    for (int32 V = 0; V < Nv; ++V)
    {
        for (int32 U = 0; U < Nu; ++U)
        {
            const int32 I = V * (Nu + 1) + U;
            for (const FIntVector& K : { FIntVector(I, I + 1, I + Nu + 2), FIntVector(I, I + Nu + 2, I + Nu + 1) })
            {
                FVector3f F = (P[K.Y] - P[K.X]).Cross(P[K.Z] - P[K.X]);
                if (F.Dot(Dir[K.X] + Dir[K.Y] + Dir[K.Z]) < 0.f) { F = -F; }
                N[K.X] += F; N[K.Y] += F; N[K.Z] += F;
            }
        }
    }
    // Triangles across the outline are cut where the crust has no thickness left, which gives a smooth edge.
    TMap<FIntPoint, int32> Cuts;
    auto Cut = [&](int32 A, int32 B)
    {
        const FIntPoint Key(FMath::Min(A, B), FMath::Max(A, B));
        if (const int32* Old1 = Cuts.Find(Key)) { return *Old1; }
        const float F = H[Key.X] / (H[Key.X] - H[Key.Y]);
        const FVector3f Q = FMath::Lerp(P[Key.X], P[Key.Y], F), D = FMath::Lerp(Dir[Key.X], Dir[Key.Y], F), M = FMath::Lerp(N[Key.X], N[Key.Y], F);
        P.Add(Q); Dir.Add(D); N.Add(M); H.Add(0.f);
        return Cuts.Add(Key, P.Num() - 1);
    };
    for (int32 V = 0; V < Nv; ++V)
    {
        for (int32 U = 0; U < Nu; ++U)
        {
            const int32 I = V * (Nu + 1) + U;
            for (const FIntVector& K : { FIntVector(I, I + 1, I + Nu + 2), FIntVector(I, I + Nu + 2, I + Nu + 1) })
            {
                TArray<int32, TInlineAllocator<4>> R;
                for (int32 E = 0; E < 3; ++E)
                {
                    const int32 A = K[E], B = K[(E + 1) % 3];
                    if (H[A] > 0.f) { R.Add(A); }
                    if ((H[A] > 0.f) != (H[B] > 0.f)) { R.Add(Cut(A, B)); }
                }
                for (int32 E = 1; E + 1 < R.Num(); ++E) { T.Append({ R[0], R[E], R[E + 1] }); }
            }
        }
    }
    TArray<int32> Id;
    Id.Init(INDEX_NONE, P.Num());
    for (int32 I = 0; I < T.Num(); I += 3)
    {
        for (int32 K = 0; K < 3; ++K)
        {
            const int32 S = T[I + K];
            if (Id[S] != INDEX_NONE) { continue; }
            Id[S] = Vert(P[S], N[S].GetSafeNormal(1.e-12f, Dir[S]), 0.f);
            const float Shade = FMath::Clamp(0.85f + 0.5f * H[S], 0.7f, 1.25f); // thick crust dries lighter
            const float Thin = 1.f - FMath::Clamp(H[S] * 5.f, 0.f, 1.f); // dry dust towards the edge
            Out().Col[Id[S]] = FColor(uint8(FMath::Lerp(48.f * Shade, 70.f, Thin)), uint8(FMath::Lerp(27.f * Shade, 43.f, Thin)), uint8(FMath::Lerp(14.f * Shade, 23.f, Thin)), uint8(FMath::Lerp(60.f, 10.f, Thin)));
        }
        Tri(Id[T[I]], Id[T[I + 1]], Id[T[I + 2]], N[T[I]] + N[T[I + 1]] + N[T[I + 2]]);
    }
    Mat = Old;
}