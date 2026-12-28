#include "Volume/TerraVolumeSettings.h"

#include "TerraTypes.h"

#define LOCTEXT_NAMESPACE "TerraVolume"

UTerraVolumeSettings::UTerraVolumeSettings()
{
    const auto Layer = [this](ETerraSoil Soil, float Thickness, float Undulation, float Moisture)
    {
        FTerraVolumeLayer& L = Layers.AddDefaulted_GetRef();
        L.Soil = Soil; L.Thickness = Thickness; L.Undulation = Undulation; L.Moisture = Moisture;
    };
    Layer(ETerraSoil::Topsoil, 0.5f, 0.15f, 0.32f);
    Layer(ETerraSoil::Sand, 0.9f, 0.35f, 0.12f);
    Layer(ETerraSoil::Clay, 1.4f, 0.4f, 0.4f);
    Layer(ETerraSoil::Gravel, 0.8f, 0.3f, 0.2f);
    Layer(ETerraSoil::Bedrock, 10.f, 0.f, 0.1f);
    const auto Lens = [this](ETerraSoil Soil, int32 Count, FVector2f Radius, float Flatness, FVector2f Depth)
    {
        FTerraVolumeLens& L = Lenses.AddDefaulted_GetRef();
        L.Soil = Soil; L.Count = Count; L.Radius = Radius; L.Flatness = Flatness; L.Depth = Depth;
    };
    Lens(ETerraSoil::Bedrock, 9, FVector2f(0.35f, 0.8f), 0.8f, FVector2f(1.f, 2.6f));
    Lens(ETerraSoil::IronOre, 6, FVector2f(0.6f, 1.2f), 0.5f, FVector2f(2.5f, 4.5f));
    Lens(ETerraSoil::CoalOre, 5, FVector2f(0.8f, 1.6f), 0.3f, FVector2f(1.8f, 3.5f));

    const auto Tool = [this](const FText& Name, ETerraVolumeShape Shape, float Radius, FVector3f Half, float KiloPascal, float Interval)
    {
        FTerraVolumeTool& T = Tools.AddDefaulted_GetRef();
        T.Name = Name; T.Shape = Shape; T.Radius = Radius; T.HalfSize = Half; T.Pressure = KiloPascal; T.Interval = Interval;
    };
    Tool(LOCTEXT("Shovel", "Pá"), ETerraVolumeShape::Sphere, 0.35f, FVector3f(0.3f), 900.f, 0.16f);
    Tool(LOCTEXT("Bucket", "Balde de escavadora"), ETerraVolumeShape::Box, 0.f, FVector3f(0.45f, 0.65f, 0.4f), 3000.f, 0.3f);
    Tool(LOCTEXT("Hammer", "Martelo hidráulico"), ETerraVolumeShape::Sphere, 0.55f, FVector3f(0.5f), 200000.f, 0.25f);
}

const UTerraVolumeSettings& UTerraVolumeSettings::Get()
{
    const UTerraVolumeSettings* Asset = LoadObject<UTerraVolumeSettings>(nullptr, TEXT("/Game/Terra/Volume/DA_Volume.DA_Volume"), nullptr, LOAD_NoWarn | LOAD_Quiet);
    return Asset ? *Asset : *GetDefault<UTerraVolumeSettings>();
}

terra::VolumeConfig UTerraVolumeSettings::Config() const
{
    terra::VolumeConfig C;
    C.chunksX = Chunks.X; C.chunksY = Chunks.Y; C.chunksZ = Chunks.Z;
    C.chunkCells = ChunkCells;
    C.voxel = VoxelSize;
    C.bandCells = BandCells;
    C.surface = SurfaceHeight;
    C.floor = FloorThickness;
    C.relief = Relief;
    C.reliefLength = ReliefLength;
    C.seed = uint32(Seed);
    for (const FTerraVolumeLayer& L : Layers) { C.layers.push_back({terra::ESoil(L.Soil), L.Thickness, L.Undulation, L.Moisture, L.Compaction}); }
    for (const FTerraVolumeLens& L : Lenses)
    {
        C.lenses.push_back({terra::ESoil(L.Soil), L.Count, L.Radius.X, L.Radius.Y, L.Flatness, L.Depth.X, L.Depth.Y, L.Moisture, L.Compaction});
    }
    return C;
}

#undef LOCTEXT_NAMESPACE