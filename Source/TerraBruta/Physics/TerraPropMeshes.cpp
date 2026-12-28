#include "Physics/TerraPropMeshes.h"

#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "TerraTypes.h"

namespace TerraPropMeshes
{
namespace
{
constexpr float kM = 100.f; // metres to centimetres: the builders below think in metres

struct FVert
{
    FVector3f P, N, T;
    FVector2f UV;
    FColor C;
};

// Growing triangle soup with one index list per material slot.
struct FBuf
{
    TArray<FVert> V;
    TArray<TPair<FName, TArray<int32>>> Slots;

    TArray<int32>& Slot(FName Name)
    {
        for (TPair<FName, TArray<int32>>& S : Slots) { if (S.Key == Name) { return S.Value; } }
        return Slots.Emplace_GetRef(Name, TArray<int32>()).Value;
    }
    int32 Add(const FVector3f& P, const FVector3f& N, const FVector3f& T, const FVector2f& UV, const FColor& C)
    {
        return V.Add({P, N, T, UV, C});
    }
    // Winding is chosen from the normals, so callers never have to think about it.
    void Tri(TArray<int32>& I, int32 A, int32 B, int32 C) const
    {
        const FVector3f Face = FVector3f::CrossProduct(V[C].P - V[A].P, V[B].P - V[A].P);
        const bool bFlip = FVector3f::DotProduct(Face, V[A].N + V[B].N + V[C].N) < 0.f;
        I.Add(A);
        I.Add(bFlip ? C : B);
        I.Add(bFlip ? B : C);
    }
};

const FName NBark(TEXT("Bark")), NFoliage(TEXT("Foliage")), NWood(TEXT("Wood")), NRock(TEXT("Rock")), NChain(TEXT("Chain"));

uint8 Byte(float F) { return uint8(FMath::Clamp(FMath::RoundToInt(F * 255.f), 0, 255)); }
FColor Rgb(float R, float G, float B) { return FColor(Byte(R), Byte(G), Byte(B), 255); }

FVector3f Perp(const FVector3f& D)
{
    const FVector3f Ref = FMath::Abs(D.Z) < 0.9f ? FVector3f(0, 0, 1) : FVector3f(1, 0, 0);
    return FVector3f::CrossProduct(D, Ref).GetSafeNormal();
}

// Tapered tube through Points. UV: U runs around (Repeat times), V in metres along it.
// Lobes > 0 swells the start of the tube into root buttresses.
void Tube(FBuf& B, FName Slot, const TArray<FVector3f>& Points, const TArray<float>& Radii, int32 Sides, float Repeat,
    float Wind0, float Wind1, float Phase, float Ao, bool bClosed = false)
{
    const int32 N = Points.Num();
    const int32 First = B.V.Num();
    FVector3f X = Perp((Points[1] - Points[0]).GetSafeNormal());
    float Along = 0.f;
    for (int32 i = 0; i < N; ++i)
    {
        const FVector3f Prev = i > 0 ? Points[i - 1] : (bClosed ? Points[N - 2] : Points[0]);
        const FVector3f Next = i < N - 1 ? Points[i + 1] : (bClosed ? Points[1] : Points[N - 1]);
        const FVector3f D = (Next - Prev).GetSafeNormal();
        X = (X - D * FVector3f::DotProduct(X, D)).GetSafeNormal(); // parallel transport: no twisting
        const FVector3f Y = FVector3f::CrossProduct(D, X);
        if (i > 0) { Along += (Points[i] - Points[i - 1]).Size(); }
        const float W = FMath::Lerp(Wind0, Wind1, float(i) / float(N - 1));
        for (int32 s = 0; s <= Sides; ++s)
        {
            const float A = 2.f * UE_PI * float(s) / float(Sides);
            const FVector3f Out = X * FMath::Cos(A) + Y * FMath::Sin(A);
            B.Add(Points[i] + Out * Radii[i], Out, D, FVector2f(Repeat * float(s) / float(Sides), Along), Rgb(W, Phase, Ao));
        }
    }
    TArray<int32>& I = B.Slot(Slot);
    for (int32 i = 0; i < N - 1; ++i)
    {
        for (int32 s = 0; s < Sides; ++s)
        {
            const int32 A = First + i * (Sides + 1) + s, C = A + Sides + 1;
            B.Tri(I, A, A + 1, C);
            B.Tri(I, A + 1, C + 1, C);
        }
    }
}

// Flat disc closing a cut trunk. UV is centred on the pith (0.5, 0.5).
void Disc(FBuf& B, const FVector3f& C, const FVector3f& N, float R, int32 Sides, float Jag, FRandomStream& Rand)
{
    const FVector3f X = Perp(N), Y = FVector3f::CrossProduct(N, X);
    const FColor Col = Rgb(0.f, Rand.FRand(), 1.f);
    const int32 Mid = B.Add(C, N, X, FVector2f(0.5f, 0.5f), Col);
    for (int32 s = 0; s <= Sides; ++s)
    {
        const float A = 2.f * UE_PI * float(s) / float(Sides);
        const FVector3f Out = X * FMath::Cos(A) + Y * FMath::Sin(A);
        const float Up = (s % Sides) ? Rand.FRandRange(-Jag, Jag) : 0.f;
        B.Add(C + Out * R + N * Up, N, X, FVector2f(0.5f + 0.5f * FMath::Cos(A), 0.5f + 0.5f * FMath::Sin(A)), Col);
    }
    TArray<int32>& I = B.Slot(NWood);
    for (int32 s = 0; s < Sides; ++s) { B.Tri(I, Mid, Mid + 1 + s, Mid + 2 + s); }
}

// Foliage card from Base along Dir, bent downwards by Droop. V = 0 at the twig, 1 at the tip.
// Normals lean away from Centre so that the crown is lit as one soft volume.
void Card(FBuf& B, const FVector3f& Base, const FVector3f& Dir, const FVector3f& Side, float Width, float Length,
    float Droop, int32 Segments, const FVector3f& Centre, float Wind, float Phase, float Ao)
{
    const FVector3f D = Dir.GetSafeNormal();
    const FVector3f S = (Side - D * FVector3f::DotProduct(Side, D)).GetSafeNormal();
    const FVector3f Flat = FVector3f::CrossProduct(S, D);
    const FVector3f N0 = Flat.Z < 0.f ? -Flat : Flat;
    const int32 First = B.V.Num();
    for (int32 i = 0; i <= Segments; ++i)
    {
        const float T = float(i) / float(Segments);
        const FVector3f P = Base + D * (Length * T) - FVector3f(0, 0, Droop * Length * T * T);
        const FVector3f N = (N0 * 0.6f + (P - Centre).GetSafeNormal() * 0.8f).GetSafeNormal();
        const FColor C = Rgb(FMath::Min(1.f, Wind * (0.6f + 0.4f * T)), Phase, FMath::Lerp(Ao, 1.f, 0.4f * T));
        B.Add(P - S * (Width * 0.5f), N, S, FVector2f(0.f, T), C);
        B.Add(P + S * (Width * 0.5f), N, S, FVector2f(1.f, T), C);
    }
    TArray<int32>& I = B.Slot(NFoliage);
    for (int32 i = 0; i < Segments; ++i)
    {
        const int32 A = First + i * 2;
        B.Tri(I, A, A + 1, A + 2);
        B.Tri(I, A + 1, A + 3, A + 2);
    }
}

FMeshDescription ToDescription(const FBuf& B)
{
    FMeshDescription D;
    FStaticMeshAttributes At(D);
    At.Register();
    D.ReserveNewVertices(B.V.Num());
    D.ReserveNewVertexInstances(B.V.Num());
    TVertexAttributesRef<FVector3f> Pos = At.GetVertexPositions();
    TVertexInstanceAttributesRef<FVector3f> Normals = At.GetVertexInstanceNormals();
    TVertexInstanceAttributesRef<FVector3f> Tangents = At.GetVertexInstanceTangents();
    TVertexInstanceAttributesRef<float> Signs = At.GetVertexInstanceBinormalSigns();
    TVertexInstanceAttributesRef<FVector2f> Uvs = At.GetVertexInstanceUVs();
    TVertexInstanceAttributesRef<FVector4f> Colors = At.GetVertexInstanceColors();
    TPolygonGroupAttributesRef<FName> Names = At.GetPolygonGroupMaterialSlotNames();
    TArray<FVertexInstanceID> Ids;
    Ids.Reserve(B.V.Num());
    for (const FVert& V : B.V)
    {
        const FVertexID Vert = D.CreateVertex();
        Pos[Vert] = V.P * kM;
        const FVertexInstanceID Id = D.CreateVertexInstance(Vert);
        Normals[Id] = V.N;
        Tangents[Id] = V.T;
        Signs[Id] = 1.f;
        Uvs.Set(Id, 0, V.UV);
        // The builder re-encodes to sRGB; decoding here makes the material read exactly V.C / 255.
        const FLinearColor L(V.C);
        Colors[Id] = FVector4f(L.R, L.G, L.B, L.A);
        Ids.Add(Id);
    }
    for (const TPair<FName, TArray<int32>>& S : B.Slots)
    {
        const FPolygonGroupID Group = D.CreatePolygonGroup();
        Names[Group] = S.Key;
        for (int32 i = 0; i + 2 < S.Value.Num(); i += 3)
        {
            // Sliver triangles (tips of cones) would only cost time.
            const FVector3f& P0 = B.V[S.Value[i]].P;
            const FVector3f& P1 = B.V[S.Value[i + 1]].P;
            const FVector3f& P2 = B.V[S.Value[i + 2]].P;
            if (FVector3f::CrossProduct(P1 - P0, P2 - P0).SizeSquared() < 1e-14f) { continue; }
            const FVertexInstanceID Tri[3] = {Ids[S.Value[i]], Ids[S.Value[i + 1]], Ids[S.Value[i + 2]]};
            D.CreateTriangle(Group, MakeArrayView(Tri, 3));
        }
    }
    return D;
}

struct FSlotMaterial { FName Key; UMaterialInterface* Value; };

UStaticMesh* Build(UObject* Outer, const TCHAR* Name, const TArray<FBuf>& Lods, const TArray<float>& Screen,
    const TArray<FSlotMaterial>& Materials)
{
    UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, MakeUniqueObjectName(Outer, UStaticMesh::StaticClass(), Name), RF_Transient);
    TArray<FStaticMaterial> Slots;
    for (const FSlotMaterial& M : Materials)
    {
        FStaticMaterial S(M.Value, M.Key);
#if WITH_EDITORONLY_DATA
        S.ImportedMaterialSlotName = M.Key;
#endif
        Slots.Add(S);
    }
    Mesh->SetStaticMaterials(Slots);

