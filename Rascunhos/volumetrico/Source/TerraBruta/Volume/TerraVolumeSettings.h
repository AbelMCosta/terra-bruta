// What the diggable volume is made of and which tools dig it. Soil properties are not here: they belong to the soil model.
#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Soil/TerraSoilAssets.h"
#include "Volume/VolumeField.h"
#include "TerraVolumeSettings.generated.h"

UENUM(BlueprintType)
enum class ETerraVolumeShape : uint8 { Sphere, Box };

USTRUCT(BlueprintType)
struct FTerraVolumeLayer
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) ETerraSoil Soil = ETerraSoil::Topsoil;
    UPROPERTY(EditAnywhere, meta = (Units = "m", ClampMin = 0)) float Thickness = 1.f;   // the last layer goes on to the bottom
    UPROPERTY(EditAnywhere, meta = (Units = "m", ClampMin = 0)) float Undulation = 0.f;
    UPROPERTY(EditAnywhere, meta = (ClampMin = 0, ClampMax = 1)) float Moisture = 0.3f;
    UPROPERTY(EditAnywhere, meta = (ClampMin = -1, ClampMax = 1)) float Compaction = -1.f; // below 0: as the soil lies in nature
};

USTRUCT(BlueprintType)
struct FTerraVolumeLens
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) ETerraSoil Soil = ETerraSoil::Bedrock;
    UPROPERTY(EditAnywhere, meta = (ClampMin = 0)) int32 Count = 0;
    UPROPERTY(EditAnywhere, meta = (Units = "m")) FVector2f Radius = FVector2f(0.5f, 1.f); // from, to
    UPROPERTY(EditAnywhere) float Flatness = 1.f;                                          // height / width
    UPROPERTY(EditAnywhere, meta = (Units = "m")) FVector2f Depth = FVector2f(1.f, 3.f);   // of the centre, from, to
    UPROPERTY(EditAnywhere, meta = (ClampMin = 0, ClampMax = 1)) float Moisture = 0.2f;
    UPROPERTY(EditAnywhere, meta = (ClampMin = -1, ClampMax = 1)) float Compaction = -1.f;
};

USTRUCT(BlueprintType)
struct FTerraVolumeTool
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FText Name;
    UPROPERTY(EditAnywhere) ETerraVolumeShape Shape = ETerraVolumeShape::Sphere;
    UPROPERTY(EditAnywhere, meta = (Units = "m")) float Radius = 0.4f;                      // sphere
    UPROPERTY(EditAnywhere, meta = (Units = "m")) FVector3f HalfSize = FVector3f(0.3f, 0.5f, 0.2f); // box: forward, side, up
    UPROPERTY(EditAnywhere, meta = (ToolTip = "kPa")) float Pressure = 1000.f;               // what the soil may resist
    UPROPERTY(EditAnywhere, meta = (Units = "s")) float Interval = 0.2f;                    // between two bites
    UPROPERTY(EditAnywhere, meta = (Units = "m")) float Reach = 3.5f;
};

UCLASS(BlueprintType)
class TERRABRUTA_API UTerraVolumeSettings : public UDataAsset
{
    GENERATED_BODY()
public:
    UTerraVolumeSettings();
    // /Game/Terra/Volume/DA_Volume if it exists, otherwise the defaults of this class.
    static const UTerraVolumeSettings& Get();
    terra::VolumeConfig Config() const;

    UPROPERTY(EditAnywhere, Category = "Lattice") FIntVector Chunks = FIntVector(6, 6, 3);
    UPROPERTY(EditAnywhere, Category = "Lattice", meta = (ToolTip = "Cells along each side of a chunk: 8, 16, 32 or 64")) int32 ChunkCells = 16;
    UPROPERTY(EditAnywhere, Category = "Lattice", meta = (Units = "m")) float VoxelSize = 0.25f;
    UPROPERTY(EditAnywhere, Category = "Lattice", meta = (ToolTip = "Distances are kept up to this many cells from the surface")) float BandCells = 4.f;

    UPROPERTY(EditAnywhere, Category = "Ground", meta = (Units = "m")) float SurfaceHeight = 8.f; // ground below height zero
    UPROPERTY(EditAnywhere, Category = "Ground", meta = (Units = "m")) float FloorThickness = 1.f; // never removed
    UPROPERTY(EditAnywhere, Category = "Ground", meta = (Units = "m")) float Relief = 0.7f;
    UPROPERTY(EditAnywhere, Category = "Ground", meta = (Units = "m")) float ReliefLength = 10.f;
    UPROPERTY(EditAnywhere, Category = "Ground") int32 Seed = 4;
    UPROPERTY(EditAnywhere, Category = "Ground") TArray<FTerraVolumeLayer> Layers;
    UPROPERTY(EditAnywhere, Category = "Ground") TArray<FTerraVolumeLens> Lenses;

    UPROPERTY(EditAnywhere, Category = "Tools") TArray<FTerraVolumeTool> Tools;
    UPROPERTY(EditAnywhere, Category = "Tools", meta = (ToolTip = "m3 of loose soil the player can carry; 0 = no limit")) float CarryVolume = 3.f;
    UPROPERTY(EditAnywhere, Category = "Tools", meta = (ToolTip = "m3")) float DumpVolume = 0.35f; // at once
    UPROPERTY(EditAnywhere, Category = "Tools", meta = (ToolTip = "kPa")) float RamPressure = 350.f;
    UPROPERTY(EditAnywhere, Category = "Tools", meta = (Units = "m")) float RamRadius = 0.45f;
};