// Loose soil as grains: where the steel of a tool is, and how a bed gathers what falls into it.
// The plates follow the drawn blade, buckets and beds, so that grains lie on what the player sees.
#include "Terrain/ToolSurfaces.h"
#include "Vehicle/VehicleSim.h"

namespace terra
{
namespace veh
{
namespace
{
constexpr float kThick = 0.03f; // half thickness of a plate, behind its working face
// Inside of the drawn truck body: half width and height above the hinge, from the floor to the rim.
constexpr P2 kTruck[4] = {{0.55f, 0.10f}, {0.73f, 0.48f}, {1.42f, 0.92f}, {1.46f, 1.70f}};
constexpr float kTruckLength = 4.6f; // m, mean length of the load

struct Plates
{
    static constexpr int kMost = 32;
    const Transform& space;
    ToolPart part[kMost];
    int n = 0;

    // A plate whose working face has its middle at `mid`; it lies in the local XY plane of `rot`.
    void Add(const Vec3& mid, const Quat& rot, float halfX, float halfY, float side)
    {
        if (n >= kMost) return;
        ToolPart& p = part[n++];
        p.half = {halfX, halfY, kThick};
        p.pose.pos = space.ToWorld(mid - rot.Rotate({0.f, 0.f, side}) * kThick);
        p.pose.rot = space.rot * rot;
        p.inner = {0.f, 0.f, side};
    }
    // A strip across the tool from `a` to `b` of the section, soil on the given side of its direction.
    void Strip(const P2& a, const P2& b, float width, float side)
    {
        const float dx = b.x - a.x, dz = b.z - a.z, len = std::sqrt(dx * dx + dz * dz);
        if (len > 0.03f) Add({0.5f * (a.x + b.x), 0.f, 0.5f * (a.z + b.z)}, Quat::FromAxisAngle({0.f, 1.f, 0.f}, std::atan2(-dz, dx)), 0.5f * len, 0.5f * width, side);
    }
    // An upright side plate; `s` is the side of the machine, the soil lies towards the middle.
    void Side(float x0, float x1, float z0, float z1, float y, float s)
    {
        if (n >= kMost || x1 - x0 < 0.02f || z1 - z0 < 0.02f) return;
        ToolPart& p = part[n++];
        p.half = {0.5f * (x1 - x0), kThick, 0.5f * (z1 - z0)};
        p.pose.pos = space.ToWorld({0.5f * (x0 + x1), s * (y + kThick), 0.5f * (z0 + z1)});
        p.pose.rot = space.rot;
        p.inner = {0.f, -s, 0.f};
    }
};

// Bucket or box: the strips of the section, and sides cut into slices so that they end at the mouth line.
void AddShell(Plates& out, const Section& s, float width, int slices, bool full)
{
    P2 mid;
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < s.n; ++i)
    {
        mid.x += s.p[i].x / float(s.n);
        mid.z += s.p[i].z / float(s.n);
        lo = std::min(lo, s.p[i].x);
        hi = std::max(hi, s.p[i].x);
    }
    for (int i = 0; i + 1 < s.n; ++i)
    {
        const P2 &a = s.p[i], &b = s.p[i + 1];
        out.Strip(a, b, width, (mid.x - a.x) * -(b.z - a.z) + (mid.z - a.z) * (b.x - a.x) > 0.f ? 1.f : -1.f);
    }
    if (full)
    {
        out.Strip(s.p[s.n - 1], s.p[0], width, 1.f);
        out.part[out.n - 1].inner = {}; // a lid only keeps more soil out
    }
    for (int k = 0; k < slices; ++k)
    {
        const float x0 = Lerp(lo, hi, float(k) / slices), x1 = Lerp(lo, hi, float(k + 1) / slices), x = 0.5f * (x0 + x1);
        float z0 = 1e9f, z1 = -1e9f;
        for (int i = 0; i < s.n; ++i)
        {
            const P2 &a = s.p[i], &b = s.p[(i + 1) % s.n];
            if ((a.x - x) * (b.x - x) > 0.f || a.x == b.x) continue;
            const float z = Lerp(a.z, b.z, (x - a.x) / (b.x - a.x));
            z0 = std::min(z0, z);
            z1 = std::max(z1, z);
        }
        for (float side = -1.f; side < 2.f; side += 2.f) out.Side(x0, x1, z0, z1, 0.5f * width, side);
    }
}

// Mouldboard: hollow in the middle, both ends curled forward, end plates.
void AddBlade(Plates& out)
{
    constexpr P2 kFace[5] = {{0.02f, 0.f}, {-0.15f, 0.26f}, {-0.205f, 0.62f}, {-0.12f, 1.f}, {0.08f, 1.34f}};
    constexpr float kStraight = 1.05f, kEnd = 1.6f, kCurl = 0.55f;
    const float turn = std::atan(kCurl), half = 0.5f * (kEnd - kStraight) / std::cos(turn), ahead = 0.5f * (kEnd - kStraight) * kCurl;
    for (int i = 0; i < 4; ++i)
    {
        const P2 &a = kFace[i], &b = kFace[i + 1];
        const float dx = b.x - a.x, dz = b.z - a.z, len = std::sqrt(dx * dx + dz * dz);
        const Quat lean = Quat::FromAxisAngle({0.f, 1.f, 0.f}, std::atan2(-dz, dx));
        const Vec3 mid(0.5f * (a.x + b.x), 0.f, 0.5f * (a.z + b.z));
        out.Add(mid, lean, 0.5f * len, kStraight, -1.f);
        for (float s = -1.f; s < 2.f; s += 2.f)
            out.Add(mid + Vec3(ahead, s * 0.5f * (kStraight + kEnd), 0.f), YawRight(-s * turn) * lean, 0.5f * len, half, -1.f);
    }
    for (float s = -1.f; s < 2.f; s += 2.f) out.Side(0.f, 0.27f, 0.02f, 1.22f, kEnd, s);
}

// Truck body: a V that opens in two bends, chute at the tail, front wall leaning forward.
void AddTruck(Plates& out)
{
    constexpr float kTail = -0.85f, kLevel = 0.05f, kLow = 3.9f, kHead = 4.3f;
    out.Strip({kTail, 0.55f}, {kLevel, 0.10f}, 1.6f, 1.f);
    out.Strip({kLevel, 0.10f}, {kLow, 0.10f}, 2.f * kTruck[0].x, 1.f);
    out.Strip({kLow, 0.10f}, {kHead, 1.f}, 2.8f, 1.f);
    out.Strip({kHead, 1.f}, {kHead + 0.05f, 2.1f}, 2.9f, 1.f);
    for (float s = -1.f; s < 2.f; s += 2.f)
        for (int i = 0; i < 3; ++i)
        {
            const P2 &a = kTruck[i], &b = kTruck[i + 1];
            const float dy = b.x - a.x, dz = b.z - a.z, x0 = i == 2 ? kTail + 0.35f : kTail;
            out.Add({0.5f * (x0 + kHead), s * 0.5f * (a.x + b.x), 0.5f * (a.z + b.z)}, Quat::FromAxisAngle({1.f, 0.f, 0.f}, std::atan2(dz, s * dy)),
                    0.5f * (kHead - x0), 0.5f * std::sqrt(dy * dy + dz * dz), s);
        }
}
} // namespace

// Height of the levelled load above the hinge, in the part space of the bed.
float Machine::BedLevel() const
{
    const float have = St.load.Total();
    if (S.type != EVehicle::ArticulatedTruck) return S.bed[2] - S.tool.pivot.z + have / ((S.bed[3] - S.bed[0]) * (S.bed[4] - S.bed[1]));
    float area = have / kTruckLength;
    for (int i = 0; i < 3; ++i)
    {
        const float w = 2.f * kTruck[i].x, high = kTruck[i + 1].z - kTruck[i].z, grow = 2.f * (kTruck[i + 1].x - kTruck[i].x) / high, all = high * (w + 0.5f * grow * high);
        if (area < all) return kTruck[i].z + (std::sqrt(w * w + 2.f * grow * area) - w) / grow;
        area -= all;
    }
    return kTruck[3].z + area / (2.f * kTruck[3].x);
}

// Once per substep, after the tool has moved.
void Machine::TouchSoil()
{
    if (!HasGrains(T)) return;
    const bool bed = S.bed[3] > S.bed[0];
    const Transform space = Compose(B[S.tool.body].model, bed ? BedPose() : ToolPose());
    Plates out{space};
    Section s;
    if (S.type == EVehicle::Dozer) AddBlade(out);
    else if (S.type == EVehicle::ArticulatedTruck) AddTruck(out);
    else if (!Shell(s)) {} // roller, bike: no tool, but a body that soil must not grow into
    else if (bed) AddShell(out, s, S.bed[4] - S.bed[1], 1, false);
    // Full or not depends on the load, not on Room(): an empty bucket whose mouth points outwards stays open.
    else AddShell(out, s, S.type == EVehicle::WheelLoader ? 2.72f : 1.18f, 4, St.load.Total() > 0.95f * S.tool.capacity);
    if (bed && St.joint[0] < 0.05f && St.load.Total() > 0.5f)
    {
        // What does not fit lies on the load and runs off over the rim.
        const float z = BedLevel(), x0 = S.bed[0] - S.tool.pivot.x + 0.5f, x1 = S.bed[3] - S.tool.pivot.x;
        out.Strip({x0, z}, {x1, z}, S.bed[4] - S.bed[1] - 0.1f, 1.f);
    }
    for (const BoxSpec& b : S.boxes)
    {
        if (out.n >= Plates::kMost) break;
        ToolPart& p = out.part[out.n++];
        p.half = b.half;
        p.pose = {B[b.body].model.ToWorld(b.centre), B[b.body].model.rot};
        p.inner = {};
        p.body = true;
    }
    if (S.type == EVehicle::DirtBike) // its boxes end above the wheels, which would be lifted out of a fall of soil
        for (const ContactSpec& w : S.contacts)
        {
            if (out.n >= Plates::kMost) break;
            ToolPart& p = out.part[out.n++];
            p.half = {0.7f * w.radius, 0.5f * w.width, w.radius - 0.05f};
            p.pose = {B[w.body].model.ToWorld(w.pos), B[w.body].model.rot};
            p.inner = {};
            p.body = true;
        }
    MoveTool(T, this, out.part, out.n);
}

// A bed under a bucket takes the grains that reach its floor or its load.
void Machine::Gather(float dt)
{
    if (Catching <= 0.f) return;
    Catching -= dt;
    const float room = 1.05f * S.tool.capacity - St.load.Total();
    if (Steps % 4 != 0 || room <= 0.f) return;
    const float x0 = S.bed[0] - S.tool.pivot.x, x1 = S.bed[3] - S.tool.pivot.x, z0 = S.bed[2] - S.tool.pivot.z, z1 = BedLevel() + 0.12f;
    const Transform bed = Compose(B[S.tool.body].model, BedPose());
    Transform box = bed;
    box.pos = bed.ToWorld({0.5f * (x0 + x1), 0.f, 0.5f * (z0 + z1)});
    CatchSoil(T, box, {0.5f * (x1 - x0) + 0.05f, 0.5f * (S.bed[4] - S.bed[1]), 0.5f * (z1 - z0)}, room, St.load);
}
} // namespace veh
} // namespace terra