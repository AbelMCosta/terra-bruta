// Soil inside a bucket or bed, seen as a cross-section along the tool's X axis.
//
// The shell is a polyline from the lip to the top of the back. What stays inside is everything below
// two lines rising inwards from the lip and from the back at the soil's own angle of repose, so the
// heaped capacity, the fill order and the start of dumping all follow from geometry, tilt, material
// and moisture. The renderer draws the same outline (GetLoadProfile).
#pragma once

#include "IVehicle.h"
#include "Soil/SoilModel.h"

namespace terra
{
namespace veh
{
struct P2 { float x = 0.f, z = 0.f; };

struct Section // lip first, top of the back last; in the space of the bucket or bed part
{
    int n = 0;
    P2 p[10];
    float width = 1.f;
};

struct Outline
{
    static constexpr int kMax = 40;
    int n = 0;
    P2 p[kMax];
    float Area() const;
    void Clip(const P2& through, const P2& normal); // keeps the side the normal points away from
    void Add(const P2& q) { if (n < kMax) p[n++] = q; }
};

// Loose soil behaviour from the mix that is being carried.
struct LoadSoil
{
    float hold = 0.6f;     // rad, steepest slope the load keeps
    float flow = 1.f;      // speed of the stream leaving the lip, 1 = dry sand
    float slab = 0.f;      // 0 pours as grains .. 1 breaks off in slabs
    float stick = 0.f;     // share of the rated volume that clings to the steel
};
LoadSoil DescribeLoad(const SoilLoad& load);

// Region the shell can hold. `up` = world up in tool space (x, z), any length. `lipSlope`: slope the
// soil keeps above the lip, larger while soil in front still supports it.
Outline HoldRegion(const Section& s, const P2& up, float hold, float lipSlope, float heap = 0.f);
float HoldVolume(const Section& s, const P2& up, float hold, float lipSlope, float heap = 0.f);
// The load itself: `area` m2 of the region, levelled at `slope` (rad, positive = higher at the lip).
Outline FillRegion(const Section& s, const P2& up, float hold, float slope, float area);
} // namespace veh

// Outline of the load for drawing, in the space of `part` (x, z of the cross-section). Empty: count 0.
struct LoadProfile
{
    EPart part = EPart::Bucket;
    int count = 0;
    float x[40] = {}, z[40] = {};
    float width = 0.f;      // m, inside width of the tool
    Vec3 up{0.f, 0.f, 1.f}; // world up in part space
};
TERRACORE_API LoadProfile GetLoadProfile(const IVehicle& vehicle);

// Bucket levelling: while the player raises the boom of an excavator without touching the bucket lever, the bucket
// keeps the angle it had. Any bucket input goes through unchanged and sets the angle to keep from then on.
struct TERRACORE_API BucketHelp
{
    bool on = true;
    void Apply(const IVehicle& vehicle, VehicleInput& in);
private:
    bool holding = false;
    float angle = 0.f; // rad, above the plane of the house
};

// Puts soil straight into the bucket or bed (conveyors, hoppers); takes what fits out of `from` and returns the volume.
TERRACORE_API float AddLoad(IVehicle& vehicle, SoilLoad& from);
} // namespace terra
