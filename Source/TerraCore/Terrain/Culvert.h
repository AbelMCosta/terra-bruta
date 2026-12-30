// A concrete pipe under a fill: water runs through it from the higher level to the lower one.
#pragma once

#include "ITerrain.h"

namespace terra
{
struct Culvert
{
    Vec3 a, b;              // the two ends, on the floor of the pipe
    float diameter = 1.2f;  // m, inside
};

struct CulvertFlow
{
    float volume = 0.f;     // m3 moved by this call, positive from a to b
    float openA = 1.f, openB = 1.f; // 0 = buried or silted up .. 1 = free
};

// Moves the water of `dt` seconds. Exactly what leaves one side arrives at the other.
TERRACORE_API CulvertFlow RunCulvert(ITerrain& terrain, const Culvert& pipe, float dt);
} // namespace terra
