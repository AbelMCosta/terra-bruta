// Hair made of strand cards, grown over the shape of a head mesh.
#pragma once

#include "CoreMinimal.h"

class UMaterialInterface;
class UProceduralMeshComponent;
class USkeletalMesh;

enum class ETerraHair : uint8 { None, Buzz, Short, SidePart, Medium, Long, Curly };

struct FTerraHairMesh
{
    TArray<FVector> Position, Normal;
    TArray<FVector2D> Uv;
    TArray<FLinearColor> Color; // R: random per card, G: 0 at the root, 1 at the tip
    TArray<int32> Index;
};

// The head as a radius for every direction from the middle of the skull. Positions are in the mesh's own space
// (faces +Y, up +Z); the eyes give the origin.
class FTerraSkull
{
public:
    bool Build(const USkeletalMesh* Head);
    FVector3f Centre() const { return Middle; }
    FVector3f Eyes() const { return EyeMid; }
    float Radius(const FVector3f& Dir) const;
    FVector3f Surface(const FVector3f& Dir, float Lift) const { return Middle + Dir * (Radius(Dir) + Lift); }

private:
    static constexpr int32 Around = 96, Up = 48;
    float Table[Around * Up] = {};
    FVector3f Middle = FVector3f::ZeroVector, EyeMid = FVector3f::ZeroVector;
};

void TerraBuildHair(const FTerraSkull& Skull, ETerraHair Style, FTerraHairMesh& Out);
void TerraSetHair(UProceduralMeshComponent* Mesh, const FTerraHairMesh& Hair, UMaterialInterface* Material);
