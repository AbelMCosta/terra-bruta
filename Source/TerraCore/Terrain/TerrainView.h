// Fast bulk access for the terrain renderer. Only for terrains made by CreateTerrain.
#pragma once

#include "ITerrain.h"

namespace terra
{
struct TerrainVertex
{
    float height, water;    // m
    float flowX, flowY;     // m/s
    uint8_t soil;           // ESoil at the surface
    uint8_t moisture, compaction, grass; // 0..255
    uint8_t loose;          // 0..255 = 0..0.5 m
    uint8_t dir;            // travel of the last blade or tyre: 0 none, 1..255 = 0..pi from +X
    uint8_t wet;            // how much the surface shines: 255 under water or just out of it, fades in minutes; never below moisture
    uint8_t silt;           // soil in the water, 0..255 = square root of 0..100 kg/m3 (hazy at 25, opaque from about 55)
    uint8_t siltSoil;       // ESoil that most of it is; only meaningful with silt > 0
    uint8_t foam;           // white water, 0..255: fast, or shallow and shooting
};
// Cells (x0 + i * stride, y0 + j * stride), row by row, clamped to the map.
TERRACORE_API void ReadTerrainPatch(const ITerrain& terrain, int x0, int y0, int countX, int countY, int stride, TerrainVertex* out);
// Shares by mass of freshly broken soil. Diameters: clods 10-40 cm, lumps 3-10 cm, crumbs 0.5-3 cm, fines below.
struct GrainMix { float clods, lumps, crumbs, fines; };
TERRACORE_API GrainMix GetGrainMix(ESoil soil, float moisture);
// Impact speed in m/s that breaks a clod: low when dry and brittle, high when wet and plastic.
TERRACORE_API float ClodSplitSpeed(ESoil soil, float moisture, float radius);

// Same order and length as ITerrain::Clods(). A radius of 0 there means: merged since the last step.
struct ClodMotion { Quat rot; Vec3 spin; float rest = 0.f; uint32_t id = 0; }; // rest: s without moving
TERRACORE_API const std::vector<ClodMotion>& TerrainClodMotion(const ITerrain& terrain);

// Measured soil movement, for grains too small to simulate, dust, splashes and sound.
struct SoilEvent
{
    enum Kind : uint8_t { Cut, Dump, Slide, Spin, Impact } kind;
    ESoil soil;
    float moisture;
    float volume;   // bank m3 that moved
    float spread;   // m, radius it comes from
    Vec3 pos, vel;  // m, m/s
};
TERRACORE_API void ConsumeSoilEvents(ITerrain& terrain, std::vector<SoilEvent>& out); // since the last call
// Changes whenever the soil of a render chunk (not only its water) needs a new mesh.
TERRACORE_API uint32_t TerrainSoilVersion(const ITerrain& terrain, int chunk);
// Changes when only its moisture drifted: the mesh keeps its shape and the update can wait.
TERRACORE_API uint32_t TerrainLookVersion(const ITerrain& terrain, int chunk);
// The earth dam and lake of Tests/test_breach.cpp, cut into the map: for pictures and measurements, never in play.
// The lake is 56 x 40 m and 1.2 m deep, the valley below it 34 m long. dir: the water leaves to 0 +X, 1 +Y, 2 -X, 3 -Y.
struct DamPlan { Vec3 at; int dir = 0; ESoil soil = ESoil::Topsoil; float firm = 0.5f; }; // at: middle of the dam; z = level of the lake
TERRACORE_API void ShapeDam(ITerrain& terrain, const DamPlan& plan);
TERRACORE_API void NotchDam(ITerrain& terrain, const DamPlan& plan); // 1.25 m wide, 0.25 m below the lake
// True for a save of an earlier world generator or format, which ITerrain::Load refuses.
TERRACORE_API bool IsOldTerrainSave(const uint8_t* data, size_t size);
} // namespace terra