    TArray<FMeshDescription> Descriptions;
    Descriptions.Reserve(Lods.Num());
    for (const FBuf& B : Lods)
    {
        // The builder pairs sections with materials by position, not by name: a cut trunk adds its wood before the leaves.
        FBuf Ordered = B;
        Ordered.Slots.StableSort([&Materials](const TPair<FName, TArray<int32>>& L, const TPair<FName, TArray<int32>>& R)
        {
            const auto Place = [&Materials](FName Key) { return Materials.IndexOfByPredicate([Key](const FSlotMaterial& M) { return M.Key == Key; }); };
            return Place(L.Key) < Place(R.Key);
        });
        Descriptions.Add(ToDescription(Ordered));
    }
    TArray<const FMeshDescription*> Pointers;
    for (const FMeshDescription& D : Descriptions) { Pointers.Add(&D); }
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bFastBuild = true;
    Params.bCommitMeshDescription = false;
    Params.bMarkPackageDirty = false;
    Mesh->BuildFromMeshDescriptions(Pointers, Params);
    if (FStaticMeshRenderData* Data = Mesh->GetRenderData())
    {
        for (int32 i = 0; i < Screen.Num() && i < MAX_STATIC_MESH_LODS; ++i) { Data->ScreenSize[i].Default = Screen[i]; }
    }
    return Mesh;
}

UMaterialInterface* Load(const TCHAR* Name)
{
    const FString Path = FString::Printf(TEXT("/Game/Terra/Props/%s.%s"), Name, Name);
    if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet)) { return M; }
    UE_LOG(LogTerra, Warning, TEXT("Props: material %s is missing (run Tools/Editor/build_props.py); using a plain one"), *Path);
    return UMaterial::GetDefaultMaterial(MD_Surface);
}

