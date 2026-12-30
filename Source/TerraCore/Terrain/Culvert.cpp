#include "Terrain/Culvert.h"

#include <algorithm>
#include <cmath>

namespace terra
{
namespace
{
constexpr float kReach = 1.5f;   // m, radius of the pool in front of a mouth
constexpr float kAhead = 0.9f;   // m from the mouth to the middle of that pool

struct Mouth
{
    Vec3 pool;
    float soil = 0.f, level = 0.f; // m, highest soil in front of the opening; water level
    float open = 0.f;
};

Mouth Look(const ITerrain& t, const Vec3& end, const Vec3& out, float diameter)
{
    Mouth m;
    m.pool = end + out * kAhead;
    const TerrainSample s = t.Sample(m.pool.x, m.pool.y);
    m.pool.z = s.height;
    m.level = s.height + s.waterDepth;
    m.soil = std::max(s.height, t.HeightAt(end.x + 0.35f * out.x, end.y + 0.35f * out.y));
    m.open = Clamp((end.z + diameter - m.soil) / diameter, 0.f, 1.f);
    return m;
}

double Held(const ITerrain& t, const Vec3& pool)
{
    const float cell = t.CellSize(), wide = kReach + cell;
    double v = 0.0;
    for (float y = -wide; y <= wide; y += cell)
        for (float x = -wide; x <= wide; x += cell) v += double(t.Sample(pool.x + x, pool.y + y).waterDepth) * cell * cell;
    return v;
}
}

CulvertFlow RunCulvert(ITerrain& t, const Culvert& pipe, float dt)
{
    CulvertFlow out;
    const float dx = pipe.b.x - pipe.a.x, dy = pipe.b.y - pipe.a.y, length = std::sqrt(dx * dx + dy * dy);
    if (!(length > 0.5f) || !(pipe.diameter > 0.05f) || !(dt > 0.f)) return out;
    const Vec3 along(dx / length, dy / length, 0.f);
    const Mouth a = Look(t, pipe.a, along * -1.f, pipe.diameter), b = Look(t, pipe.b, along, pipe.diameter);
    out.openA = a.open;
    out.openB = b.open;
    const float open = std::min(a.open, b.open);
    if (open < 0.05f) return out;

    const bool forward = a.level > b.level;
    const Mouth& from = forward ? a : b;
    const Mouth& to = forward ? b : a;
    // The water has to climb over the highest point of the floor and of the soil in front of the mouths.
    const float sill = std::max(std::max(pipe.a.z, pipe.b.z), std::max(a.soil, b.soil));
    const float deep = from.level - sill, head = from.level - std::max(to.level, sill);
    if (deep < 0.01f || head < 0.002f) return out;

    // Losses at the entrance, at the outlet and along the concrete; the pipe need not run full.
    const float full = 0.25f * kPi * pipe.diameter * pipe.diameter;
    const float area = full * std::min(open, Clamp(deep / pipe.diameter, 0.f, 1.f));
    const float speed = std::sqrt(2.f * kGravity * head / (1.5f + 0.02f * length / pipe.diameter));
    // Never more than brings both pools to one level, or the water would swing to and fro.
    const float pool = kPi * kReach * kReach;
    const float want = std::min(area * speed * dt, 0.25f * pool * head);

    const double before = Held(t, from.pool);
    t.AddWater(from.pool, kReach, -want);
    const float moved = float(std::max(0.0, before - Held(t, from.pool)));
    if (moved > 0.f) t.AddWater(to.pool, kReach, moved);
    out.volume = forward ? moved : -moved;
    return out;
}
} // namespace terra
