// Diggable volume: a lattice of signed distances with a soil in every sample. This is the data only: meshes are made
// in VolumeMesh, collision in the Unreal module, and what a soil weighs or withstands comes from Soil/SoilModel.h.
//
// Distances are negative in the ground, in metres, cut off at +-band. The ground of a sample is its cube with the share
//     fill = clamp(0.5 - distance / voxel, 0, 1)
// which adds up to the true volume of any smooth surface, so mass can be counted on the field itself.
#pragma once

#include "Soil/SoilModel.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace terra
{
struct VolumeLayer
{
    ESoil soil = ESoil::Topsoil;
    float thickness = 1.f;    // m; the last layer goes on to the bottom
    float undulation = 0.f;   // m, how much the thickness varies
    float moisture = 0.3f;
    float compaction = -1.f;  // below 0: as the soil lies in nature
};
// Bodies of another material inside the layers: ore, boulders, sand pockets.
struct VolumeLens
{
    ESoil soil = ESoil::Bedrock;
    int count = 0;
    float radiusMin = 0.5f, radiusMax = 1.f; // m
    float flatness = 1.f;                    // height / width
    float depthMin = 1.f, depthMax = 3.f;    // m from the surface to the centre
    float moisture = 0.2f;
    float compaction = -1.f;
};
struct VolumeConfig
{
    int chunksX = 6, chunksY = 6, chunksZ = 3;
    int chunkCells = 16;       // 8, 16, 32 or 64
    float voxel = 0.25f;       // m
    float bandCells = 4.f;     // distances are kept up to this many voxels
    float surface = 8.f;       // m of ground below height zero
    float floor = 1.f;         // m at the bottom that nothing can remove
    float relief = 0.6f;       // m, hills and hollows above and below height zero
    float reliefLength = 11.f; // m
    uint32_t seed = 1;
    std::vector<VolumeLayer> layers;
    std::vector<VolumeLens> lenses;
};
TERRACORE_API bool CheckVolumeConfig(const VolumeConfig& cfg, std::string* why = nullptr);

struct VolumeSample
{
    int16_t distance = 0;    // band / 32767
    uint8_t soil = 0;
    uint8_t moisture = 0;    // / 255
    uint8_t compaction = 0;  // / 255
    uint8_t touched = 0;     // 1 once an edit has changed it
};
static_assert(sizeof(VolumeSample) == 6, "saved to disk");

// Exact distances, so that a cut has the shape of the tool.
struct VolumeBrush
{
    enum Shape : uint8_t { Sphere, Capsule, Box } shape = Sphere;
    Vec3 a, b;             // centre (sphere, box) or both ends of the sweep
    float radius = 0.5f;   // sphere, capsule; rounding of a box
    Vec3 half;             // box
    Quat rot;              // box
    static VolumeBrush MakeSphere(const Vec3& c, float r) { VolumeBrush s; s.a = s.b = c; s.radius = r; return s; }
    static VolumeBrush MakeCapsule(const Vec3& a, const Vec3& b, float r) { VolumeBrush s; s.shape = Capsule; s.a = a; s.b = b; s.radius = r; return s; }
    static VolumeBrush MakeBox(const Vec3& c, const Quat& q, const Vec3& half) { VolumeBrush s; s.shape = Box; s.a = s.b = c; s.rot = q; s.half = half; s.radius = 0.f; return s; }
    TERRACORE_API float Distance(const Vec3& p) const;
    TERRACORE_API void Bounds(Vec3& lo, Vec3& hi) const;
};

struct VolumeDig
{
    SoilLoad load;            // what came out, loose
    double mass = 0.0;        // kg, the same
    bool blocked = false;     // something in reach was too strong
    ESoil blockedBy = ESoil::Topsoil; // the strongest of it
    float blockedPa = 0.f;
    float blockedVolume = 0.f;// m3
    std::vector<int> chunks;  // whose mesh changes, neighbours included
};
struct VolumeDump
{
    double mass = 0.0;        // kg placed
    SoilLoad left;            // no room for it
    std::vector<int> chunks;
};
struct VolumePress
{
    float sinkage = 0.f;      // m, mean under the plate
    double massError = 0.0;   // kg, for the tests
    std::vector<int> chunks;
};

// What one chunk's mesh depends on: its samples and one more to each side, two on the far side. Never changes once made.
struct VolumeSnapshot
{
    int chunk = -1, cells = 0;
    int base[3] = {};       // lattice position of the chunk's first sample
    float voxel = 0.f, unit = 0.f;
    Vec3 origin;
    uint32_t version = 0;
    std::vector<VolumeSample> samples; // (cells + 3)^3, x fastest, from base - 1
    int Side() const { return cells + 3; }
};

// Used by one thread at a time; snapshots may go anywhere.
class TERRACORE_API VolumeField
{
    friend class VolumeCollapse;
public:
    // The configuration must pass CheckVolumeConfig.
    explicit VolumeField(const VolumeConfig& cfg);
    const VolumeConfig& Config() const { return cfg; }
    int ChunkCount() const { return static_cast<int>(chunks.size()); }
    int CellsX() const { return dim[0]; }
    int CellsY() const { return dim[1]; }
    int CellsZ() const { return dim[2]; }
    float Band() const { return band; }
    float Unit() const { return unit; } // m per step of VolumeSample::distance
    Vec3 Origin() const { return origin; }                         // of sample (0, 0, 0)
    void ChunkBounds(int chunk, Vec3& lo, Vec3& hi) const;
    bool ChunkModified(int chunk) const { return chunks[chunk].modified; }
    uint32_t ChunkVersion(int chunk) const { return chunks[chunk].version; }
    Vec3 PointOf(int x, int y, int z) const { return {origin.x + x * cfg.voxel, origin.y + y * cfg.voxel, origin.z + z * cfg.voxel}; }
    // Outside the lattice there is air.
    const VolumeSample& At(int x, int y, int z) const
    {
        if (static_cast<unsigned>(x) >= static_cast<unsigned>(dim[0]) || static_cast<unsigned>(y) >= static_cast<unsigned>(dim[1]) ||
            static_cast<unsigned>(z) >= static_cast<unsigned>(dim[2])) return outside;
        return chunks[ChunkOf(x, y, z)].samples[LocalOf(x, y, z)];
    }

    // Queries. Distances are positive in the air.
    float Distance(const Vec3& p) const;
    Vec3 Normal(const Vec3& p) const;       // unit, out of the ground; up where the field is flat
    const VolumeSample& Nearest(const Vec3& p) const;
    TerrainHit Raycast(const Vec3& from, const Vec3& dir, float maxDistance) const;
    // Smallest move found that brings a ball of this radius out of the ground; false if there is no room near it.
    bool PushOut(Vec3& centre, float radius) const;
    double TotalMass() const;               // kg
    double Volume() const;                  // m3
    void MassBySoil(double (&kg)[kSoilCount]) const;

    // Edits. Mass out of the ground = mass of the load, to rounding.
    // `pressure` is what the tool can apply, in Pa; `capacity` the loose m3 it can hold, 0 = no limit.
    VolumeDig Excavate(const VolumeBrush& brush, float pressure, float capacity = 0.f);
    // Pours the load from `pos`: heaps at the angle of repose on the first ground below it. Caves under that ground stay.
    VolumeDump Deposit(const Vec3& pos, const SoilLoad& load);
    // A plate, foot or wheel of this radius presses on the ground below `pos`.
    VolumePress Compact(const Vec3& pos, float radius, float pressure);

    std::shared_ptr<const VolumeSnapshot> Snapshot(int chunk) const;

    // Only the chunks that differ from the generated ground. Load refuses anything odd and then changes nothing.
    void Save(std::vector<uint8_t>& out) const;
    // changed gets the chunks whose mesh is out of date.
    bool Load(const uint8_t* data, size_t size, std::vector<int>& changed, std::string* why = nullptr);
    uint64_t ConfigHash() const;

private:
    struct Chunk { std::vector<VolumeSample> samples; uint32_t version = 1; bool modified = false; };
    struct Lens { Vec3 centre; float radius, flatness; const VolumeLens* kind; uint32_t seed; };
    struct Box { int lo[3], hi[3]; bool Empty() const { return lo[0] > hi[0] || lo[1] > hi[1] || lo[2] > hi[2]; } };
    struct Column { int x = 0, y = 0; float ground = 0.f, top = 0.f; bool roofed = false; }; // heights in cells
    struct Heap;
    struct Sum { double volume[kSoilCount] = {}; double wet = 0.0, kg = 0.0; };

    int ChunkOf(int x, int y, int z) const { return ((z >> shift) * cfg.chunksY + (y >> shift)) * cfg.chunksX + (x >> shift); }
    int LocalOf(int x, int y, int z) const { return ((((z & mask) << shift) + (y & mask)) << shift) + (x & mask); }
    float D(int x, int y, int z) const { return At(x, y, z).distance * unit; }
    bool Solid(int x, int y, int z) const { return At(x, y, z).distance < 0; }
    int16_t Pack(float metres) const;
    float Fill(float metres) const { return Clamp(0.5f - metres / cfg.voxel, 0.f, 1.f); }
    double MassOf(const VolumeSample& s) const { return double(Fill(s.distance * unit)) * cellVolume * density[s.soil][s.compaction]; }
    Box Clip(const Vec3& lo, const Vec3& hi) const;     // samples inside, the outermost left out
    float Wall(int x, int y, int z) const;              // distance to the box the ground must stay in
    int FloorCells() const { return floorCells; }       // samples below this height are never removed

    float SurfaceHeight(float x, float y) const;
    void Generate(int chunk, std::vector<VolumeSample>& out) const;

    // Every change goes through Write: it marks the chunks whose mesh depends on the sample.
    void Write(int x, int y, int z, const VolumeSample& s);
    void TakeTouched(std::vector<int>& out);
    // Repairs distances after an edit without changing any fill.
    void Redistance(Box box);
    double DropGhosts(const Box& box, Sum* load);
    double Balance(const std::vector<int>& at, double kg);
    void AddTo(Sum& sum, const VolumeSample& s, double mass) const;
    static SoilLoad ToLoad(const Sum& sum);
    float SurfaceBetween(int x, int y, int below) const; // height in cells where the ground changes between two samples
    bool FindSpan(int x, int y, float from, float low, Column& out) const;
    bool OpenAt(int x, int y, float z) const;
    void Spread(Heap& heap, float apex) const;
    double Pile(Heap& heap, bool write);

    VolumeConfig cfg;
    int dim[3] = {};
    int shift = 4, mask = 15, floorCells = 0;
    float band = 1.f, unit = 1.f;
    double cellVolume = 0.0;
    Vec3 origin;
    VolumeSample outside;
    std::vector<Chunk> chunks;
    std::vector<Lens> lensList;
    float density[kSoilCount][256] = {};  // kg/m3 as it lies, from the soil model
    std::vector<int> dirty;               // chunks touched by the running edit
    std::vector<uint8_t> isDirty;
    std::vector<uint8_t> altered;           // columns changed since VolumeCollapse last looked
    bool anyAltered = false;
    SoilModelUse modelUse;
};
} // namespace terra