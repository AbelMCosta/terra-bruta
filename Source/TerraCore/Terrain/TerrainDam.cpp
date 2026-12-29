// An earth dam with a lake for pictures and measurements: the shape of Tests/test_breach.cpp on any map.
#include "TerrainImpl.h"

namespace terra
{
namespace
{
constexpr float kLake = 56.f, kHalf = 20.f, kValley = 34.f, kBank = 5.f, kBlend = 17.f; // m: a bank as high as the rim, then the way down to the map
// u: m downstream of the dam, v: m across.
template <class F> void ForDam(Terrain& t, const DamPlan& p, F&& f)
{
    Grid& g = t.Data();
    const float dx = p.dir == 0 ? 1.f : p.dir == 2 ? -1.f : 0.f, dy = p.dir == 1 ? 1.f : p.dir == 3 ? -1.f : 0.f;
    for (int y = 0; y < g.ny; ++y)
        for (int x = 0; x < g.nx; ++x)
        {
            const float rx = g.origin.x + x * g.cell - p.at.x, ry = g.origin.y + y * g.cell - p.at.y;
            const float u = rx * dx + ry * dy, v = ry * dx - rx * dy;
            if (u >= -kLake - kBlend && u <= kValley + kBlend && std::fabs(v) <= kHalf + kBlend) f(y * g.nx + x, u, v);
        }
}
} // namespace

void ShapeDam(ITerrain& terrain, const DamPlan& p)
{
    Terrain& t = static_cast<Terrain&>(terrain);
    Grid& g = t.Data();
    ForDam(t, p, [&](int i, float u, float v)
    {
        const float side = kHalf - std::fabs(v), edge = u < 0.f ? std::min(u + kLake, side) : side;
        float up = Clamp(2.f - edge, 0.f, 2.f);
        up = std::max(up, Clamp((3.4f - std::fabs(u)) * 0.6f, 0.f, 1.5f));
        float z = p.at.z - 1.2f + up - 0.02f * std::max(u, 0.f);
        const float out = std::max(std::max(-kLake - u, u - kValley), -side); // m outside the shape
        const bool inside = out <= 0.f;
        if (!inside) z = Lerp(z, g.h[i], Smooth01((out - kBank) / (kBlend - kBank)));
        Column& c = g.col[i];
        c = Column();
        c.rock = std::min(p.at.z - 5.f, z - 1.f);
        c.bank[0] = z - c.rock;
        c.bankSoil[0] = static_cast<uint8_t>(inside ? p.soil : ESoil::Topsoil);
        g.comp[i] = p.firm;
        g.moisture[i] = 0.3f;
        const float ragged = 1.6f * std::sin(u * 0.9f + 2.f * std::sin(v * 0.7f)) * std::sin(v * 1.1f + 1.3f * std::sin(u * 0.5f)); // no ruler lines in the grass
        const bool bare = z < p.at.z + 0.2f && u < 0.f || std::fabs(u) < 4.5f + 0.4f * ragged && std::fabs(v) < kHalf - 1.f || u > 0.f && std::fabs(v) < 7.f + ragged && u < kValley + kBlend;
        g.grass[i] = bare ? 0 : 220;
        g.water[i] = inside && u < 0.f ? std::max(0.f, p.at.z - z) : 0.f;
        t.Refresh(i);
    });
}

void NotchDam(ITerrain& terrain, const DamPlan& p)
{
    Terrain& t = static_cast<Terrain&>(terrain);
    Grid& g = t.Data();
    ForDam(t, p, [&](int i, float u, float v)
    {
        const float over = g.h[i] - (p.at.z - 0.25f);
        if (std::fabs(u) > 3.6f || std::fabs(v) > 0.63f || over <= 0.f) return;
        Column& c = g.col[i];
        if (c.bank[0] <= over) return;
        c.bank[0] -= over;
        t.Refresh(i);
    });
}
} // namespace terra