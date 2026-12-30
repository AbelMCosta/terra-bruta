// Grade stakes -> smooth road surface (Catmull-Rom with banking), and its on-screen preview.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ITerrain.h"
#include "TerraGrade.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UProceduralMeshComponent;

// A point of the road centre line. Metres; Bank in radians, positive lowers the right side.
struct FTerraGradePoint { FVector3f Pos = FVector3f::ZeroVector; float Bank = 0.f; bool bArea = false; }; // bArea: the stretch to the next point lies in a staked area, which decides there
// Ground between three stakes that stand close together, and one of its tiles on screen. Metres.
struct FTerraGradeTriangle { FVector3f P[3]; int32 Stake[3]; };
struct FTerraAreaTile { FVector3f Pos, Normal; };

// What keeps a staked road from being accepted: metres that fail each limit, and where.
struct FTerraRoadCheck
{
    float Loose = 0.f, Steep = 0.f, Uneven = 0.f, Wet = 0.f;   // m
    float Soaked = 0.f;                                        // m of the loose part that no roller can pack: too much water in the soil
    float Compaction = 0.f;                                    // mean, 0..1
    float FromStart = 0.f, FromEnd = 0.f;                      // m between the ends of the line and the two sites
    TArray<bool> Bad;                                          // per four points of the line
};

namespace TerraGradeLine
{
constexpr float HalfWidth = 3.f;   // m

// Stake transforms (cm, roll = banking) to a centre line sampled about every 0.5 m.
void Build(const TArray<FTransform>& Stakes, TArray<FTerraGradePoint>& OutLine);
// Where a new stake joins the line: the index that makes the whole line longest by the least, whatever the order of placing.
int32 Place(const TArray<FTransform>& Stakes, const FVector& New);
// Stakes that stand close together, not in a row, mark the ground between them. The order of placing plays no part.
// Banked stakes belong to a road and mark no area. Also flags the stretches of the line that lie in an area.
void BuildArea(const TArray<FTransform>& Stakes, TArray<FTerraGradePoint>& Line, TArray<FTerraGradeTriangle>& OutArea);
// Height of the staked area, up to HalfWidth beyond its edge; false elsewhere.
bool SampleArea(const TArray<FTerraGradeTriangle>& Area, const terra::Vec3& Where, terra::Vec3& OutPoint, terra::Vec3& OutNormal);
// Target point and normal under `Where`; false when off the road.
bool Sample(const TArray<FTerraGradePoint>& Line, const terra::Vec3& Where, terra::Vec3& OutPoint, terra::Vec3& OutNormal);
}

UCLASS()
class TERRABRUTA_API ATerraGradeActor : public AActor
{
    GENERATED_BODY()
public:
    ATerraGradeActor();
    void SetStakes(const TArray<FTransform>& Stakes);
    // Redraws cut (red), fill (blue) and on-grade (green) against the current terrain.
    void Redraw(const terra::ITerrain& Terrain);

    TArray<FTerraGradePoint> Line;
    TArray<FTerraGradeTriangle> Area;
    TArray<bool> Unfinished;    // per four points: at grade, but the road mission does not accept it yet (yellow)

private:
    TArray<FTerraAreaTile> AreaTiles;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Surface;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Posts;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Colours;
};