// Trunk centre line with a gentle, seeded bend; index 0 is below ground when there are roots.
void Trunk(FBuf& B, FRandomStream& Rand, float Height, float R0, float TopRadius, float Power, bool bRoots, int32 Sides,
    int32 Rings, TFunctionRef<FVector3f(float)> Line)
{
    TArray<FVector3f> P;
    TArray<float> R;
    if (bRoots)
    {
        P.Add(FVector3f(0, 0, -0.55f)); R.Add(R0 * 0.5f);
        P.Add(FVector3f(0, 0, -0.25f)); R.Add(R0 * 2.0f);
        P.Add(FVector3f(0, 0, -0.02f)); R.Add(R0 * 1.75f);
        P.Add(FVector3f(0, 0, 0.12f));  R.Add(R0 * 1.35f);
        P.Add(FVector3f(0, 0, 0.35f));  R.Add(R0 * 1.12f);
    }
    else
    {
        P.Add(FVector3f(0, 0, 0.32f)); R.Add(R0 * 1.12f);
    }
    for (int32 i = 1; i <= Rings; ++i)
    {
        const float T = float(i) / float(Rings);
        const float Z = FMath::Lerp(0.6f, Height, T);
        P.Add(Line(Z));
        R.Add(FMath::Max(TopRadius, R0 * FMath::Pow(1.f - Z / (Height * 1.02f), Power)));
    }
    Tube(B, NBark, P, R, Sides, 2.f, 0.f, 0.25f, 0.f, 0.9f);
    if (!bRoots) { Disc(B, P[0], FVector3f(0, 0, -1), R[0], Sides, 0.03f, Rand); return; }
    // Broken-off roots reaching into the soil, visible once the tree is torn out.
    const int32 Roots = 5;
    for (int32 i = 0; i < Roots && Sides >= 6; ++i)
    {
        const float A = 2.f * UE_PI * (float(i) + Rand.FRandRange(-0.3f, 0.3f)) / float(Roots);
        const FVector3f Out(FMath::Cos(A), FMath::Sin(A), 0.f);
        const float L = Rand.FRandRange(0.6f, 1.2f);
        Tube(B, NBark, {Out * R0 * 0.8f + FVector3f(0, 0, 0.02f), Out * (R0 + L * 0.45f) - FVector3f(0, 0, 0.12f), Out * (R0 + L) - FVector3f(0, 0, 0.45f)},
            {R0 * 0.55f, R0 * 0.32f, R0 * 0.08f}, 5, 1.f, 0.f, 0.f, 0.f, 0.7f);
    }
}
} // namespace

