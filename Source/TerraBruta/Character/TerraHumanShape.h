// Procedural human: skeleton, signed-distance anatomy and the meshes built from it.
// Build space: metres, feet on z = 0, facing +X, left is -Y.
#pragma once

#include "CoreMinimal.h"
#include "TerraTypes.h"

namespace TerraHuman
{
enum EBone : uint8
{
    Pelvis, Spine, Chest, Neck, Head,
    ClavL, UpperArmL, ForeArmL, HandL, Fing1L, Fing2L, ThumbL,
    ClavR, UpperArmR, ForeArmR, HandR, Fing1R, Fing2R, ThumbR,
    ThighL, ShinL, FootL, ThighR, ShinR, FootR,
    EyeL, EyeR, LidL, LidR, BoneCount
};
constexpr int32 ArmStride = ClavR - ClavL;
constexpr int32 LegStride = ThighR - ThighL;

enum ESection : uint8
{
    SecSkin, SecLips, SecStubble, SecHair, SecSclera, SecIris, SecPupil, SecTop, SecReflective,
    SecTrousers, SecUnder, SecDark, SecGloves, SecBoots, SecHelmet, SecLens, SectionCount
};

// Draw groups: the build sections merged by material. UV3.x holds the colour slot inside a group.
enum EGroup : uint8 { GrpSkin, GrpEye, GrpHair, GrpFabric, GrpLeather, GrpPlastic, GrpReflective, GrpLens, GroupCount };
// Detail levels: close-up, third person, far.
constexpr int32 LodCount = 3;

struct FBone
{
    int32 Parent = INDEX_NONE;
    FVector3f Pos = FVector3f::ZeroVector; // bind position, component space
};

struct FPart
{
    TArray<FVector3f> Pos, Nrm;
    TArray<FVector2f> UV;     // unwrapped, 1 unit = 1 m (eyes: 0..1 around the iris)
    TArray<FVector2f> UV1;    // x lips, y nails
    TArray<FVector2f> UV2;    // x noise 0..1, or 2 + noise on hair strands; y beard shadow
    TArray<FColor> Col;       // R dirt, G faces up, B cavity (255 open), A cloth wear / skin redness
    TArray<FVector3f> Tan;    // tangent along U
    TArray<uint8> Flip;       // binormal sign
    TArray<uint8> B0, B1;
    TArray<float> W0;         // weight of B0, B1 gets the rest
    TArray<int32> Tri;
    TArray<FVector2f> UV3;    // draw meshes only: x colour slot
};

struct FModel
{
    FBone Bones[BoneCount];
    FPart Parts[SectionCount];
    float Scale = 1.f;        // height / 1.78
    FPart Lod[LodCount][GroupCount]; // what is drawn, made from Parts by BuildLods
};

// One primitive of a distance field.
struct FPrim
{
    enum EType : uint8 { Cone, Ellipsoid, Box };
    EType Type = Cone;
    FVector3f A = FVector3f::ZeroVector, B = FVector3f::ZeroVector; // cone ends; A = centre otherwise
    FVector3f R = FVector3f::ZeroVector;                            // cone: R.X at A, R.Y at B
    uint8 Bone = 0;
    float Blend = 0.02f;
    bool bCut = false;

    float Distance(const FVector3f& P) const;
};

struct FField
{
    TArray<FPrim> Prims;

    void Cone(const FVector3f& A, const FVector3f& B, float Ra, float Rb, int32 Bone, float Blend = 0.02f);
    void Ball(const FVector3f& C, const FVector3f& Radii, int32 Bone, float Blend = 0.02f, bool bCut = false);
    void Box(const FVector3f& C, const FVector3f& Half, float Round, int32 Bone, float Blend = 0.004f);
    void Cut(const FVector3f& A, const FVector3f& B, float R, float Blend = 0.003f);
    float Eval(const FVector3f& P) const;
};

// Surface nets over [Min, Max] with the given cell size. Weights come from the primitives of `Skin`.
// `Classify` picks the section of each triangle from its centroid.
void Polygonise(FModel& M, const FField& Skin, TFunctionRef<float(const FVector3f&)> Field, const FVector3f& Min,
                const FVector3f& Max, float Cell, TFunctionRef<ESection(const FVector3f&)> Classify);
inline void Polygonise(FModel& M, const FField& Skin, TFunctionRef<float(const FVector3f&)> Field, const FVector3f& Min,
                       const FVector3f& Max, float Cell, ESection Section)
{
    Polygonise(M, Skin, Field, Min, Max, Cell, [Section](const FVector3f&) { return Section; });
}

// Rigid helpers bound to one bone.
void AddTube(FModel& M, ESection Section, const TArray<FVector3f>& Path, float Radius, int32 Bone, int32 Sides = 7);
// Part of a sphere around +X; angles in radians. Elevation from El0 to El1, azimuth within +-Az.
void AddSphereCap(FModel& M, ESection Section, const FVector3f& Centre, float Radius, float El0, float El1, float Az,
                  int32 Bone, bool bDoubleSided = false);
// Disc of half angle Angle around +X on a sphere (iris, pupil).
void AddSphereDisc(FModel& M, ESection Section, const FVector3f& Centre, float Radius, float Angle, int32 Bone);

// Low level, shared by the mesh builders.
int32 AddVertex(FPart& Part, const FVector3f& P, const FVector3f& N, uint8 B0, uint8 B1, float W0);
void AddTri(FPart& Part, int32 A, int32 B, int32 C);
// Moves the part of From where F < 0 into To, splitting triangles along F = 0.
void CutSection(FModel& M, ESection From, ESection To, TFunctionRef<float(const FVector3f&)> F);
// Smooth tapered lock along a curve through Path (hair, brows, lashes, mouth line). Radius goes R0, R1, R2 from
// start to end, Flat squashes it against Out. UV2.x = Tag: 2..3 hair lock, 4 and more small face detail.
void AddLock(FModel& M, ESection Section, const TArray<FVector3f>& Path, float R0, float R1, float R2, const FVector3f& Out,
             float Flat, int32 Bone, float Tag);
// Fingernail: a domed plate of half length Along and half width Across.
void AddNail(FModel& M, const FVector3f& Centre, const FVector3f& Dir, const FVector3f& Up, float Along, float Across, int32 Bone);
// Merges the sections by material and makes the coarser detail levels.
void BuildLods(FModel& M);
// Unwraps every section, computes tangents and paints the skin zones and cloth wear.
void Finalize(FModel& M);
// Fills the whole model for a look. Colours are not used here.
void Build(const FTerraCharacterLook& Look, FModel& Out);
// Changes only the height of a built model.
void Rescale(FModel& M, float Height);
// Hash of the fields that change geometry, height excluded.
uint32 ShapeHash(const FTerraCharacterLook& Look);
}
