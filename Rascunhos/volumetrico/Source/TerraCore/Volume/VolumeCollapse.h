// What happens to ground that can no longer carry itself. Walls that are too high for their soil slide, roofs that are
// too wide come down, pieces cut free fall. The strength is that of Soil/SoilModel.h; the method is in docs/VOLUME.md.
//
// The soil is always in exactly one place: in the field, in a clod on its way, in a block that falls, or landed and
// about to be heaped up. Nothing happens at once: every Step does a bounded share of the work.
#pragma once

#include "VolumeField.h"

#include <unordered_map>

namespace terra
{
// Loose soil on its way down.
struct VolumeClod
{
    Vec3 pos, vel;
    float age = 0.f;        // s
    uint8_t soil = 0, moisture = 0;
    double mass = 0.0;      // kg
};
// A piece without any hold, in one piece until it lands.
struct VolumeBlock
{
    uint32_t id = 0;
    int lo[3] = {}, n[3] = {};          // where it was cut free, in lattice steps
    std::vector<VolumeSample> samples;  // n[0] * n[1] * n[2], x fastest; air all round
    float fallen = 0.f, speed = 0.f;    // m, m/s
    bool rock = false;                  // stays whole
    double mass = 0.0;
};

class TERRACORE_API VolumeCollapse
{
public:
    explicit VolumeCollapse(VolumeField& f);
    // Looks at what has changed and moves what moves. `changed` gets the chunks whose mesh is out of date.
    void Step(float dt, std::vector<int>& changed);
    bool AtRest() const;
    const std::vector<VolumeClod>& Clods() const { return clods; }
    const std::vector<VolumeBlock>& Blocks() const { return blocks; }
    double MovingMass() const;                         // kg not in the field
    void MovingBySoil(double (&kg)[kSoilCount]) const;
    // The mesh input of a block, at the place where it was cut free.
    std::shared_ptr<const VolumeSnapshot> BlockSnapshot(const VolumeBlock& b) const;

    // Height at which a vertical cut in this soil fails, m (Culmann). For tests and tools.
    static float CriticalHeight(ESoil soil, float moisture, float compaction);

    // The field and everything that moves. Load also takes a save of the field alone, and changes nothing if it refuses.
    void Save(std::vector<uint8_t>& out) const;
    bool Load(const uint8_t* data, size_t size, std::vector<int>& changed, std::string* why = nullptr);

private:
    struct Run { int z0, z1; float bottom, top; };     // solid samples and where the surfaces are, in cells
    struct Strength { float c, tangent, side; };       // Pa, tan of the angle, what a wall gives to a roof between
    struct Fail { int x, y; float from, to; float order; Vec3 push; bool roof; };
    struct Landed { double kg[kSoilCount] = {}; double wet = 0.0; Vec3 pos; float wait = 0.f; };

    void Refresh();
    void ReadColumn(int x, int y);
    const std::vector<Run>& Column(int x, int y) const { return runs[size_t(y) * f.dim[0] + x]; }
    const Strength& StrengthAt(int x, int y, int z);
    double Above(int x, int y, float z, float top) const; // kg/m2 between two heights
    static bool GroundBelow(const std::vector<Run>& c, float z, float& ground);
    void CheckSlope(int x, int y, const Run& r);
    void CheckRoof(int x, int y, size_t run);
    void AddFail(const Fail& a);
    void Release(float dt);
    void FreePieces();
    void CutOut(const std::vector<int>& piece);
    void MoveClods(float dt);
    void MoveBlocks(float dt);
    void Land(VolumeBlock& b, float cells);
    void Shatter(const VolumeBlock& b, float cells);
    void AddClods(const double (&kg)[kSoilCount], double wet, const Vec3& at, const Vec3& vel);
    void Heap(float dt);

    VolumeField& f;
    std::vector<std::vector<Run>> runs;
    std::vector<float> sum;            // kg/m2 below each sample, column by column
    std::vector<uint8_t> waiting;      // columns to look at
    std::vector<int> queue;
    size_t next = 0;
    std::vector<int> failAt;           // per column, index into fails
    std::vector<Fail> fails;
    size_t released = 0;
    float perSecond = 0.f, share = 0.f;
    bool lookForPieces = false;
    std::vector<VolumeClod> clods;
    std::vector<VolumeBlock> blocks;
    std::unordered_map<int, Landed> landed;
    std::unordered_map<uint32_t, Strength> known;
    uint32_t lastId = 0;
};
} // namespace terra