FMaterials LoadMaterials()
{
    FMaterials M;
    M.BarkPine = Load(TEXT("M_BarkPine"));
    M.BarkBirch = Load(TEXT("M_BarkBirch"));
    M.Needles = Load(TEXT("M_Needles"));
    M.Leaves = Load(TEXT("M_Leaves"));
    M.WoodCut = Load(TEXT("M_WoodCut"));
    M.Rock = Load(TEXT("M_Rock"));
    M.Chain = Load(TEXT("M_Chain"));
    return M;
}

UStaticMesh* Pine(UObject* Outer, int32 Seed, bool bRoots, const FMaterials& M, FTerraTreeShape& Out)
{
    TArray<FBuf> Lods;
    for (int32 Lod = 0; Lod < 3; ++Lod)
    {
        FRandomStream Rand(Seed * 7919 + 13); // same tree in every LOD
        const float H = Rand.FRandRange(11.f, 17.f), R0 = H * Rand.FRandRange(0.0105f, 0.0135f);
        const float Reach = H * Rand.FRandRange(0.15f, 0.2f), Start = H * Rand.FRandRange(0.12f, 0.3f);
        const float BendA = Rand.FRandRange(0.f, 6.28f), Bend = Rand.FRandRange(0.05f, 0.25f);
        auto Line = [&](float Z)
        {
            const float T = Z / H, K = Bend * T * T + 0.05f * FMath::Sin(T * 7.f + BendA);
            return FVector3f(FMath::Cos(BendA) * K, FMath::Sin(BendA) * K, Z);
        };
        Out = {H, R0, Reach, Start};
        FBuf B;
        Trunk(B, Rand, H, R0, 0.012f, 0.85f, bRoots, Lod == 0 ? 12 : (Lod == 1 ? 7 : 4), Lod == 0 ? 12 : (Lod == 1 ? 6 : 3), Line);

        FRandomStream Crown(Seed * 104729 + 7);
        const int32 Skip = Lod == 2 ? 2 : 1;
        int32 Whorl = 0;
        for (float Z = Start; Z < H - 0.25f; ++Whorl)
        {
            const float T = (Z - Start) / (H - Start); // 0 lowest branches .. 1 leader
            const int32 Count = 4 + Crown.RandHelper(3);
            const float Turn = Crown.FRandRange(0.f, 6.28f);
            for (int32 k = 0; k < Count; ++k)
            {
                // Every random number is drawn in every LOD, so that the shape does not jump.
                const float A = Turn + 6.283f * (float(k) + Crown.FRandRange(-0.25f, 0.25f)) / float(Count);
                const float Shape = FMath::Pow(1.f - T, 0.75f) * FMath::Min(1.f, 0.65f + 2.f * T);
                const float L = FMath::Max(0.25f, Reach * Shape * Crown.FRandRange(0.75f, 1.15f));
                const float Rise = FMath::Lerp(-0.25f, 0.75f, T) + Crown.FRandRange(-0.12f, 0.12f);
                const float Phase = Crown.FRand(), Dz = Crown.FRandRange(-0.12f, 0.12f), Dead = Crown.FRand();
                if (Whorl % Skip) { continue; }
                if (T < 0.08f && Dead < 0.5f && Lod < 2) // bare dead branches at the bottom of the crown
                {
                    const FVector3f O(FMath::Cos(A), FMath::Sin(A), -0.25f), P = Line(Z + Dz);
                    Tube(B, NBark, {P, P + O * L * 0.5f}, {0.02f, 0.006f}, 3, 1.f, 0.1f, 0.3f, Phase, 0.6f);
                    continue;
                }
                const FVector3f Radial(FMath::Cos(A), FMath::Sin(A), 0.f);
                const FVector3f Dir = (Radial + FVector3f(0, 0, Rise)).GetSafeNormal();
                const FVector3f SideV = FVector3f::CrossProduct(FVector3f(0, 0, 1), Radial);
                const FVector3f P0 = Line(Z + Dz), Centre = Line(FMath::Max(0.f, Z - 0.6f));
                auto At = [&](float S) { return P0 + Dir * (L * S) - FVector3f(0, 0, 0.16f * L * S * S); }; // sags under its weight
                if (Lod == 0)
                {
                    const float Br = FMath::Max(0.008f, R0 * 0.16f * (L / Reach));
                    Tube(B, NBark, {At(0.f), At(0.5f), At(0.92f)}, {Br, Br * 0.6f, 0.004f}, 4, 1.f, 0.05f, 0.5f, Phase, 0.55f);
                    const int32 Steps = FMath::Clamp(FMath::RoundToInt(L / 0.34f), 2, 7);
                    for (int32 s = 0; s < Steps; ++s)
                    {
                        const float S = FMath::Lerp(0.18f, 0.95f, float(s) / float(Steps - 1));
                        const float Len = FMath::Lerp(0.75f, 0.4f, S) * FMath::Clamp(L / 1.5f, 0.55f, 1.15f);
                        const float Tilt = 0.25f * FMath::Sin(Phase * 40.f + float(s) * 2.1f);
                        for (int32 Hand = -1; Hand <= 1; Hand += 2)
                        {
                            const FVector3f Cd = Dir * 0.75f + SideV * (0.8f * float(Hand)) + FVector3f(0, 0, 0.1f);
                            const FVector3f Cs = FVector3f::CrossProduct(FVector3f(0, 0, 1), Cd) + FVector3f(0, 0, Tilt);
                            Card(B, At(S), Cd, Cs, Len * 0.55f, Len, 0.22f, 2, Centre, 0.3f + 0.6f * S, Phase, FMath::Lerp(0.35f, 0.85f, S));
                        }
                    }
                    Card(B, At(0.8f), Dir, SideV, 0.34f, 0.2f * L + 0.28f, 0.15f, 1, Centre, 0.95f, Phase, 0.9f);
                }
                else
                {
                    // One bough card along the branch; the nearer LOD adds a second, tilted one.
                    const float Wide = (Lod == 1 ? 0.62f : 0.95f) * FMath::Max(L, 0.6f);
                    Card(B, At(0.08f), Dir, SideV, Wide, L * 1.05f, 0.16f, Lod == 1 ? 2 : 1, Centre, 0.7f, Phase, 0.55f);
                    if (Lod == 1) { Card(B, At(0.1f), Dir, SideV * 0.6f + FVector3f(0, 0, 0.8f), Wide * 0.6f, L, 0.16f, 1, Centre, 0.7f, Phase, 0.55f); }
                }
            }
            Z += FMath::Lerp(0.55f, 0.3f, T) * (H / 14.f);
        }
        // Leader shoot.
        const FVector3f Tip = Line(H - 0.45f);
        Card(B, Tip, FVector3f(0, 0, 1), FVector3f(1, 0, 0), 0.4f, 0.75f, 0.f, 1, Tip - FVector3f(0, 0, 1), 1.f, 0.5f, 0.9f);
        Card(B, Tip, FVector3f(0, 0, 1), FVector3f(0, 1, 0), 0.4f, 0.75f, 0.f, 1, Tip - FVector3f(0, 0, 1), 1.f, 0.5f, 0.9f);
        Lods.Add(MoveTemp(B));
    }
    return Build(Outer, TEXT("TerraPine"), Lods, {1.f, 0.28f, 0.09f}, {{NBark, M.BarkPine}, {NFoliage, M.Needles}, {NWood, M.WoodCut}});
}

