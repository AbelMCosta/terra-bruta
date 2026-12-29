// How machines touch loose soil when it moves as grains. Without grains these calls do nothing, so a
// machine makes them always. Cutting, forces and loads stay with ITerrain::CutEdge, Deposit and Compact.
#pragma once

#include "ITerrain.h"

namespace terra
{
// A solid plate or box of a machine, in the world, at the end of the substep.
struct ToolPart
{
    Vec3 half;        // m, half extents; at least 0.03 thick
    Transform pose;   // of its centre
    Vec3 inner;       // local unit axis towards the side that carries soil, (0,0,0) = none
    bool body = false; // tracks, belly: grains pass through it, but they never become ground inside it
};
TERRACORE_API bool HasGrains(const ITerrain& terrain);
// Loose m3 that Deposit would still turn into grains now; the rest of a load would go into the columns below.
// 0 without grains.
TERRACORE_API float GrainRoom(const ITerrain& terrain);
// Once per physics substep, the same parts in the same order. The terrain remembers where they were.
// `owner` tells machines apart. A machine that stops calling is forgotten within a step.
TERRACORE_API void MoveTool(ITerrain& terrain, const void* owner, const ToolPart* parts, int count);
// Deposit for soil that leaves with a speed of its own (a tipped bed, a conveyor): the grains start with `vel`,
// falling at least as fast as the stream needs. Without grains, and for what finds no room, exactly Deposit.
TERRACORE_API void PourSoil(ITerrain& terrain, const Vec3& pos, float radius, const Vec3& vel, const SoilLoad& load);
// The plates of a bucket or bed: an outline in the XZ plane of `space`, from the lip round to the top of the
// back, `width` wide along Y, with both sides and, when `full`, a lid that keeps more soil out.
constexpr int kMaxShellParts = 14;
TERRACORE_API int ShellParts(const Transform& space, const Vec3* outline, int points, float width, bool full, ToolPart* out);
// Grains inside a box become load: a truck bed under a bucket, the box from the floor to the top of its load.
// Takes at most `room` (loose m3), adds it to `load` and returns the volume.
TERRACORE_API float CatchSoil(ITerrain& terrain, const Transform& box, const Vec3& half, float room, SoilLoad& load);
// Tests and servers: the terrain owns a grain field and solves it inside Step. The game has UTerraGrains.
// Compact() under a vibrating drum: the blows (blowPa) pack the soil, but only the weight (pressurePa) presses it aside.
// They are too short for the soil to flow out from under the drum.
TERRACORE_API float VibrateSoil(ITerrain& terrain, const Vec3& pos, float radius, float pressurePa, float blowPa, float dt);
TERRACORE_API void EnableGrains(ITerrain& terrain, int capacity = 0, int threads = 0);
} // namespace terra