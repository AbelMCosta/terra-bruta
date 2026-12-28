// The vehicle checks, word for word, on terrains whose loose soil moves as grains.
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test grain_vehicle -Dirs Terrain,Physics,Vehicle
#include "Terrain/ToolSurfaces.h"

namespace terra
{
inline std::unique_ptr<ITerrain> CreateGrainTerrain(const TerrainConfig& c)
{
    std::unique_ptr<ITerrain> t = CreateTerrain(c);
    EnableGrains(*t);
    return t;
}
} // namespace terra
#define CreateTerrain CreateGrainTerrain
#include "test_vehicle.cpp"