UStaticMesh* Birch(UObject* Outer, int32 Seed, bool bRoots, const FMaterials& M, FTerraTreeShape& Out)
{
    TArray<FBuf> Lods;
    for (int32 Lod = 0; Lod < 3; ++Lod)
    {
        FRandomStream Rand(Seed * 6151 + 29);
        const float H = Rand.FRandRange(8.f, 13.f), R0 = H * Rand.FRandRange(0.009f, 0.012f);
        const float Reach = H * Rand.FRandRange(0.2f, 0.26f), Start = H * Rand.FRandRange(0.22f, 0.36f);
        const float BendA = Rand.FRandRange(0.f, 6.28f), Bend = Rand.FRandRange(0.3f, 0.9f);
        auto Line = [&](float Z)
        {
            const float T = Z / H, K = Bend * T * T + 0.12f * FMath::Sin(T * 6.f + BendA);
            return FVector3f(FMath::Cos(BendA) * K, FMath::Sin(BendA) * K, Z);
        };
        Out = {H, R0, Reach, Start};
        FBuf B;
        Trunk(B, Rand, H * 0.96f, R0, 0.012f, 0.75f, bRoots, Lod == 0 ? 10 : (Lod == 1 ? 6 : 4), Lod == 0 ? 12 : (Lod == 1 ? 6 : 3), Line);

        FRandomStream Crown(Seed * 15485863 + 3);
        const int32 Branches = 34;
        for (int32 b = 0; b < Branches; ++b)
        {
            const float T = float(b) / float(Branches - 1);
            const float Z = FMath::Lerp(Start, H * 0.95f, T);
            const float A = 2.4f * float(b) + Crown.FRandRange(-0.4f, 0.4f); // golden angle
            const float Oval = FMath::Sqrt(FMath::Max(0.05f, 1.f - FMath::Square((T - 0.35f) / 0.72f)));
            const float L = Reach * Oval * Crown.FRandRange(0.8f, 1.2f);
            const float Rise = Crown.FRandRange(0.7f, 1.3f), Phase = Crown.FRand();
            const FVector3f Radial(FMath::Cos(A), FMath::Sin(A), 0.f);
            const FVector3f Dir = (Radial + FVector3f(0, 0, Rise)).GetSafeNormal();
            const FVector3f SideV = FVector3f::CrossProduct(FVector3f(0, 0, 1), Radial);
            const FVector3f P0 = Line(Z), Centre = Line(FMath::Lerp(Start, H, 0.45f));
            auto At = [&](float S) { return P0 + Dir * (L * 1.2f * S) - FVector3f(0, 0, 0.35f * L * S * S * S); };
            if (Lod < 2)
            {
                const float Br = FMath::Max(0.008f, R0 * 0.26f * (1.f - 0.6f * T));
                Tube(B, NBark, {At(0.f), At(0.35f), At(0.7f), At(1.f)}, {Br, Br * 0.65f, Br * 0.35f, 0.003f}, Lod == 0 ? 5 : 3, 1.f, 0.05f, 0.7f, Phase, 0.6f);
            }
            const int32 Clusters = 7;
            for (int32 c = 0; c < Clusters; ++c)
            {
                const float S = FMath::Lerp(0.3f, 1.f, float(c) / float(Clusters - 1));
                const float Ang = Crown.FRandRange(0.f, 6.28f), Size = Crown.FRandRange(0.65f, 1.0f), Roll = Crown.FRandRange(-0.6f, 0.6f);
                if (Lod == 1 && (c & 1)) { continue; }
                if (Lod == 2 && (c % 3 || (b & 1))) { continue; }
                const float K = Size * (Lod == 0 ? 0.8f : (Lod == 1 ? 1.25f : 2.1f));
                const FVector3f Hang = SideV * FMath::Cos(Ang) + Radial * FMath::Sin(Ang) + FVector3f(0, 0, Roll - 0.35f);
                const FVector3f S1 = FVector3f::CrossProduct(FVector3f(0, 0, 1), Hang) + FVector3f(0, 0, Roll);
                const float Ao = FMath::Lerp(0.4f, 0.95f, S);
                Card(B, At(S), Hang, S1, K * 0.85f, K, 0.35f, Lod == 0 ? 2 : 1, Centre, 0.4f + 0.6f * S, Phase, Ao);
                if (Lod < 2) { Card(B, At(S), Hang + Dir * 0.8f, FVector3f::CrossProduct(Hang, S1) + S1 * 0.3f, K * 0.8f, K * 0.95f, 0.3f, 1, Centre, 0.4f + 0.6f * S, Phase, Ao); }
            }
        }
        Lods.Add(MoveTemp(B));
    }
    return Build(Outer, TEXT("TerraBirch"), Lods, {1.f, 0.28f, 0.09f}, {{NBark, M.BarkBirch}, {NFoliage, M.Leaves}, {NWood, M.WoodCut}});
}

