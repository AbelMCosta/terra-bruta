// The surface of one chunk by Marching Cubes. A pure function of the snapshot: call it on any thread.
#pragma once

#include "VolumeField.h"

namespace terra
{
struct VolumeVertex
{
    Vec3 pos;      // m, from the same origin for every chunk, so that neighbours share exactly the same border vertices
    Vec3 normal;   // out of the ground
    uint8_t weight[kSoilCount] = {}; // shares of the soils here, sum 255
    uint8_t moisture = 0, compaction = 0;
    uint8_t touched = 0;             // 255 where edits have changed the ground
};
struct VolumeMesh
{
    int chunk = -1;
    uint32_t version = 0;
    std::vector<VolumeVertex> vertices;
    std::vector<uint32_t> triangles; // counter-clockwise seen from the air, in a right-handed drawing of x, y, z
};
TERRACORE_API void BuildVolumeMesh(const VolumeSnapshot& in, VolumeMesh& out);

// For the tests: triangles of a cell by the signs of its corners (bit i = corner i is ground; corner = x + 2y + 4z).
struct VolumeCase { int count = 0; uint8_t edge[30] = {}; }; // edge = axis * 4 + number of its lower corner along the other two
TERRACORE_API const VolumeCase& GetVolumeCase(int signs);

// Where a ray meets the triangles of one cell, which is the cube 0..1 with the distances d at its corners. The way along
// dir, or a negative number. Finds exactly what BuildVolumeMesh draws there.
TERRACORE_API double HitVolumeCell(const float (&d)[8], const double (&from)[3], const double (&dir)[3]);
} // namespace terra