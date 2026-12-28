#include "Vehicle/VehicleLoad.h"

namespace terra
{
namespace veh
{
namespace
{
P2 Sub(const P2& a, const P2& b) { return {a.x - b.x, a.z - b.z}; }
P2 Mad(const P2& a, const P2& d, float t) { return {a.x + d.x * t, a.z + d.z * t}; }
float Dot2(const P2& a, const P2& b) { return a.x * b.x + a.z * b.z; }
P2 Unit(const P2& a, const P2& fallback)
{
    const float l = std::sqrt(Dot2(a, a));
    return l > 1e-5f ? P2{a.x / l, a.z / l} : fallback;
}

struct Frame { P2 up, in, mouth; float facing; }; // in: horizontal, from the lip towards the back; mouth: outward

Frame Look(const Section& s, const P2& upRaw)
{
    Frame f;
    f.up = Unit(upRaw, {0.f, 1.f});
    const P2 lip = s.p[0], back = s.p[s.n - 1];
    P2 mid;
    for (int i = 0; i < s.n; ++i) { mid.x += s.p[i].x / s.n; mid.z += s.p[i].z / s.n; }
    const P2 along = Unit(Sub(back, lip), {1.f, 0.f});
    f.mouth = {-along.z, along.x};
    if (Dot2(f.mouth, Sub(mid, lip)) > 0.f) f.mouth = {-f.mouth.x, -f.mouth.z};
    f.in = {f.up.z, -f.up.x};
    // Towards the inside of the shell as seen from the lip.
    if (Dot2(f.in, Sub(mid, lip)) < 0.f) f.in = {-f.in.x, -f.in.z};
    f.facing = Dot2(f.mouth, f.up);
    return f;
}
} // namespace

float Outline::Area() const
{
    float a = 0.f;
    for (int i = 0; i < n; ++i)
    {
        const P2 &u = p[i], &v = p[(i + 1) % n];
        a += u.x * v.z - v.x * u.z;
    }
    return std::fabs(a) * 0.5f;
}

void Outline::Clip(const P2& through, const P2& normal)
{
    Outline out;
    for (int i = 0; i < n; ++i)
    {
        const P2 &a = p[i], &b = p[(i + 1) % n];
        const float da = Dot2(Sub(a, through), normal), db = Dot2(Sub(b, through), normal);
        if (da <= 0.f) out.Add(a);
        if ((da < 0.f && db > 0.f) || (da > 0.f && db < 0.f)) out.Add(Mad(a, Sub(b, a), da / (da - db)));
    }
    *this = out;
}

LoadSoil DescribeLoad(const SoilLoad& load)
{
    LoadSoil r;
    const float total = load.Total();
    if (total <= 1e-6f) return r;
    const float m = Clamp(load.moisture, 0.f, 1.f);
    r.hold = r.flow = 0.f;
    for (int i = 0; i < kSoilCount; ++i)
    {
        const float f = load.volume[i] / total;
        if (f <= 0.f) continue;
        const ESoil soil = static_cast<ESoil>(i);
        const SoilProps s = GetSoilProps(soil, m);
        // Dug soil keeps about an eighth of its cohesion between the lumps.
        const float lumps = s.hardness > 0.4f ? 0.f : 0.12f * s.cohesion / (s.density * kGravity * 0.5f);
        r.hold += f * std::atan(std::tan(s.reposeAngle) + std::min(lumps, 0.5f));
        const float clay = GetSoilModel().material[i].stickiness;
        const float sticky = clay * Smooth01((m - 0.18f) / 0.3f) * (1.f - 0.7f * Smooth01((m - 0.85f) / 0.15f));
        r.stick += f * 0.16f * sticky;
        const float body = clay * Clamp(s.cohesion / 12000.f, 0.f, 1.f);
        r.slab += f * std::max(body, sticky);
        const float coarse = GetSoilModel().material[i].flow;
        r.flow += f * coarse * (1.f - 0.65f * std::max(0.6f * body, sticky));
    }
    return r;
}

Outline HoldRegion(const Section& s, const P2& upRaw, float hold, float lipSlope, float heap)
{
    const Frame f = Look(s, upRaw);
    Outline o;
    if (s.n < 3 || f.facing < -std::sin(hold)) return o; // mouth faces down: nothing below the soil
    const P2 lip = s.p[0], back = s.p[s.n - 1];
    for (int i = 0; i < s.n; ++i) o.Add(s.p[i]);
    o.Add(Mad(back, f.mouth, 4.f));
    o.Add(Mad(lip, f.mouth, 4.f));
    const auto slope = [&](const P2& from, float side, float angle)
    {
        const float c = std::cos(angle), si = std::sin(angle);
        // Normal of the line rising towards `side * in`.
        o.Clip(from, {f.up.x * c - f.in.x * side * si, f.up.z * c - f.in.z * side * si});
    };
    // Nothing rests beyond the lip, or beyond the back plate when that is on the far side.
    o.Clip(lip, {-f.in.x, -f.in.z});
    slope(Mad(lip, f.up, heap), 1.f, lipSlope); // a heap outside that buries the lip holds the soil up
    if (Dot2(Sub(back, lip), f.in) > 0.f)
    {
        o.Clip(back, f.in);
        slope(back, -1.f, hold);
    }
    return o;
}

float HoldVolume(const Section& s, const P2& up, float hold, float lipSlope, float heap)
{
    Outline o = HoldRegion(s, up, hold, lipSlope, heap);
    const float all = o.Area();
    o.Clip(s.p[0], Look(s, up).mouth);
    const float struck = o.Area();
    // The part above the rim also slopes down to both side plates.
    return s.width * (struck + 0.8f * (all - struck));
}

Outline FillRegion(const Section& s, const P2& upRaw, float hold, float slope, float area)
{
    // At rest the soil falls to the lip at its own angle; only what is just running out, or held by the ground, stands steeper.
    Outline room = HoldRegion(s, upRaw, hold, hold);
    if (room.n < 3 || room.Area() < area)
    {
        float steep = 1.35f, flat = hold;
        room = HoldRegion(s, upRaw, hold, steep);
        for (int i = 0; i < 8 && room.Area() > area; ++i)
        {
            const float mid = 0.5f * (steep + flat);
            const Outline o = HoldRegion(s, upRaw, hold, mid);
            if (o.n >= 3 && o.Area() >= area) { steep = mid; room = o; } else flat = mid;
        }
    }
    if (room.n < 3 || room.Area() <= area) return room;
    const Frame f = Look(s, upRaw);
    const float c = std::cos(slope), si = std::sin(slope);
    const P2 normal = {f.up.x * c + f.in.x * si, f.up.z * c + f.in.z * si}; // falls towards the back when slope > 0
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < room.n; ++i) { const float d = Dot2(room.p[i], normal); lo = std::min(lo, d); hi = std::max(hi, d); }
    Outline cut;
    for (int i = 0; i < 18; ++i)
    {
        const float mid = 0.5f * (lo + hi);
        cut = room;
        cut.Clip({normal.x * mid, normal.z * mid}, normal);
        if (cut.Area() < area) lo = mid; else hi = mid;
    }
    return cut;
}
} // namespace veh
} // namespace terra