UStaticMesh* Bush(UObject* Outer, int32 Seed, const FMaterials& M)
{
    // Separate clumps of leaves on their own stems, broad below and ragged above, with gaps between.
    // x, y, z, radius in metres. Three kinds: a low uneven one, a taller upright one and a wide sprawling one.
    const int32 Kind = FMath::Abs(Seed) % 3;
    static const FVector4f Low[] = {FVector4f(0.42f, 0.06f, 0.30f, 0.34f), FVector4f(-0.38f, 0.30f, 0.26f, 0.30f), FVector4f(-0.16f, -0.44f, 0.24f, 0.28f),
        FVector4f(0.00f, 0.04f, 0.62f, 0.32f), FVector4f(-0.62f, -0.10f, 0.20f, 0.18f), FVector4f(0.36f, -0.30f, 0.72f, 0.18f)};
    static const FVector4f Tall[] = {FVector4f(0.42f, 0.08f, 0.34f, 0.40f), FVector4f(-0.40f, 0.26f, 0.42f, 0.36f), FVector4f(-0.08f, -0.44f, 0.30f, 0.34f),
        FVector4f(0.04f, 0.04f, 0.86f, 0.36f), FVector4f(-0.24f, -0.08f, 1.16f, 0.32f), FVector4f(0.30f, -0.18f, 1.02f, 0.28f), FVector4f(0.08f, 0.14f, 1.42f, 0.25f)};
    static const FVector4f Wide[] = {FVector4f(0.68f, 0.10f, 0.20f, 0.32f), FVector4f(-0.66f, 0.28f, 0.24f, 0.34f), FVector4f(-0.20f, -0.62f, 0.18f, 0.26f),
        FVector4f(0.08f, 0.56f, 0.22f, 0.28f), FVector4f(-0.06f, -0.02f, 0.40f, 0.36f), FVector4f(0.46f, -0.50f, 0.14f, 0.20f), FVector4f(0.24f, 0.16f, 0.68f, 0.20f)};
    const TArrayView<const FVector4f> Clumps = Kind == 0 ? MakeArrayView(Low) : Kind == 1 ? MakeArrayView(Tall) : MakeArrayView(Wide);
    float Area = 0.f;
    for (const FVector4f& L : Clumps) { Area += L.W * L.W; }
    TArray<FBuf> Lods;
    for (int32 Lod = 0; Lod < 2; ++Lod)
    {
        FRandomStream Rand(Seed * 9973 + 5);
        FBuf B;
        const float Turn = Rand.FRandRange(0.f, 6.28f), Cs = FMath::Cos(Turn), Sn = FMath::Sin(Turn);
        const float Cards = Kind == 1 ? (Lod == 0 ? 190.f : 52.f) : (Lod == 0 ? 96.f : 30.f);
        int32 Index = 0, Used = 0;
        float Share = 0.f;
        for (const FVector4f& L : Clumps)
        {
            const FVector3f C(L.X * Cs - L.Y * Sn, L.X * Sn + L.Y * Cs, L.Z * Rand.FRandRange(0.9f, 1.1f));
            const float Size = L.W * Rand.FRandRange(0.85f, 1.15f);
            // The bark section must come first in every LOD.
            if (Lod == 0 || Index == 0) { Tube(B, NBark, {FVector3f(C.X * 0.12f, C.Y * 0.12f, -0.05f), FVector3f(C.X * 0.45f, C.Y * 0.45f, C.Z * 0.55f), C}, {0.022f, 0.011f, 0.002f}, Lod == 0 ? 4 : 3, 1.f, 0.f, 0.5f, float(Index) * 0.17f, 0.45f); }
            // Cards by the clump's surface; the running share keeps the total exact.
            Share += Cards * L.W * L.W / Area;
            const int32 Count = FMath::RoundToInt(Share) - Used;
            Used += Count;
            for (int32 c = 0; c < Count; ++c)
            {
                const float Z = FMath::Lerp(-0.7f, 0.98f, (float(c) + 0.5f) / float(Count)), R = FMath::Sqrt(1.f - Z * Z), A = 2.39996f * float(c) + float(Index);
                const FVector3f Out(FMath::Cos(A) * R, FMath::Sin(A) * R, Z);
                const FVector3f P = C + Out * FVector3f(1.1f, 1.1f, 0.85f) * (Size * (c % 4 == 0 ? 0.45f : 0.85f) * Rand.FRandRange(0.6f, c % 7 == 0 ? 2.1f : 1.45f)); // stray sprigs
                const float Spin = Rand.FRandRange(-1.3f, 1.3f);
                const FVector3f Across0 = FVector3f::CrossProduct(FVector3f(0.f, 0.f, 1.f), Out).GetSafeNormal();
                const FVector3f Up0 = FVector3f::CrossProduct(Out, Across0);
                const FVector3f Grow = (Up0 * FMath::Cos(Spin) + Across0 * FMath::Sin(Spin) + Out * 0.45f).GetSafeNormal();
                const float K = Rand.FRandRange(0.30f, 0.44f) * (Lod ? 1.7f : 1.f);
                const float Ao = FMath::Lerp(0.35f, 1.f, FMath::Clamp((Z + 0.7f) * 0.7f, 0.f, 1.f)) * (c % 4 == 0 ? 0.6f : 1.f);
                Card(B, P - Grow * (K * 0.5f), Grow, FVector3f::CrossProduct(Grow, Out), K, K, 0.1f, 1, C, 0.25f + 0.3f * P.Z, Rand.FRand(), Ao);
            }
            ++Index;
        }
        Lods.Add(MoveTemp(B));
    }
    return Build(Outer, TEXT("TerraBush"), Lods, {1.f, 0.12f}, {{NBark, M.BarkPine}, {NFoliage, M.Leaves}});
}
UStaticMesh* Stump(UObject* Outer, int32 Seed, bool bBirch, const FMaterials& M)
{
    FRandomStream Rand(Seed * 31 + 17);
    FBuf B;
    Tube(B, NBark, {FVector3f(0, 0, -0.4f), FVector3f(0, 0, -0.02f), FVector3f(0, 0, 0.12f), FVector3f(0, 0, 0.3f)}, {1.9f, 1.7f, 1.3f, 1.12f}, 14, 2.f, 0.f, 0.f, 0.f, 0.8f);
    Disc(B, FVector3f(0, 0, 0.3f), FVector3f(0, 0, 1), 1.12f, 14, 0.05f, Rand); // splintered, not sawn
    return Build(Outer, TEXT("TerraStump"), {B}, {1.f}, {{NBark, bBirch ? M.BarkBirch : M.BarkPine}, {NWood, M.WoodCut}});
}

