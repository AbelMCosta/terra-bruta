// Draw meshes: build sections merged by material, then coarser levels by vertex clustering. Every copy of a
// point falls in the same cluster and gets the same position, so no level can open cracks between sections.
#include "TerraHumanShape.h"

namespace TerraHuman
{
namespace
{
void GroupOf(int32 Section, int32& Group, float& Slot)
{
    Slot = 0.f;
    switch (Section)
    {
    case SecSkin: case SecLips: case SecStubble: Group = GrpSkin; break;
    case SecSclera: case SecIris: case SecPupil: Group = GrpEye; break;
    case SecHair: Group = GrpHair; break;
    case SecTop: Group = GrpFabric; break;
    case SecTrousers: Group = GrpFabric; Slot = 1.f; break;
    case SecUnder: Group = GrpFabric; Slot = 2.f; break;
    case SecDark: Group = GrpLeather; break;
    case SecGloves: Group = GrpLeather; Slot = 1.f; break;
    case SecBoots: Group = GrpLeather; Slot = 2.f; break;
    case SecHelmet: Group = GrpPlastic; break;
    case SecReflective: Group = GrpReflective; break;
    default: Group = GrpLens; break;
    }
}

// The attributes of vertex I of From, appended to To.
int32 Take(FPart& To, const FPart& From, int32 I, const FVector3f& Pos, const FVector3f& Nrm)
{
    To.Pos.Add(Pos); To.Nrm.Add(Nrm); To.UV.Add(From.UV[I]); To.UV1.Add(From.UV1[I]); To.UV2.Add(From.UV2[I]);
    To.Col.Add(From.Col[I]); To.Tan.Add(From.Tan[I]); To.Flip.Add(From.Flip[I]);
    To.B0.Add(From.B0[I]); To.B1.Add(From.B1[I]); To.W0.Add(From.W0[I]);
    if (From.UV3.Num() > 0) { To.UV3.Add(From.UV3[I]); }
    return To.Pos.Num() - 1;
}

struct FCluster { FVector3f Pos = FVector3f::ZeroVector, Nrm = FVector3f::ZeroVector; int32 Count = 0; };

void Coarsen(const FPart (&Full)[GroupCount], FPart (&Out)[GroupCount], float Scale, float Body, float Head, bool bDetail,
             float Push)
{
    // Cell plus the main direction of the normal, so that the two faces of a thin shell stay apart.
    const auto Key = [=](const FVector3f& P, const FVector3f& N, float Own = 0.f) // Own: a cell size of its own
    {
        const bool bHead = P.Z > 1.54f * Scale;
        const float Cell = (Own > 0.f ? Own : bHead ? Head : Body) * Scale;
        const FVector3f A = N.GetAbs();
        const int32 Axis = A.X > A.Y && A.X > A.Z ? (N.X > 0 ? 0 : 1) : (A.Y > A.Z ? (N.Y > 0 ? 2 : 3) : (N.Z > 0 ? 4 : 5));
        const int64 X = FMath::FloorToInt(P.X / Cell) + 512, Y = FMath::FloorToInt(P.Y / Cell) + 512, Z = FMath::FloorToInt(P.Z / Cell) + 512;
        return ((((X << 11 | Y) << 11 | Z) << 3 | Axis) << 1) | int64(bHead);
    };
    // Eyes keep their shape; small face details stay at full quality or disappear. The middle level also keeps
    // the whole front of the face: it is the same person up close and at 2 m, for a few thousand vertices.
    const auto Fixed = [=](int32 G, const FPart& P, int32 I)
    {
        if (G == GrpEye || P.UV2[I].X > 3.5f) { return true; }
        if (!bDetail || G != GrpSkin) { return false; }
        const FVector3f Q = P.Pos[I] / Scale;
        return Q.X > 0.055f && Q.Z > 1.560f && Q.Z < 1.735f;
    };

    // Which separate surface each vertex is on (vest, shirt, trousers...): a cluster never spans two, or the
    // hem of one is dragged onto the other. Vertices at the same point are one, so cut sections stay joined.
    TArray<int32> Parent, Point[GroupCount];
    TMap<FIntVector, int32> Weld;
    const auto Root = [&Parent](int32 I)
    {
        while (Parent[I] != I) { I = Parent[I] = Parent[Parent[I]]; }
        return I;
    };
    for (int32 G = 0; G < GroupCount; ++G)
    {
        const FPart& In = Full[G];
        for (const FVector3f& P : In.Pos)
        {
            int32& Id = Weld.FindOrAdd(FIntVector(FMath::RoundToInt(P.X * 1e5f), FMath::RoundToInt(P.Y * 1e5f), FMath::RoundToInt(P.Z * 1e5f)), INDEX_NONE);
            if (Id == INDEX_NONE) { Id = Parent.Add(Parent.Num()); }
            Point[G].Add(Id);
        }
        for (int32 T = 0; T + 2 < In.Tri.Num(); T += 3)
        {
            const int32 A = Root(Point[G][In.Tri[T]]);
            Parent[Root(Point[G][In.Tri[T + 1]])] = A;
            Parent[Root(Point[G][In.Tri[T + 2]])] = A;
        }
    }

    // Points on a hem, a neckline or the border of a stripe. At the middle level they are clustered among
    // themselves with a finer cell, so that the edge stays a line instead of turning ragged or opening up.
    TArray<bool> Sharp;
    Sharp.Init(false, Parent.Num());
    if (bDetail)
    {
        TArray<int32> Owner; // group and colour slot first seen at a point
        Owner.Init(INDEX_NONE, Parent.Num());
        for (const int32 G : { int32(GrpFabric), int32(GrpReflective) })
        {
            const FPart& In = Full[G];
            for (int32 T = 0; T + 2 < In.Tri.Num(); T += 3)
            {
                const int32 A = In.Tri[T], B = In.Tri[T + 1], C = In.Tri[T + 2];
                const FVector3f Cross = FVector3f::CrossProduct(In.Pos[C] - In.Pos[A], In.Pos[B] - In.Pos[A]);
                const bool bSliver = Cross.SizeSquared() < 1e-10f; // its direction means nothing
                const FVector3f Face = Cross.GetSafeNormal();
                for (const int32 I : { A, B, C })
                {
                    const int32 Id = Point[G][I], Tag = G * 8 + int32(In.UV3[I].X);
                    if (Owner[Id] == INDEX_NONE) { Owner[Id] = Tag; }
                    else if (Owner[Id] != Tag) { Sharp[Id] = true; }
                    if (!bSliver && FVector3f::DotProduct(Face, In.Nrm[I]) < 0.45f) { Sharp[Id] = true; }
                }
            }
        }
    }
    const auto KeyOf = [&](int32 G, int32 I)
    {
        const FVector3f P = Full[G].Pos[I], N = Full[G].Nrm[I];
        const float Z = P.Z / Scale;
        const bool bEdge = Sharp[Point[G][I]] && Z > 0.99f && Z < 1.57f; // the torso, which is what is looked at
        const int64 K = bEdge ? Key(P, N, 0.012f) | (int64(1) << 37) : Key(P, N);
        return K | (int64(Root(Point[G][I])) << 38);
    };

    TMap<int64, FCluster> Cells;
    for (int32 G = 0; G < GroupCount; ++G)
    {
        const FPart& In = Full[G];
        for (int32 I = 0; I < In.Pos.Num(); ++I)
        {
            if (Fixed(G, In, I)) { continue; }
            FCluster& C = Cells.FindOrAdd(KeyOf(G, I));
            C.Pos += In.Pos[I];
            C.Nrm += In.Nrm[I];
            ++C.Count;
        }
    }
    for (int32 G = 0; G < GroupCount; ++G)
    {
        const FPart& In = Full[G];
        FPart& To = Out[G];
        To = FPart();
        TMap<int64, int32> Made; // cluster and colour slot
        TArray<int32> Map;
        Map.Init(INDEX_NONE, In.Pos.Num());
        for (const int32 I : In.Tri)
        {
            if (Map[I] != INDEX_NONE) { continue; }
            if (Fixed(G, In, I)) { if (bDetail || G == GrpEye) { Map[I] = Take(To, In, I, In.Pos[I], In.Nrm[I]); } continue; }
            const int64 K = KeyOf(G, I);
            int32& R = Made.FindOrAdd((K << 2) | int64(In.UV3[I].X), INDEX_NONE);
            if (R == INDEX_NONE)
            {
                const FCluster& C = Cells[K];
                const FVector3f Normal = C.Nrm.GetSafeNormal(1e-8f, In.Nrm[I]);
                // Coarse cells would let the body through the clothes: what is worn sits a little further out.
                const bool bWorn = G != GrpSkin && G != GrpEye && G != GrpHair;
                R = Take(To, In, I, C.Pos / float(C.Count) + Normal * (bWorn ? Push * Scale : 0.f), Normal);
            }
            Map[I] = R;
        }
        for (int32 T = 0; T + 2 < In.Tri.Num(); T += 3)
        {
            const int32 A = Map[In.Tri[T]], B = Map[In.Tri[T + 1]], C = Map[In.Tri[T + 2]];
            if (A != INDEX_NONE && B != INDEX_NONE && C != INDEX_NONE && A != B && B != C && A != C)
            {
                To.Tri.Add(A); To.Tri.Add(B); To.Tri.Add(C);
            }
        }
    }
}
} // namespace

void BuildLods(FModel& M)
{
    for (FPart& Part : M.Lod[0]) { Part = FPart(); }
    for (int32 S = 0; S < SectionCount; ++S)
    {
        const FPart& In = M.Parts[S];
        int32 Group;
        float Slot;
        GroupOf(S, Group, Slot);
        FPart& To = M.Lod[0][Group];
        const int32 First = To.Pos.Num();
        for (int32 I = 0; I < In.Pos.Num(); ++I)
        {
            Take(To, In, I, In.Pos[I], In.Nrm[I]);
            To.UV3.Add(FVector2f(Slot, 0.f));
        }
        for (const int32 I : In.Tri) { To.Tri.Add(First + I); }
    }
    Coarsen(M.Lod[0], M.Lod[1], M.Scale, 0.023f, 0.0090f, true, 0.0034f);
    Coarsen(M.Lod[0], M.Lod[2], M.Scale, 0.040f, 0.022f, false, 0.0080f);
}
} // namespace TerraHuman
