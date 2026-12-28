// Distance field primitives, surface nets and the small rigid meshes.
#include "TerraHumanShape.h"

#include "Async/ParallelFor.h"

namespace TerraHuman
{
namespace
{
float SMin(float A, float B, float K)
{
    const float H = FMath::Max(K - FMath::Abs(A - B), 0.f) / K;
    return FMath::Min(A, B) - H * H * K * 0.25f;
}

bool IsLeft(int32 Bone) { return (Bone >= ClavL && Bone <= ThumbL) || (Bone >= ThighL && Bone <= FootL); }
bool IsRight(int32 Bone) { return (Bone >= ClavR && Bone <= ThumbR) || (Bone >= ThighR && Bone <= FootR); }

void PickWeights(const FField& Skin, const FVector3f& P, uint8& B0, uint8& B1, float& W0)
{
    TArray<float, TInlineAllocator<64>> D;
    float Best = 1e9f;
    for (const FPrim& Prim : Skin.Prims)
    {
        float Dist = Prim.bCut ? 1e9f : Prim.Distance(P);
        // Left limbs never drag vertices of the right side, and the other way round.
        if ((IsLeft(Prim.Bone) && P.Y > 0.015f) || (IsRight(Prim.Bone) && P.Y < -0.015f)) { Dist = 1e9f; }
        D.Add(Dist);
        Best = FMath::Min(Best, Dist);
    }
    float Sum[BoneCount] = {};
    for (int32 I = 0; I < D.Num(); ++I)
    {
        if (D[I] < Best + 0.12f) { Sum[Skin.Prims[I].Bone] += FMath::Exp(-(D[I] - Best) / 0.018f); }
    }
    int32 A = 0, B = -1;
    for (int32 I = 1; I < BoneCount; ++I) { if (Sum[I] > Sum[A]) { A = I; } }
    for (int32 I = 0; I < BoneCount; ++I) { if (I != A && Sum[I] > 0.f && (B < 0 || Sum[I] > Sum[B])) { B = I; } }
    B0 = uint8(A);
    B1 = uint8(B < 0 ? A : B);
    W0 = B < 0 ? 1.f : Sum[A] / FMath::Max(Sum[A] + Sum[B], 1e-6f);
}

} // namespace

int32 AddVertex(FPart& Part, const FVector3f& P, const FVector3f& N, uint8 B0, uint8 B1, float W0)
{
    Part.Pos.Add(P);
    Part.Nrm.Add(N);
    Part.UV.Add(FVector2f::ZeroVector);
    // Mud climbs from the boots upwards.
    const float Dirt = FMath::Clamp(1.1f - P.Z * 0.6f, 0.15f, 1.f);
    const float Noise = FMath::Frac(FMath::Sin(P.X * 127.1f + P.Y * 311.7f + P.Z * 74.7f) * 43758.5453f);
    Part.UV1.Add(FVector2f::ZeroVector);
    Part.UV2.Add(FVector2f(FMath::Abs(Noise), 0.f));
    Part.Col.Add(FColor(uint8(Dirt * 255.f), uint8(FMath::Clamp(0.4f + N.Z * 0.6f, 0.f, 1.f) * 255.f), 255, 0));
    Part.Tan.Add(FVector3f::ForwardVector);
    Part.Flip.Add(0);
    Part.B0.Add(B0);
    Part.B1.Add(B1);
    Part.W0.Add(W0);
    return Part.Pos.Num() - 1;
}

// Unreal front faces are clockwise: cross(C - A, B - A) points out of the surface.
void AddTri(FPart& Part, int32 A, int32 B, int32 C)
{
    const FVector3f Face = FVector3f::CrossProduct(Part.Pos[C] - Part.Pos[A], Part.Pos[B] - Part.Pos[A]);
    if (Face.SizeSquared() < 1e-14f) { return; }
    if (FVector3f::DotProduct(Face, Part.Nrm[A] + Part.Nrm[B] + Part.Nrm[C]) < 0.f) { Swap(B, C); }
    Part.Tri.Add(A);
    Part.Tri.Add(B);
    Part.Tri.Add(C);
}
float FPrim::Distance(const FVector3f& P) const
{
    if (Type == Cone)
    {
        const FVector3f Ab = B - A;
        const float T = FMath::Clamp(FVector3f::DotProduct(P - A, Ab) / FMath::Max(Ab.SizeSquared(), 1e-8f), 0.f, 1.f);
        return (P - A - Ab * T).Size() - FMath::Lerp(R.X, R.Y, T);
    }
    if (Type == Ellipsoid)
    {
        const FVector3f Q = P - A;
        const FVector3f U(Q.X / R.X, Q.Y / R.Y, Q.Z / R.Z);
        const float K0 = U.Size();
        const float K1 = FVector3f(U.X / R.X, U.Y / R.Y, U.Z / R.Z).Size();
        return K1 > 1e-6f ? K0 * (K0 - 1.f) / K1 : -R.GetMin();
    }
    // Rounded box: R = half extents, B.X = rounding.
    const FVector3f Q = (P - A).GetAbs() - R + FVector3f(B.X);
    const FVector3f Out(FMath::Max(Q.X, 0.f), FMath::Max(Q.Y, 0.f), FMath::Max(Q.Z, 0.f));
    return Out.Size() + FMath::Min(Q.GetMax(), 0.f) - B.X;
}

void FField::Cone(const FVector3f& A, const FVector3f& B, float Ra, float Rb, int32 Bone, float Blend)
{
    FPrim P;
    P.Type = FPrim::Cone; P.A = A; P.B = B; P.R = FVector3f(Ra, Rb, 0.f); P.Bone = uint8(Bone); P.Blend = Blend;
    Prims.Add(P);
}
void FField::Ball(const FVector3f& C, const FVector3f& Radii, int32 Bone, float Blend, bool bCut)
{
    FPrim P;
    P.Type = FPrim::Ellipsoid; P.A = C; P.R = Radii; P.Bone = uint8(Bone); P.Blend = Blend; P.bCut = bCut;
    Prims.Add(P);
}
void FField::Box(const FVector3f& C, const FVector3f& Half, float Round, int32 Bone, float Blend)
{
    FPrim P;
    P.Type = FPrim::Box; P.A = C; P.R = Half; P.B = FVector3f(Round, 0.f, 0.f); P.Bone = uint8(Bone); P.Blend = Blend;
    Prims.Add(P);
}
void FField::Cut(const FVector3f& A, const FVector3f& B, float R, float Blend)
{
    Cone(A, B, R, R, 0, Blend);
    Prims.Last().bCut = true;
}
float FField::Eval(const FVector3f& P) const
{
    float D = 10.f;
    for (const FPrim& Prim : Prims)
    {
        const float E = Prim.Distance(P);
        if (Prim.bCut) { D = -SMin(-D, E, Prim.Blend); }
        else { D = SMin(D, E, Prim.Blend); }
    }
    return D;
}

void Polygonise(FModel& M, const FField& Skin, TFunctionRef<float(const FVector3f&)> Field, const FVector3f& Min,
                const FVector3f& Max, float Cell, TFunctionRef<ESection(const FVector3f&)> Classify)
{
    const int32 NX = FMath::CeilToInt((Max.X - Min.X) / Cell) + 1;
    const int32 NY = FMath::CeilToInt((Max.Y - Min.Y) / Cell) + 1;
    const int32 NZ = FMath::CeilToInt((Max.Z - Min.Z) / Cell) + 1;
    TArray<float> Grid;
    Grid.SetNumUninitialized(NX * NY * NZ);
    auto Id = [NX, NY](int32 X, int32 Y, int32 Z) { return (Z * NY + Y) * NX + X; };
    auto At = [&Min, Cell](float X, float Y, float Z) { return Min + FVector3f(X, Y, Z) * Cell; };

    // Narrow band: blocks far from the surface are filled with one value.
    constexpr int32 Block = 4;
    const int32 KX = (NX + Block - 1) / Block, KY = (NY + Block - 1) / Block, KZ = (NZ + Block - 1) / Block;
    ParallelFor(KX * KY * KZ, [&](int32 Index) // fields are pure functions
    {
        const int32 BX = (Index % KX) * Block, BY = (Index / KX % KY) * Block, BZ = (Index / (KX * KY)) * Block;
        const float Centre = Field(At(BX + 1.5f, BY + 1.5f, BZ + 1.5f));
        const bool bFar = FMath::Abs(Centre) > Cell * 4.5f;
        for (int32 Z = BZ; Z < FMath::Min(BZ + Block, NZ); ++Z)
        for (int32 Y = BY; Y < FMath::Min(BY + Block, NY); ++Y)
        for (int32 X = BX; X < FMath::Min(BX + Block, NX); ++X)
        {
            // The border is always outside so that every surface closes.
            const bool bBorder = X == 0 || Y == 0 || Z == 0 || X == NX - 1 || Y == NY - 1 || Z == NZ - 1;
            const float D = bFar ? Centre : Field(At(float(X), float(Y), float(Z)));
            Grid[Id(X, Y, Z)] = bBorder ? FMath::Max(D, Cell * 0.5f) : D;
        }
    });

    // One vertex per cell that the surface crosses.
    TArray<FVector3f> CellPos, CellNrm;
    TArray<int32> CellVert;
    CellVert.Init(INDEX_NONE, NX * NY * NZ);
    for (int32 Z = 0; Z < NZ - 1; ++Z)
    for (int32 Y = 0; Y < NY - 1; ++Y)
    for (int32 X = 0; X < NX - 1; ++X)
    {
        float C[8];
        int32 Inside = 0;
        for (int32 K = 0; K < 8; ++K)
        {
            C[K] = Grid[Id(X + (K & 1), Y + ((K >> 1) & 1), Z + ((K >> 2) & 1))];
            Inside += C[K] < 0.f ? 1 : 0;
        }
        if (Inside == 0 || Inside == 8) { continue; }
        FVector3f Sum = FVector3f::ZeroVector;
        int32 Count = 0;
        for (int32 A = 0; A < 8; ++A)
        {
            for (int32 Bit = 1; Bit <= 4; Bit <<= 1)
            {
                const int32 B = A | Bit;
                if (B == A || (C[A] < 0.f) == (C[B] < 0.f)) { continue; }
                const float T = C[A] / (C[A] - C[B]);
                const FVector3f Pa(float(A & 1), float((A >> 1) & 1), float((A >> 2) & 1));
                const FVector3f Pb(float(B & 1), float((B >> 1) & 1), float((B >> 2) & 1));
                Sum += FMath::Lerp(Pa, Pb, T);
                ++Count;
            }
        }
        CellVert[Id(X, Y, Z)] = CellPos.Add(At(float(X), float(Y), float(Z)) + Sum * (Cell / float(Count)));
    }

    // Weights once per cell vertex, then vertices are shared inside each section.
    const int32 Num = CellPos.Num();
    TArray<uint8> B0, B1;
    TArray<float> W0;
    TArray<uint8> Open;
    Open.SetNumUninitialized(Num);
    B0.SetNumUninitialized(Num);
    B1.SetNumUninitialized(Num);
    W0.SetNumUninitialized(Num);
    CellNrm.SetNumUninitialized(Num);
    ParallelFor(Num, [&](int32 I)
    {
        const float E = Cell * 0.5f;
        const FVector3f P = CellPos[I];
        CellNrm[I] = FVector3f(Field(P + FVector3f(E, 0, 0)) - Field(P - FVector3f(E, 0, 0)),
                               Field(P + FVector3f(0, E, 0)) - Field(P - FVector3f(0, E, 0)),
                               Field(P + FVector3f(0, 0, E)) - Field(P - FVector3f(0, 0, E)))
                         .GetSafeNormal(1e-8f, FVector3f::UpVector);
        PickWeights(Skin, P, B0[I], B1[I], W0[I]);
        // Cavity: how soon the surface closes in along the normal.
        float Shut = 0.f;
        for (const float D : { 0.007f, 0.018f, 0.038f })
        {
            Shut += FMath::Clamp((D - Field(P + CellNrm[I] * D)) / D, 0.f, 1.f);
        }
        Open[I] = uint8(FMath::Clamp(1.f - Shut * 0.55f, 0.f, 1.f) * 255.f);
    });
    TArray<int32> Remap;
    Remap.Init(INDEX_NONE, Num * SectionCount);

    TArray<FVector3f> Sum;
    Sum.Init(FVector3f::ZeroVector, Num);
    auto Quad = [&](int32 A, int32 B, int32 C, int32 D)
    {
        const int32 Cv[4] = { CellVert[A], CellVert[B], CellVert[C], CellVert[D] };
        if (Cv[0] < 0 || Cv[1] < 0 || Cv[2] < 0 || Cv[3] < 0) { return; }
        const ESection S = Classify((CellPos[Cv[0]] + CellPos[Cv[1]] + CellPos[Cv[2]] + CellPos[Cv[3]]) * 0.25f);
        FPart& Part = M.Parts[S];
        int32 Out[4];
        for (int32 K = 0; K < 4; ++K)
        {
            int32& R = Remap[int32(S) * Num + Cv[K]];
            if (R == INDEX_NONE)
            {
                R = AddVertex(Part, CellPos[Cv[K]], CellNrm[Cv[K]], B0[Cv[K]], B1[Cv[K]], W0[Cv[K]]);
                Part.Col[R].B = Open[Cv[K]];
            }
            Out[K] = R;
        }
        AddTri(Part, Out[0], Out[1], Out[2]);
        AddTri(Part, Out[0], Out[2], Out[3]);
        // Face normal of the quad, turned the way the field points.
        FVector3f Face = FVector3f::CrossProduct(CellPos[Cv[2]] - CellPos[Cv[0]], CellPos[Cv[3]] - CellPos[Cv[1]]);
        const FVector3f Way = CellNrm[Cv[0]] + CellNrm[Cv[1]] + CellNrm[Cv[2]] + CellNrm[Cv[3]];
        if (FVector3f::DotProduct(Face, Way) < 0.f) { Face = -Face; }
        for (int32 K = 0; K < 4; ++K) { Sum[Cv[K]] += Face; }
    };
    for (int32 Z = 1; Z < NZ - 1; ++Z)
    for (int32 Y = 1; Y < NY - 1; ++Y)
    for (int32 X = 1; X < NX - 1; ++X)
    {
        const bool In = Grid[Id(X, Y, Z)] < 0.f;
        if (In != (Grid[Id(X + 1, Y, Z)] < 0.f)) { Quad(Id(X, Y - 1, Z - 1), Id(X, Y, Z - 1), Id(X, Y, Z), Id(X, Y - 1, Z)); }
        if (In != (Grid[Id(X, Y + 1, Z)] < 0.f)) { Quad(Id(X - 1, Y, Z - 1), Id(X, Y, Z - 1), Id(X, Y, Z), Id(X - 1, Y, Z)); }
        if (In != (Grid[Id(X, Y, Z + 1)] < 0.f)) { Quad(Id(X - 1, Y - 1, Z), Id(X, Y - 1, Z), Id(X, Y, Z), Id(X - 1, Y, Z)); }
    }
    // At a hem or a brim the gradient picks one face or the other from vertex to vertex, which shades as
    // teeth: there the normal of the mesh itself is used, which runs evenly along the edge.
    for (int32 I = 0; I < Num; ++I)
    {
        const FVector3f N = Sum[I].GetSafeNormal(1e-12f, CellNrm[I]);
        if (FVector3f::DotProduct(N, CellNrm[I]) > 0.94f) { continue; }
        for (int32 S = 0; S < SectionCount; ++S)
        {
            const int32 R = Remap[S * Num + I];
            if (R != INDEX_NONE) { M.Parts[S].Nrm[R] = N; }
        }
    }
}

void AddTube(FModel& M, ESection Section, const TArray<FVector3f>& Path, float Radius, int32 Bone, int32 Sides)
{
    FPart& Part = M.Parts[Section];
    const int32 First = Part.Pos.Num();
    for (int32 I = 0; I < Path.Num(); ++I)
    {
        const FVector3f T = (Path[FMath::Min(I + 1, Path.Num() - 1)] - Path[FMath::Max(I - 1, 0)])
                                .GetSafeNormal(1e-8f, FVector3f::ForwardVector);
        const FVector3f Ref = FMath::Abs(T.Z) < 0.9f ? FVector3f::UpVector : FVector3f::ForwardVector;
        const FVector3f U = FVector3f::CrossProduct(T, Ref).GetSafeNormal();
        const FVector3f W = FVector3f::CrossProduct(T, U);
        // Ends taper so that the tube does not look cut.
        const float R = Radius * ((I == 0 || I == Path.Num() - 1) ? 0.55f : 1.f);
        for (int32 S = 0; S < Sides; ++S)
        {
            const float A = 2.f * UE_PI * float(S) / float(Sides);
            const FVector3f N = U * FMath::Cos(A) + W * FMath::Sin(A);
            AddVertex(Part, Path[I] + N * R, N, uint8(Bone), uint8(Bone), 1.f);
        }
    }
    for (int32 I = 0; I + 1 < Path.Num(); ++I)
    {
        for (int32 S = 0; S < Sides; ++S)
        {
            const int32 A = First + I * Sides + S, B = First + I * Sides + (S + 1) % Sides;
            AddTri(Part, A, B, B + Sides);
            AddTri(Part, A, B + Sides, A + Sides);
        }
    }
}

void AddSphereCap(FModel& M, ESection Section, const FVector3f& Centre, float Radius, float El0, float El1, float Az,
                  int32 Bone, bool bDoubleSided)
{
    FPart& Part = M.Parts[Section];
    constexpr int32 NE = 8, NA = 14;
    for (int32 Side = 0; Side < (bDoubleSided ? 2 : 1); ++Side)
    {
        const int32 First = Part.Pos.Num();
        for (int32 E = 0; E <= NE; ++E)
        {
            const float El = FMath::Lerp(El0, El1, float(E) / NE);
            for (int32 A = 0; A <= NA; ++A)
            {
                const float Azim = FMath::Lerp(-Az, Az, float(A) / NA);
                const FVector3f N(FMath::Cos(El) * FMath::Cos(Azim), FMath::Cos(El) * FMath::Sin(Azim), FMath::Sin(El));
                AddVertex(Part, Centre + N * Radius, Side == 0 ? N : -N, uint8(Bone), uint8(Bone), 1.f);
            }
        }
        for (int32 E = 0; E < NE; ++E)
        {
            for (int32 A = 0; A < NA; ++A)
            {
                const int32 I = First + E * (NA + 1) + A;
                AddTri(Part, I, I + 1, I + NA + 2);
                AddTri(Part, I, I + NA + 2, I + NA + 1);
            }
        }
    }
}

void AddSphereDisc(FModel& M, ESection Section, const FVector3f& Centre, float Radius, float Angle, int32 Bone)
{
    FPart& Part = M.Parts[Section];
    constexpr int32 NR = 4, NS = 20;
    const int32 First = Part.Pos.Num();
    for (int32 R = 0; R <= NR; ++R)
    {
        const float T = Angle * float(R) / NR;
        for (int32 S = 0; S < NS; ++S)
        {
            const float A = 2.f * UE_PI * float(S) / NS;
            const FVector3f N(FMath::Cos(T), FMath::Sin(T) * FMath::Cos(A), FMath::Sin(T) * FMath::Sin(A));
            AddVertex(Part, Centre + N * Radius, N, uint8(Bone), uint8(Bone), 1.f);
        }
    }
    for (int32 R = 0; R < NR; ++R)
    {
        for (int32 S = 0; S < NS; ++S)
        {
            const int32 A = First + R * NS + S, B = First + R * NS + (S + 1) % NS;
            AddTri(Part, A, B, B + NS);
            AddTri(Part, A, B + NS, A + NS);
        }
    }
}
} // namespace TerraHuman