UStaticMesh* Rock(UObject* Outer, int32 Seed, const FMaterials& M)
{
    FRandomStream Rand(Seed * 7331 + 11);
    // Boulders break along joints: cut a sphere with random planes, then roughen it.
    TArray<FVector4f> Planes;
    const int32 Cuts = 10 + Rand.RandHelper(5), Deep = 3 + Rand.RandHelper(2); // a few big broken faces, the rest worn corners
    for (int32 i = 0; i < Cuts; ++i)
    {
        const FVector3f N(Rand.VRand());
        Planes.Add(FVector4f(N.X, N.Y, N.Z, i < Deep ? Rand.FRandRange(0.5f, 0.68f) : Rand.FRandRange(0.72f, 0.95f)));
    }
    const FVector Offset(Rand.FRandRange(0.f, 50.f), Rand.FRandRange(0.f, 50.f), Rand.FRandRange(0.f, 50.f));
    auto Radius = [&](const FVector3f& D)
    {
        float R = 1.f;
        for (const FVector4f& P : Planes)
        {
            const float K = D.X * P.X + D.Y * P.Y + D.Z * P.Z;
            if (K > 0.01f) { R = FMath::Min(R, P.W / K); }
        }
        const FVector Q(D);
        return R + 0.07f * FMath::PerlinNoise3D(Q * 2.3 + Offset) + 0.035f * FMath::PerlinNoise3D(Q * 6.1 + Offset) + 0.012f * FMath::PerlinNoise3D(Q * 15.0 + Offset);
    };
    TArray<FBuf> Lods;
    for (int32 Lod = 0; Lod < 3; ++Lod)
    {
        const int32 N = Lod == 0 ? 14 : (Lod == 1 ? 7 : 3); // quads per cube side
        FBuf B;
        for (int32 Face = 0; Face < 6; ++Face)
        {
            const int32 First = B.V.Num();
            const float Sg = Face & 1 ? 1.f : -1.f;
            auto OnCube = [&](float U, float V)
            {
                const float X = FMath::Tan((U - 0.5f) * UE_HALF_PI), Y = FMath::Tan((V - 0.5f) * UE_HALF_PI); // even cells
                const FVector3f D = Face / 2 == 0 ? FVector3f(Sg, X, Y) : (Face / 2 == 1 ? FVector3f(X, Sg, Y) : FVector3f(X, Y, Sg));
                const FVector3f Dn = D.GetSafeNormal();
                return Dn * Radius(Dn);
            };
            for (int32 j = 0; j <= N; ++j)
            {
                for (int32 i = 0; i <= N; ++i)
                {
                    const float U = float(i) / float(N), V = float(j) / float(N), E = 0.35f / float(N);
                    const FVector3f P = OnCube(U, V);
                    const FVector3f Du = OnCube(U + E, V) - OnCube(U - E, V), Dv = OnCube(U, V + E) - OnCube(U, V - E);
                    FVector3f Nn = FVector3f::CrossProduct(Du, Dv).GetSafeNormal();
                    if (FVector3f::DotProduct(Nn, P) < 0.f) { Nn = -Nn; }
                    // Edges stand out from the points around them, hollows lie behind; a flat face is neither.
                    constexpr float kA = 0.14f;
                    const FVector3f Dir = P.GetSafeNormal(), S1 = FVector3f::CrossProduct(Dir, FMath::Abs(Dir.Z) < 0.8f ? FVector3f::UnitZ() : FVector3f::UnitX()).GetSafeNormal() * kA, S2 = FVector3f::CrossProduct(Dir, S1);
                    FVector3f Around = FVector3f::ZeroVector;
                    for (const FVector3f& O : {S1, -S1, S2, -S2}) { const FVector3f Q = (Dir + O).GetSafeNormal(); Around += Q * Radius(Q) * 0.25f; }
                    const float Cavity = FMath::Clamp(0.6f + 14.f * (FVector3f::DotProduct(P - Around, Nn) - 0.004f), 0.f, 1.f);
                    B.Add(P, Nn, Du.GetSafeNormal(), FVector2f(U, V), Rgb(Cavity, 0.5f + 0.5f * Nn.Z, 1.f));
                }
            }
            TArray<int32>& I = B.Slot(NRock);
            for (int32 j = 0; j < N; ++j)
            {
                for (int32 i = 0; i < N; ++i)
                {
                    const int32 A = First + j * (N + 1) + i, C = A + N + 1;
                    B.Tri(I, A, A + 1, C);
                    B.Tri(I, A + 1, C + 1, C);
                }
            }
        }
        Lods.Add(MoveTemp(B));
    }
    return Build(Outer, TEXT("TerraRock"), Lods, {1.f, 0.12f, 0.03f}, {{NRock, M.Rock}});
}

