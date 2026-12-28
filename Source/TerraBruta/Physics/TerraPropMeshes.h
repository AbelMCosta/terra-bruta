// Procedural props: trees, bushes, rocks, stumps and chain links as real static meshes with LODs.
// Channel meaning and materials: see MATERIALS.md in this folder.
#pragma once

#include "CoreMinimal.h"

class UStaticMesh;
class UMaterialInterface;

// Size of a generated tree in metres at scale 1, used for its physics.
struct FTerraTreeShape
{
    float Height = 12.f;
    float TrunkRadius = 0.15f;   // at breast height
    float CrownRadius = 2.f;
    float CrownStart = 3.f;      // height of the lowest branches
};

namespace TerraPropMeshes
{
struct FMaterials
{
    UMaterialInterface* BarkPine = nullptr;
    UMaterialInterface* BarkBirch = nullptr;
    UMaterialInterface* Needles = nullptr;
    UMaterialInterface* Leaves = nullptr;
    UMaterialInterface* WoodCut = nullptr;
    UMaterialInterface* Rock = nullptr;
    UMaterialInterface* Chain = nullptr;
};
// Loads the assets made by the editor script; missing ones fall back to an engine material + warning.
FMaterials LoadMaterials();

// bRoots: with the root plate below ground (standing or uprooted); otherwise a sawn/broken lower end.
// The origin is at ground level in the middle of the trunk, Z up.
UStaticMesh* Pine(UObject* Outer, int32 Seed, bool bRoots, const FMaterials& M, FTerraTreeShape& OutShape);
UStaticMesh* Birch(UObject* Outer, int32 Seed, bool bRoots, const FMaterials& M, FTerraTreeShape& OutShape);
UStaticMesh* Bush(UObject* Outer, int32 Seed, const FMaterials& M);
// Trunk radius 1 m at scale 1, 1 m tall: scale XY by the radius.
UStaticMesh* Stump(UObject* Outer, int32 Seed, bool bBirch, const FMaterials& M);
// Unit radius boulder centred on its origin; scale gives the size.
UStaticMesh* Rock(UObject* Outer, int32 Seed, const FMaterials& M);
// One link along X; consecutive links sit kLinkPitchCm apart and turn 90 degrees.
constexpr float kLinkPitchCm = 9.f;
UStaticMesh* ChainLink(UObject* Outer, const FMaterials& M);
}
