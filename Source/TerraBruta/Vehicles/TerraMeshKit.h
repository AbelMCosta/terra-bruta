// Small toolkit for hard-surface machine parts: bevelled plates, extrusions, lathes, pipes, tyres.
// Input in metres, X forward, Y right, Z up; output arrays in centimetres for UProceduralMeshComponent.
// UV0 is in metres everywhere (1 unit = 1 m), so texel density is the same on every part.
// Vertex colours, filled by Finish(): R = edge wear, G = dirt (height above ground + cavities),
// B = ambient occlusion (255 = open), A = random per piece.
#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

enum class ETerraMat : uint8 { Paint, Frame, Steel, Rubber, Glass, Chrome, Interior, Lamp, BrakeLamp, Accent, Mud, Count };
constexpr int32 TerraMatCount = int32(ETerraMat::Count);

struct FTerraVehSection
{
    TArray<FVector> Pos, Nrm;
    TArray<FVector2D> UV;
    TArray<FColor> Col;
    TArray<FProcMeshTangent> Tan;
    TArray<int32> Tri;
    int32 Add(const FVector3f& P, const FVector3f& N, const FVector2f& T, const FColor& C);
};

class FTerraMesh
{
public:
    FTerraVehSection Sections[TerraMatCount];
    ETerraMat Mat = ETerraMat::Paint;
    float Turn = 0.f;           // degrees, texture turned on the pieces that follow: breaks up stains that repeat along a beam
    float Fine = 3.f;           // cm, smallest cell of the baked occlusion; small machines with fine parts want less
    bool bOnePiece = false;     // what is drawn now shares one variation: letters made of several strokes
    float GroundZ = 0.f;        // height of the part's origin above the ground, for the dirt gradient

    // Placement of the pieces that follow; restored when the scope ends.
    struct FScope
    {
        FTerraMesh& M;
        FTransform3f Old;
        FScope(FTerraMesh& InM, const FVector3f& Pos, const FRotator3f& Rot = FRotator3f::ZeroRotator, const FVector3f& Scale = FVector3f::OneVector)
            : M(InM), Old(InM.X) { M.X = FTransform3f(Rot, Pos, Scale) * M.X; }
        ~FScope() { M.X = Old; }
        FScope(const FScope&) = delete;
        FScope& operator=(const FScope&) = delete;
    };

    void Box(const FVector3f& Centre, const FVector3f& Half, float Bevel = 0.012f);
    // Closed outline in the XZ plane, any winding, extruded from Y0 to Y1. Corners under 40 degrees are shaded smooth.
    void Prism(const TArray<FVector2f>& Outline, float Y0, float Y1, float Bevel = 0.012f);
    // Profile of (along Y, radius) turned around the local Y axis, running towards +Y.
    void Lathe(const TArray<FVector2f>& Profile, int32 Segments = 24);
    void Cylinder(const FVector3f& A, const FVector3f& B, float Radius, int32 Segments = 16, float Bevel = 0.006f);
    void Tube(const TArray<FVector3f>& Path, float Radius, int32 Sides = 8);
    // Hose sagging between two ends, with crimped fittings.
    void Hose(const FVector3f& A, const FVector3f& B, const FVector3f& Bulge, float Radius = 0.014f);
    // Rippled bead along a joint.
    void Weld(const FVector3f& A, const FVector3f& B, float Radius = 0.007f);
    // Curved or flat sheet from a grid of points, visible from both sides.
    void Sheet(const TArray<FVector3f>& Grid, int32 Columns, float Thickness);
    void Quad(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D); // two-sided
    void Bolts(const FVector3f& Centre, float RingRadius, int32 Count, float Size = 0.018f, float Out = 1.f); // ring in XZ, heads along +-Y
    void Grille(const FVector3f& Centre, const FVector2f& HalfYZ, int32 Slats, float Depth = 0.03f); // faces X
    void GrilleSide(const FVector3f& Centre, const FVector2f& HalfXZ, int32 Slats, float Out);        // faces +-Y
    // Tapered tread block, +Z of Rot points outwards.
    void Lug(const FVector3f& Centre, const FVector3f& Half, const FQuat4f& Rot, float Taper = 0.75f);
    // Pin with collar, washer, keeper plate and grease fitting, along Y through a joint.
    void Pin(const FVector3f& Centre, float HalfLength, float Radius);

    // Convex plate given by its outer outline; the bevel runs round the outer face.
    void Slab(const TArray<FVector3f>& Outline, const FVector3f& OutDir, float Thick = 0.03f, float Bevel = 0.012f);
    // Bevelled bar from A to B, its flat face towards OutDir.
    void Strut(const FVector3f& A, const FVector3f& B, const FVector3f& OutDir, float HalfWidth, float HalfDepth, float Bevel = 0.012f);
    // One-sided body surface through a grid of points; edges sharper than 40 degrees stay crisp. Inside: any point behind it.
    void Skin(const TArray<FVector3f>& Grid, int32 Columns, const FVector3f& Inside, bool bOutward = true);
    // Caked mud over a surface given as (u, v) -> point, normal, bias. Bias 0 covers about half, 1 everything, -1 nothing.
    void Mud(TFunctionRef<void(float, float, FVector3f&, FVector3f&, float&)> Surface, int32 Nu, int32 Nv, float Thick = 0.022f);

    // Steel worked by soil: Sheets made while bWorn is set are satin, brushed along their rows, with a thin brown film.
    // Smear, if given, says where soil stays (position in m -> 0..1).
    bool bWorn = false;
    TFunction<float(const FVector&)> Smear;

    // Bakes ambient occlusion and cavity dirt into the vertex colours. Call once, after the last piece.
    void Finish();
    void Create(UProceduralMeshComponent* Mesh) const; // one component section per used material
    int32 NumTriangles() const;

private:
    FTransform3f X = FTransform3f::Identity;
    void Face(TArrayView<const FVector3f> P, const FVector3f& N, float Wear);
    void Strip(const FVector3f& A, const FVector3f& B, const FVector3f& C, const FVector3f& D, const FVector3f& Na, const FVector3f& Nb,
               const FVector3f& Nc, const FVector3f& Nd, float Wear);
    void Tri(int32 A, int32 B, int32 C, const FVector3f& N);
    int32 Vert(const FVector3f& P, const FVector3f& N, float Wear);
    FVector3f WorldNormal(const FVector3f& N) const;
    TArray<int32> Worn; // vertices of the steel section
    uint8 Piece = 0;
    void NextPiece() { if (bOnePiece) { return; } Piece = uint8(Piece * 73 + 41); }
    FTerraVehSection& Out() { return Sections[int32(Mat)]; }
};