UStaticMesh* ChainLink(UObject* Outer, const FMaterials& M)
{
    // Stadium-shaped wire loop: straight sides, round ends. Neighbours overlap by the wire.
    const float Wire = 0.011f, HalfLen = kLinkPitchCm / kM * 0.5f + Wire, Bow = 0.022f;
    TArray<FBuf> Lods;
    for (int32 Lod = 0; Lod < 2; ++Lod)
    {
        const int32 Arc = Lod == 0 ? 6 : 2;
        TArray<FVector3f> P;
        TArray<float> R;
        for (int32 End = 0; End < 2; ++End)
        {
            const float Sg = End ? -1.f : 1.f;
            for (int32 i = 0; i <= Arc; ++i)
            {
                const float A = UE_PI * (float(i) / float(Arc) - 0.5f);
                P.Add(FVector3f(Sg * (HalfLen - Bow + Bow * FMath::Cos(A)), Sg * Bow * FMath::Sin(A), 0.f));
                R.Add(Wire);
            }
        }
        const FVector3f Close = P[0];
        P.Add(Close);
        R.Add(Wire);
        FBuf B;
        Tube(B, NChain, P, R, Lod == 0 ? 7 : 4, 1.f, 0.f, 0.f, 0.f, 1.f, true);
        Lods.Add(MoveTemp(B));
    }
    return Build(Outer, TEXT("TerraChainLink"), Lods, {1.f, 0.02f}, {{NChain, M.Chain}});
}
} // namespace TerraPropMeshes
