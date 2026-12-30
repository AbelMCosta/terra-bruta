// World generator: an original valley with a stream, bog, cliff, ore lenses and work pads.
// Any change here alters saved games: bump kGeneratorVersion in TerrainSave.cpp.
#include "TerrainImpl.h"
#include <vector>
#include <utility>
#include <queue>
#include <functional>

namespace terra
{
namespace
{
// The layout is written for a 512 m map in coordinates u, v (-256..256) and scales with map size.
struct Site { MapPoi::Type type; float u, off, r; ESoil ore; }; // off: across the valley from its axis
const Site kSites[] = {
    {MapPoi::Depot, -70.f, 36.f, 26.f, ESoil::Topsoil},
    {MapPoi::Shop, -150.f, 32.f, 18.f, ESoil::Topsoil},
    {MapPoi::SellPoint, -8.f, 60.f, 15.f, ESoil::Topsoil},
    {MapPoi::Crusher, 62.f, 40.f, 17.f, ESoil::Topsoil},
    {MapPoi::TrackSite, 175.f, 34.f, 46.f, ESoil::Topsoil},
    {MapPoi::Bog, -62.f, -76.f, 23.f, ESoil::Mud},
    {MapPoi::Cliff, 60.f, -80.f, 26.f, ESoil::Topsoil},
    {MapPoi::OreDeposit, 128.f, -66.f, 14.f, ESoil::CoalOre},
    {MapPoi::OreDeposit, -190.f, -72.f, 13.f, ESoil::CoalOre},
    {MapPoi::OreDeposit, 205.f, -68.f, 12.f, ESoil::IronOre},
    {MapPoi::OreDeposit, -135.f, -84.f, 11.f, ESoil::IronOre},
    {MapPoi::OreDeposit, -112.f, 80.f, 11.f, ESoil::CopperOre},
    {MapPoi::OreDeposit, 30.f, 92.f, 10.f, ESoil::CopperOre},
    {MapPoi::OreDeposit, 100.f, 92.f, 8.f, ESoil::GoldOre},
    // Digging areas. New sites go to the end: kRoad uses indices.
    {MapPoi::WetGround, -30.f, 1.f, 21.f, ESoil::Clay},
    {MapPoi::DryGround, 112.f, 4.f, 25.f, ESoil::Clay},
    {MapPoi::SandGround, 25.f, 6.f, 23.f, ESoil::Sand},
    {MapPoi::GravelPit, -110.f, 1.f, 24.f, ESoil::Gravel},
    {MapPoi::StonyGround, -207.f, 24.f, 28.f, ESoil::Gravel},
    {MapPoi::WetGround, 167.f, -83.f, 18.f, ESoil::Clay},
    {MapPoi::DryGround, -152.f, 78.f, 20.f, ESoil::Clay},
};
constexpr int kSiteCount = static_cast<int>(sizeof(kSites) / sizeof(kSites[0]));
constexpr int kRoad[5] = {1, 0, 2, 3, 4}; // site indices joined by the starting dirt road
constexpr float kStreamDepth = 0.24f;

bool IsArea(const Site& s) { return s.type >= MapPoi::WetGround; }
bool IsPad(const Site& s) { return s.type == MapPoi::Depot || s.type == MapPoi::Shop || s.type == MapPoi::SellPoint || s.type == MapPoi::Crusher; }
float Axis(float u) { return 38.f * std::sin(u / 85.f); }
float StreamV(float u) { return Axis(u) - 30.f + 9.f * std::sin(u / 37.f); }
float Floor(float u) { return 14.f + 0.02f * (u + 256.f); }

uint32_t Hash(uint32_t x, uint32_t y, uint32_t seed)
{
    uint32_t h = seed * 0x9E3779B1u ^ x * 0x85EBCA77u ^ y * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
float Hash01(uint32_t x, uint32_t y, uint32_t seed) { return float(Hash(x, y, seed) >> 8) / 16777216.f; }

// Gradient noise, about -0.7..0.7.
float Noise(float x, float y, uint32_t seed)
{
    static const float kG[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {.7071f, .7071f}, {-.7071f, .7071f}, {.7071f, -.7071f}, {-.7071f, -.7071f}};
    const float fx = std::floor(x), fy = std::floor(y);
    const uint32_t ix = static_cast<uint32_t>(static_cast<int>(fx)), iy = static_cast<uint32_t>(static_cast<int>(fy));
    const float tx = x - fx, ty = y - fy;
    const auto corner = [&](uint32_t ox, uint32_t oy)
    {
        const float* gr = kG[Hash(ix + ox, iy + oy, seed) & 7u];
        return gr[0] * (tx - float(ox)) + gr[1] * (ty - float(oy));
    };
    const float sx = tx * tx * tx * (tx * (tx * 6.f - 15.f) + 10.f), sy = ty * ty * ty * (ty * (ty * 6.f - 15.f) + 10.f);
    return Lerp(Lerp(corner(0, 0), corner(1, 0), sx), Lerp(corner(0, 1), corner(1, 1), sx), sy);
}
float Fbm(float x, float y, uint32_t seed, int octaves)
{
    float s = 0.f, a = 1.f;
    for (int k = 0; k < octaves; ++k) { s += a * Noise(x, y, seed + uint32_t(k) * 101u); a *= 0.5f; x = x * 2.03f + 17.3f; y = y * 2.03f - 9.1f; }
    return s;
}

float SegmentDistance(float px, float py, float ax, float ay, float bx, float by)
{
    const float dx = bx - ax, dy = by - ay;
    const float t = Clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.f, 1.f);
    return std::hypot(px - ax - t * dx, py - ay - t * dy);
}

// Vertical joints that split rock into blocks: which block a point is in (0..1) and how far its edge is, in cells.
struct Joint { float id, edge; };
Joint Joints(float x, float y, uint32_t seed)
{
    const float fx = std::floor(x), fy = std::floor(y);
    float d1 = 9.f, d2 = 9.f, x1 = 0.f, y1 = 0.f, x2 = 0.f, y2 = 0.f, id = 0.f;
    for (int oy = -1; oy <= 1; ++oy)
        for (int ox = -1; ox <= 1; ++ox)
        {
            const uint32_t h = Hash(static_cast<uint32_t>(static_cast<int>(fx) + ox), static_cast<uint32_t>(static_cast<int>(fy) + oy), seed);
            const float px = float(ox) + 0.1f + 0.8f * float(h & 1023u) / 1023.f - (x - fx), py = float(oy) + 0.1f + 0.8f * float((h >> 10) & 1023u) / 1023.f - (y - fy);
            const float d = px * px + py * py;
            if (d < d1) { d2 = d1; x2 = x1; y2 = y1; d1 = d; x1 = px; y1 = py; id = float(h >> 20) / 4095.f; }
            else if (d < d2) { d2 = d; x2 = px; y2 = py; }
        }
    return {id, (d2 - d1) / (2.f * std::max(0.05f, std::hypot(x2 - x1, y2 - y1)))};
}
// Bedded rock weathers into steps: flat ledges and steep faces, broken along joints so that no ledge runs on for long.
float Ledges(float u, float v, float h, float thick, float block, float amount, float broken, uint32_t seed)
{
    const float wx = u + 0.25f * block * Noise(u / block * 0.9f, v / block * 0.9f, seed + 1u), wy = v + 0.25f * block * Noise(u / block * 0.9f, v / block * 0.9f, seed + 2u);
    const Joint j = Joints(wx / block, wy / block, seed + 3u);
    const float bed = h + 0.11f * u - 0.06f * v + 0.4f * thick * Noise(u / 34.f, v / 34.f, seed + 4u);
    const float q = bed / thick + broken * (j.id - 0.5f), f = q - std::floor(q);
    const float step = 0.10f * f + 0.90f * Smooth01((f - 0.52f) / 0.24f);
    // Open joints, a little lower than the blocks beside them.
    const float crack = 1.f - Smooth01(j.edge * block / 0.55f);
    return h + amount * (thick * (step - f) - 0.09f * thick * crack);
}

struct Place // distances of one point to the features of the layout
{
    float stream, road, site[kSiteCount];
};
Place Locate(float u, float v)
{
    Place p;
    // Horizontal offset corrected by the local slope of the course.
    const float slope = (StreamV(u + 1.f) - StreamV(u - 1.f)) * 0.5f;
    p.stream = std::fabs(v - StreamV(u)) / std::sqrt(1.f + slope * slope);
    for (int k = 0; k < kSiteCount; ++k) p.site[k] = std::hypot(u - kSites[k].u, v - Axis(kSites[k].u) - kSites[k].off);
    p.road = 1e9f;
    for (int k = 0; k + 1 < 5; ++k)
    {
        const Site &a = kSites[kRoad[k]], &b = kSites[kRoad[k + 1]];
        p.road = std::min(p.road, SegmentDistance(u, v, a.u, Axis(a.u) + a.off, b.u, Axis(b.u) + b.off));
    }
    return p;
}
float BogLevel(const Site& s) { return Floor(s.u) + 1.0f; }
float WetLevel(const Site& s) { return Floor(s.u) + 1.3f; } // of the puddles
// Distance to an area, bent so that no edge is a circle; the area ends at its radius.
float AreaDistance(int k, float u, float v, const Place& p, uint32_t seed)
{
    const uint32_t own = seed + 71u + uint32_t(k) * 13u;
    return p.site[k] + 11.f * Noise(u / 17.f, v / 17.f, own) + 4.f * Noise(u / 6.f, v / 6.f, own + 5u);
}
constexpr float kAreaReach = 22.f; // beyond the radius: nothing of an area further out

// The ground of an area keeps some of the hills and gets a shape of its own.
float AreaElevation(int k, float u, float v, float h, float relief, const Place& p, uint32_t seed)
{
    const Site& s = kSites[k];
    if (p.site[k] > s.r + kAreaReach) return h;
    const float dist = AreaDistance(k, u, v, p, seed), in = 1.f - Smooth01((dist - s.r + 7.f) / 12.f);
    switch (s.type)
    {
    case MapPoi::WetGround:
    {
        // A flat hollow; what lies below one level holds water, and a low rim keeps it in.
        const float level = WetLevel(s);
        const float mounds = 1.5f * Smooth01((Noise(u / 15.f, v / 15.f, seed + 81u) - 0.12f) / 0.4f);
        const float floor = level + std::max(-0.19f, 0.16f + 0.75f * Noise(u / 10.f, v / 10.f, seed + 83u)) + mounds;
        const float rim = Lerp(std::max(h, level + 0.12f), h, Smooth01((dist - s.r - 5.f) / 14.f));
        return Lerp(rim, floor, in);
    }
    case MapPoi::DryGround: return h - 0.5f * relief * in;
    case MapPoi::SandGround:
    {
        const float crest = 1.f - std::min(1.f, 2.4f * std::fabs(Noise((0.92f * u + 0.39f * v) / 13.f, (0.92f * v - 0.39f * u) / 34.f, seed + 85u)));
        return h + in * (1.3f * crest * crest - 0.4f - 0.65f * relief);
    }
    case MapPoi::GravelPit:
    {
        // A worked bowl: open towards the road, a face below repose on the other sides.
        const float across = (v - Axis(s.u) - s.off) / std::max(p.site[k], 1.f);
        const float closed = Smooth01((0.72f - across) / 0.55f);
        const float bowl = Floor(s.u) + 0.5f + 0.25f * Noise(u / 7.f, v / 7.f, seed + 87u) + 5.6f * closed * Smooth01((dist - 0.42f * s.r) / 14.5f);
        return Lerp(bowl, h, Smooth01((dist - s.r + 1.f) / 18.f));
    }
    case MapPoi::StonyGround:
        return h + in * (1.1f * Smooth01((Noise(u / 8.f, v / 8.f, seed + 89u) - 0.12f) / 0.3f) + 0.3f * Fbm(u / 3.f, v / 3.f, seed + 91u, 2));
    default: return h;
    }
}

// Uneven ground everywhere, so that there is always something to level: knolls and hollows of a few
// metres, humps a machine feels, and earth banks too steep for grass that show the soil below.
float Relief(float u, float v, uint32_t seed)
{
    const float hills = 3.4f * Noise(u / 31.f, v / 31.f, seed + 51u) + 1.5f * Noise(u / 14.f, v / 14.f, seed + 53u) + 0.45f * Noise(u / 6.5f, v / 6.5f, seed + 57u);
    const float step = Noise(u / 37.f, v / 37.f, seed + 61u) + 0.12f * Noise(u / 7.f, v / 7.f, seed + 63u);
    const float bank = 2.3f * Smooth01((step - 0.06f) / 0.30f) * Smooth01((Noise(u / 70.f, v / 70.f, seed + 67u) + 0.22f) / 0.2f);
    return hills + bank;
}

float Mountain(float u, float v) { return Smooth01((std::fabs(v - Axis(u)) - 92.f) / 125.f); }
// The rock face of the cliff: how far it runs along the front, where it stands and how wide its foot is. The middle stays
// sheer; to the sides it breaks into buttresses, recesses and broad ledges.
struct Face { float wide, front, reach; };
Face CliffFace(const Site& s, float u, float v, uint32_t seed)
{
    const float a = v - (Axis(s.u) + s.off), b = std::fabs(u - s.u), free = Smooth01((b - 3.f) / 9.f);
    const float edge = Noise(u / 6.f, v / 6.f, seed + 3u) * 1.2f;
    const float back = free * (5.5f * Noise(u / 12.f, 0.3f, seed + 101u) + 2.6f * (Joints(u / 6.5f, 0.5f, seed + 103u).id - 0.5f));
    const float width = 3.2f + free * Clamp(4.2f + 14.f * Noise(u / 15.f, 0.7f, seed + 105u), 0.f, 9.f);
    Face f;
    f.wide = 1.f - Smooth01((b - s.r + edge) / 42.f);
    f.front = a > 0.f || a + back > 0.f ? 1.f - Clamp((a + back) / width, 0.f, 1.f) : Smooth01((a + 95.f) / 65.f);
    f.reach = Smooth01((a + back + 5.f) / 4.f) * (1.f - Smooth01((a + back - width) / 3.f));
    return f;
}
// Share of bedded rock standing in steps, 0..1: the mountains and the cliff.
float Crags(float u, float v, const Place& p, uint32_t seed)
{
    float c = Smooth01((Mountain(u, v) - 0.05f) / 0.14f);
    for (int k = 0; k < kSiteCount; ++k)
        if (kSites[k].type == MapPoi::Cliff && p.site[k] < 90.f)
        {
            const Face f = CliffFace(kSites[k], u, v, seed);
            c = std::max(c, f.reach * Smooth01(f.wide / 0.25f));
        }
    return c;
}

float Elevation(float u, float v, const Place& p, uint32_t seed)
{
    float h = Floor(u) + 0.3f + 0.018f * std::min(p.stream, 90.f);
    h += Fbm(u / 45.f, v / 45.f, seed, 4) * 2.2f * Smooth01((p.stream - 6.f) / 30.f);
    // The first road stays drivable and the stream keeps its banks.
    float relief = Relief(u, v, seed) * Smooth01((p.road - 3.5f) / 13.f) * Smooth01((p.stream - 7.f) / 16.f);
    // Steep banks have thin soil: keep deposits under their overburden.
    for (int k = 0; k < kSiteCount; ++k)
        if (kSites[k].type == MapPoi::OreDeposit) relief *= Lerp(0.25f, 1.f, Smooth01((p.site[k] - kSites[k].r) / 12.f));
    h += relief;
    const float m = Mountain(u, v);
    if (m > 0.f)
    {
        const float ridge = 1.f - std::fabs(Fbm(u / 95.f, v / 95.f, seed + 7u, 5)) * 1.6f;
        h += m * (38.f + 42.f * ridge) + m * Fbm(u / 14.f, v / 14.f, seed + 11u, 4) * 4.f;
        const float c = Smooth01((m - 0.05f) / 0.14f);
        if (c > 0.f)
        {
            // Bigger and smaller steps; here and there a slope without them.
            const float whole = Lerp(0.1f, 1.f, Smooth01((Noise(u / 42.f, v / 42.f, seed + 107u) + 0.3f) / 0.45f));
            h = Ledges(u, v, h, 9.f, 19.f, 0.85f * c * whole, 0.55f, seed + 111u);
            h = Ledges(u, v, h, 3.1f, 6.f, 0.62f * c * Lerp(0.5f, 1.f, whole), 0.6f, seed + 121u);
        }
    }
    for (int k = 0; k < kSiteCount; ++k) if (IsArea(kSites[k])) h = AreaElevation(k, u, v, h, relief, p, seed);
    for (int k = 0; k < kSiteCount; ++k)
    {
        const Site& s = kSites[k];
        const float dist = p.site[k];
        if (s.type == MapPoi::Cliff)
        {
            // Plateau with a 13 m rock face towards the stream and gentle ramps behind and beside it.
            if (dist > 110.f) continue;
            const Face f = CliffFace(s, u, v, seed);
            const float top = Floor(s.u) + 15.f - 0.02f * (v - (Axis(s.u) + s.off)), foot = h;
            h = std::max(h, Lerp(h, top, f.front * f.wide));
            const float c = f.reach * Smooth01(f.wide / 0.25f);
            if (c > 0.f) h = std::max(foot - 0.15f, Ledges(u, v, Ledges(u, v, h, 4.3f, 7.f, 0.9f * c, 0.6f, seed + 131u), 1.4f, 2.6f, 0.5f * c, 0.7f, seed + 141u));
        }
        else if (s.type == MapPoi::Bog)
        {
            const float level = BogLevel(s);
            const float bed = level - 0.38f * (1.f - Smooth01((dist - s.r * 0.35f) / (s.r * 0.65f))) + 0.12f * Noise(u / 5.f, v / 5.f, seed + 5u);
            const float rim = level + 0.3f + 0.2f * Smooth01((dist - s.r) / 6.f);
            const float basin = Lerp(bed, rim, Smooth01((dist - s.r + 2.f) / 5.f));
            h = Lerp(basin, h, Smooth01((dist - s.r - 6.f) / 16.f));
        }
        else if (IsPad(s)) h = Lerp(Floor(s.u) + 1.6f, h, Smooth01((dist - s.r) / 16.f));
        else if (s.type == MapPoi::TrackSite) h = Lerp(Floor(s.u) + 1.7f + 0.02f * (u - s.u) + 0.4f * relief, h, Smooth01((dist - s.r) / 25.f));
    }
    // Fine relief, not on prepared ground.
    float prepared = p.road - 3.f;
    for (int k = 0; k < kSiteCount; ++k) if (IsPad(kSites[k])) prepared = std::min(prepared, p.site[k] - kSites[k].r - 1.f);
    h += Fbm(u / 3.5f, v / 3.5f, seed + 21u, 3) * 0.14f * Smooth01((p.stream - 5.f) / 6.f) * Smooth01(prepared / 4.f);
    const float bed = Floor(u) - 1.1f;
    return Lerp(bed, h, Smooth01((p.stream - 2.2f) / 5.5f));
}
// Would the earth of this cell stay if it were disturbed? The rule of Terrain::CollapseCell for undisturbed ground, for soaked
// soil and with something to spare.
bool EarthHolds(const Grid& g, const std::vector<float>& elev, int i)
{
    constexpr int kSteps[4] = {1, 3, 8, 16};
    constexpr float kStrength = 0.38f * 0.67f * 0.7f, kSoaked = 0.85f;
    const SoilTable& t = Soils();
    const Column& c = g.col[i];
    const int x = i % g.nx, y = i / g.nx;
    float thick = 0.f;
    int first = -1;
    for (int k = 0; k < kBankLayers; ++k)
    {
        if (c.bank[k] <= 0.f) continue;
        if (t.hard[c.bankSoil[k]]) break;
        if (first < 0) first = k;
        thick += c.bank[k];
    }
    if (first < 0) return true;
    const bool grainy = t.granular[c.bankSoil[first]];
    for (int r = 0; r < 4; ++r)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const int xx = x + dx * kSteps[r], yy = y + dy * kSteps[r];
                if ((!dx && !dy) || xx < 0 || yy < 0 || xx >= g.nx || yy >= g.ny) continue;
                const float dist = g.cell * kSteps[r] * (dx && dy ? 1.41421356f : 1.f), drop = elev[i] - elev[size_t(yy) * g.nx + xx];
                if (drop <= 0.1f * dist + 0.02f) continue;
                float cohesion = 0.f, tanPhi = 0.f, density = 0.f, sum = 0.f, left = grainy ? Clamp(drop, 0.02f, thick) : thick;
                for (int k = first; k < kBankLayers && left > 0.f; ++k)
                {
                    if (c.bank[k] <= 0.f) continue;
                    const float part = std::min(left, c.bank[k]);
                    const SoilFast& wet = t.Get(c.bankSoil[k], kSoaked);
                    const SoilFast& now = t.Get(c.bankSoil[k], g.moisture[i]);
                    cohesion += std::min(wet.cohesion, now.cohesion) * part;
                    tanPhi += std::min(wet.tanPhi, now.tanPhi) * part;
                    density += t.density[c.bankSoil[k]] * part;
                    left -= part;
                    sum += part;
                }
                cohesion /= sum;
                tanPhi /= sum;
                density /= sum;
                if (drop <= tanPhi * dist + 0.01f) continue;
                const float cosPhi = 1.f / std::sqrt(1.f + tanPhi * tanPhi), hyp = std::sqrt(dist * dist + drop * drop), sinB = drop / hyp, cosB = dist / hyp;
                const float critical = 4.f * kStrength * cohesion / (density * kGravity) * sinB * cosPhi / std::max(1e-4f, 1.f - cosPhi * (cosB + sinB * tanPhi));
                if (std::min(drop, thick) > critical) return false;
            }
    return true;
}
} // namespace

void GenerateGrid(const TerrainConfig& cfg, Grid& g, TerrainPool& pool)
{
    const int topsoil = static_cast<int>(ESoil::Topsoil), sand = static_cast<int>(ESoil::Sand), clay = static_cast<int>(ESoil::Clay),
              gravel = static_cast<int>(ESoil::Gravel), mud = static_cast<int>(ESoil::Mud);
    if (cfg.flat)
    {
        Column c;
        c.bank[0] = 0.4f; c.bankSoil[0] = static_cast<uint8_t>(topsoil);
        c.bank[1] = 5.6f; c.bankSoil[1] = static_cast<uint8_t>(clay);
        c.rock = -6.f;
        std::fill(g.col.begin(), g.col.end(), c);
        std::fill(g.h.begin(), g.h.end(), ColumnHeight(c, cfg.flatCompaction));
        std::fill(g.comp.begin(), g.comp.end(), cfg.flatCompaction);
        std::fill(g.moisture.begin(), g.moisture.end(), 0.28f);
        std::fill(g.grass.begin(), g.grass.end(), uint8_t(200));
        return;
    }
    const uint32_t seed = cfg.seed;
    const float S = 0.5f * float(g.nx - 1) * g.cell / 256.f;
    const float inv = 1.f / S;
    constexpr int kRows = 16;
    const int jobs = (g.ny + kRows - 1) / kRows;
    pool.For(jobs, 2, [&](int job)
    {
        for (int y = job * kRows; y < std::min((job + 1) * kRows, g.ny); ++y)
            for (int x = 0; x < g.nx; ++x)
            {
                const float u = (g.origin.x + x * g.cell) * inv, v = (g.origin.y + y * g.cell) * inv;
                g.h[size_t(y) * g.nx + x] = S * Elevation(u, v, Locate(u, v), seed);
            }
    });
    // Second pass: layers depend on the slope, so the heights must be complete. They are copied
    // because the column sum may differ in the last bit.
    const std::vector<float> elev = g.h;
    std::vector<uint8_t> craggy(elev.size(), 0);
    pool.For(jobs, 2, [&](int job)
    {
        for (int y = job * kRows; y < std::min((job + 1) * kRows, g.ny); ++y)
            for (int x = 0; x < g.nx; ++x)
            {
                const int i = y * g.nx + x;
                const float u = (g.origin.x + x * g.cell) * inv, v = (g.origin.y + y * g.cell) * inv;
                const Place p = Locate(u, v);
                const int xl = std::max(x - 2, 0), xr = std::min(x + 2, g.nx - 1), yu = std::max(y - 2, 0), yd = std::min(y + 2, g.ny - 1);
                const float gx = (elev[size_t(y) * g.nx + xr] - elev[size_t(y) * g.nx + xl]) / ((xr - xl) * g.cell);
                const float gy = (elev[size_t(yd) * g.nx + x] - elev[size_t(yu) * g.nx + x]) / ((yd - yu) * g.cell);
                const float crags = Crags(u, v, p, seed);
                craggy[i] = crags > 0.02f;
                // Earth holds on banks that are too steep for grass; on ledges a thin turf grows right up to the edge.
                float slope = std::sqrt(gx * gx + gy * gy), rise = 0.f;
                if (crags > 0.f)
                {
                    const float e = elev[i], l = elev[size_t(y) * g.nx + std::max(x - 1, 0)], r = elev[size_t(y) * g.nx + std::min(x + 1, g.nx - 1)],
                                t = elev[size_t(std::max(y - 1, 0)) * g.nx + x], b = elev[size_t(std::min(y + 1, g.ny - 1)) * g.nx + x];
                    slope = Lerp(slope, std::hypot(r - l, b - t) / (2.f * g.cell), crags);
                    // Broken stone gathers below the faces.
                    for (int dy = -8; dy <= 8; dy += 8)
                        for (int dx = -8; dx <= 8; dx += 8)
                            rise = std::max(rise, elev[size_t(std::min(std::max(y + dy, 0), g.ny - 1)) * g.nx + std::min(std::max(x + dx, 0), g.nx - 1)] - e);
                }
                const float cover = 1.f - Smooth01((slope - Lerp(0.45f, 0.6f, crags)) / 0.33f);
                const float under = std::max(cover, 0.55f * (1.f - Smooth01(crags / 0.4f))); // of the layers below the turf
                const float n1 = Fbm(u / 38.f, v / 38.f, seed + 31u, 3), n2 = Noise(u / 21.f, v / 21.f, seed + 37u);
                const float high = Smooth01((std::fabs(v - Axis(u)) - 110.f) / 90.f); // thin soil up the mountains

                Column c;
                float comp = 0.45f, grass = 0.f, water = 0.f;
                const auto layer = [&](int k, int soil, float t) { c.bank[k] = t > 0.02f ? t : 0.f; c.bankSoil[k] = static_cast<uint8_t>(soil); };
                const float thin = 1.f - 0.8f * crags; // on ledges
                layer(0, topsoil, (0.28f + 0.18f * n2) * cover * (1.f - 0.5f * std::max(high, crags)));
                const int sub = n1 > 0.12f ? sand : (n1 < -0.28f ? gravel : clay);
                layer(1, sub, (1.0f + 1.1f * n2) * under * std::min(thin, 1.f - 0.8f * high));
                layer(2, sub == clay ? (n2 > 0.f ? gravel : sand) : clay, (1.8f + 1.8f * n1) * under * std::min(thin, 1.f - 0.85f * high));
                grass = c.bank[0] > 0.f ? Clamp(0.75f + 0.9f * Fbm(u / 9.f, v / 9.f, seed + 41u, 2), 0.f, 1.f) * cover : 0.f;
                const float talus = crags * Smooth01((rise - 1.4f) / 1.2f) * cover;
                if (talus > 0.35f + 0.5f * Noise(u / 1.7f, v / 1.7f, seed + 151u) && c.bank[0] > 0.f)
                {
                    layer(0, gravel, 0.22f + 0.2f * talus);
                    comp = 0.42f; grass = 0.f;
                }
                float dry = 0.f;                                     // -1 parched .. 1 waterlogged
                {
                    // Water gathers in hollows and by the stream and the bog; knolls and steep banks in the sun dry out.
                    const float relief = Relief(u, v, seed);
                    const float sun = Clamp(-gx / std::max(slope, 0.05f), 0.f, 1.f);
                    dry = 0.34f * Smooth01((-relief - 0.2f) / 1.9f) + 0.42f * (1.f - Smooth01((p.stream - 6.f) / 15.f))
                        - 0.42f * Smooth01((relief - 0.4f) / 1.9f) - 0.3f * Smooth01((slope - 0.16f) / 0.3f) * (0.35f + 0.65f * sun);
                    for (int k = 0; k < kSiteCount; ++k)
                        if (kSites[k].type == MapPoi::Bog) dry += 0.45f * (1.f - Smooth01((p.site[k] - kSites[k].r) / 14.f));
                    dry = Clamp(dry, -0.6f, 0.58f);
                }
                bool puddles = false;
                for (int k = 0; k < kSiteCount; ++k)
                {
                    const Site& s = kSites[k];
                    if (!IsArea(s) || p.site[k] > s.r + kAreaReach) continue;
                    const float in = 1.f - Smooth01((AreaDistance(k, u, v, p, seed) - s.r + 4.f) / 9.f);
                    if (in <= 0.f) continue;
                    // The edge is a mosaic of patches, not a line.
                    const bool own = in + 0.55f * Noise(u / 2.9f, v / 2.9f, seed + 93u) > 0.5f;
                    const float tufts = Smooth01((Fbm(u / 4.f, v / 4.f, seed + 95u, 2) + 0.05f) / 0.35f);
                    float ground = 0.f;
                    if (s.type == MapPoi::WetGround)
                    {
                        // Soaked in and around the hollows, firm enough to drive on in between.
                        ground = Lerp(0.98f, 0.35f, Smooth01((elev[i] * inv - WetLevel(s)) / 0.14f));
                        if (own) { layer(0, clay, 1.7f); layer(1, sand, 0.5f); layer(2, clay, 2.f); comp = 0.5f; grass = 0.62f * tufts; puddles = in > 0.6f; }
                    }
                    else if (s.type == MapPoi::DryGround)
                    {
                        ground = -0.78f;
                        if (own) { layer(0, topsoil, 0.12f); layer(1, clay, 2.2f); layer(2, gravel, 1.f); comp = 0.66f; }
                        grass *= Lerp(1.f, 0.5f * tufts, in);
                    }
                    else if (s.type == MapPoi::SandGround)
                    {
                        ground = -0.5f;
                        if (own) { layer(0, sand, 3.6f); layer(1, clay, 1.2f); layer(2, gravel, 1.f); comp = 0.3f; grass = 0.f; }
                    }
                    else if (s.type == MapPoi::GravelPit)
                    {
                        ground = -0.3f;
                        if (own) { layer(0, gravel, 6.f); layer(1, sand, 1.f); layer(2, clay, 1.f); comp = 0.3f; grass = 0.f; }
                    }
                    else // stony: a thin skin of earth, pockets of stones, rock right below and here and there on top
                    {
                        ground = -0.25f;
                        if (own)
                        {
                            const float knob = Smooth01((Noise(u / 8.f, v / 8.f, seed + 89u) - 0.2f) / 0.16f), keep = 1.f - knob;
                            const float pocket = Noise(u / 2.4f, v / 2.4f, seed + 97u);
                            layer(0, topsoil, (0.10f + 0.1f * n2) * keep);
                            layer(1, pocket > -0.16f ? gravel : clay, (0.42f + 0.45f * std::max(0.f, pocket)) * keep);
                            layer(2, clay, 0.f);
                            g.stony[i] = 1;
                            comp = c.bank[1] > 0.f ? 0.56f : 1.f;
                            grass = c.bank[0] > 0.f ? 0.6f * tufts : 0.f;
                        }
                    }
                    dry = Lerp(dry, ground, in);
                }
                if (c.bank[0] + c.bank[1] + c.bank[2] <= 0.f) { comp = 1.f; grass = 0.f; }
                for (int k = 0; k < kSiteCount; ++k)
                {
                    const Site& s = kSites[k];
                    if (s.type == MapPoi::OreDeposit && p.site[k] < s.r)
                    {
                        // Lens over the bedrock, thickest in the middle, under 1-2 m of overburden.
                        const float q = p.site[k] / s.r;
                        const float keep = Lerp(0.55f, 1.f, Smooth01((q - 0.4f) / 0.6f));
                        c.bank[1] *= keep;
                        c.bank[2] *= keep;
                        layer(3, static_cast<int>(s.ore), (s.ore == ESoil::GoldOre ? 1.4f : 3.2f) * (1.f - q * q) * (1.f + 0.4f * n2));
                    }
                    else if (IsPad(s) && p.site[k] < s.r + 1.5f) { layer(0, gravel, 0.35f); comp = 0.92f; grass = 0.f; dry = 0.f; }
                    else if (s.type == MapPoi::TrackSite && p.site[k] < s.r) grass *= 0.35f;
                    else if (s.type == MapPoi::Bog && p.site[k] < s.r + 5.f)
                    {
                        layer(0, mud, 1.7f * (1.f - Smooth01((p.site[k] - s.r) / 5.f)));
                        layer(1, clay, 1.2f);
                        dry = c.bank[0] > 0.f ? 0.88f : 0.3f;
                        comp = 0.1f;
                        grass *= p.site[k] > s.r - 3.f ? 0.8f : 0.15f;
                        const float w = S * BogLevel(s) - elev[i];
                        if (p.site[k] < s.r + 1.f && w > 0.f) water = w;
                    }
                }
                if (p.road < 3.2f && comp < 0.9f) { layer(0, gravel, 0.16f + 0.05f * n2); comp = 0.85f; grass = 0.f; dry = 0.f; }
                if (p.road < 3.2f)
                    for (int k = 0; k + 1 < 5; ++k) // old wheel marks run along the road
                    {
                        const Site &a = kSites[kRoad[k]], &b = kSites[kRoad[k + 1]];
                        const float av = Axis(a.u) + a.off, bv = Axis(b.u) + b.off;
                        if (SegmentDistance(u, v, a.u, av, b.u, bv) <= p.road + 0.001f) g.dir[i] = MarkAngle(b.u - a.u, bv - av);
                    }
                if (p.stream < 6.f)
                {
                    layer(1, clay, std::max(c.bank[1], 0.8f)); // tight bed, or the stream would seep away
                    const float w = S * (Floor(u) - 1.1f + kStreamDepth) - elev[i];
                    if (p.stream < 4.5f) { layer(0, gravel, 0.35f); comp = 0.4f; grass = 0.f; }
                    if (w > 0.f) water = w;
                }
                if (puddles)
                    for (const Site& s : kSites)
                        if (s.type == MapPoi::WetGround && std::fabs(u - s.u) < s.r + 5.f && std::fabs(v - Axis(s.u) - s.off) < s.r + 5.f)
                            water = std::max(water, S * (WetLevel(s) - 0.02f) - elev[i]);
                if (water < 0.01f) water = 0.f;
                float sum = 0.f;
                for (float b : c.bank) sum += b;
                c.rock = elev[i] - sum;
                g.col[i] = c;
                g.comp[i] = comp;
                g.ground[i] = static_cast<int8_t>(dry * 127.f);
                g.moisture[i] = water > 0.f ? 1.f : RestMoisture(SurfaceSoil(c), g.ground[i]);
                g.grass[i] = static_cast<uint8_t>(grass * 255.f);
                g.water[i] = water;
                g.h[i] = ColumnHeight(c, comp);
            }
    });
    // Third pass: the crags keep only the earth that would stay there, or the first touch would bring the ledges down.
    pool.For(jobs, 2, [&](int job)
    {
        for (int i = job * kRows * g.nx; i < std::min((job + 1) * kRows, g.ny) * g.nx; ++i)
        {
            Column& c = g.col[i];
            if (!craggy[i] || c.bank[0] + c.bank[1] + c.bank[2] <= 0.f) continue;
            bool changed = false;
            for (int guard = 0; guard < 8 && !EarthHolds(g, elev, i); ++guard)
            {
                changed = true;
                int last = kBankLayers - 1, first = 0;
                while (last > 0 && c.bank[last] <= 0.f) --last;
                while (first < last && c.bank[first] <= 0.f) ++first;
                // The lower layers turn to rock first, then the turf grows thinner; loose grains do not hold at all.
                const bool grainy = Soils().granular[c.bankSoil[first]];
                if (grainy) c.bank[first] = 0.f;
                else if (last > first) c.bank[last] = 0.f;
                else c.bank[first] = c.bank[first] > 0.08f ? 0.5f * c.bank[first] : 0.f;
            }
            if (!changed) continue;
            const float sum = c.bank[0] + c.bank[1] + c.bank[2] + c.bank[3];
            c.rock = elev[i] - sum;
            if (sum <= 0.f) { g.comp[i] = 1.f; g.grass[i] = 0; }
            if (g.water[i] <= 0.f) g.moisture[i] = RestMoisture(SurfaceSoil(c), g.ground[i]);
            g.h[i] = ColumnHeight(c, g.comp[i]);
        }
    });
    // A puddle stands only as high as the lowest way out of it. The pad of the depot and the road cut the rim of the wet
    // ground beside them: filled to its level all the same, it ran out as a wave when a new game began.
    for (const Site& s : kSites)
    {
        if (s.type != MapPoi::WetGround) continue;
        const float cx = S * s.u, cy = S * (Axis(s.u) + s.off), reach = S * (s.r + 9.f);
        const int x0 = std::max(0, int((cx - reach - g.origin.x) / g.cell)), x1 = std::min(g.nx - 1, int((cx + reach - g.origin.x) / g.cell));
        const int y0 = std::max(0, int((cy - reach - g.origin.y) / g.cell)), y1 = std::min(g.ny - 1, int((cy + reach - g.origin.y) / g.cell));
        const int wide = x1 - x0 + 1, high = y1 - y0 + 1;
        if (wide < 3 || high < 3) continue;
        std::vector<float> spill(size_t(wide) * high, 1e9f); // from the edge inwards, lowest first
        using Way = std::pair<float, int>;
        std::priority_queue<Way, std::vector<Way>, std::greater<Way>> open;
        const auto reached = [&](int x, int y, float from)
        {
            const int k = y * wide + x;
            if (spill[k] < 1e9f) return;
            spill[k] = std::max(from, g.h[size_t(y0 + y) * g.nx + x0 + x]);
            open.push({spill[k], k});
        };
        for (int x = 0; x < wide; ++x) { reached(x, 0, -1e9f); reached(x, high - 1, -1e9f); }
        for (int y = 0; y < high; ++y) { reached(0, y, -1e9f); reached(wide - 1, y, -1e9f); }
        while (!open.empty())
        {
            const Way way = open.top();
            open.pop();
            const int x = way.second % wide, y = way.second / wide;
            if (x > 0) reached(x - 1, y, way.first);
            if (x < wide - 1) reached(x + 1, y, way.first);
            if (y > 0) reached(x, y - 1, way.first);
            if (y < high - 1) reached(x, y + 1, way.first);
        }
        for (int y = 0; y < high; ++y)
            for (int x = 0; x < wide; ++x)
            {
                const int i = (y0 + y) * g.nx + x0 + x;
                if (g.water[i] <= 0.f || Locate((g.origin.x + (x0 + x) * g.cell) * inv, (g.origin.y + (y0 + y) * g.cell) * inv).stream < 6.f) continue;
                const float w = std::min(g.water[i], spill[size_t(y) * wide + x] - g.h[i]);
                g.water[i] = w < 0.01f ? 0.f : w;
            }
    }
    // The stream enters at the +X border and leaves at -X.
    for (int y = 0; y < g.ny; ++y)
    {
        const int i = y * g.nx + g.nx - 1;
        if (g.water[i] > 0.f) g.springs.push_back({i, g.water[i]});
    }
}

void GetMapLayout(const TerrainConfig& cfg, const ITerrain& terrain, std::vector<MapPoi>& pois, std::vector<MapScatter>& scatter)
{
    pois.clear();
    scatter.clear();
    if (cfg.flat) return;
    const float half = 0.5f * float(terrain.CellsX() - 1) * terrain.CellSize();
    const float S = half / 256.f;
    for (const Site& s : kSites)
    {
        const float x = s.u * S, y = (Axis(s.u) + s.off) * S;
        pois.push_back({s.type, Vec3(x, y, terrain.HeightAt(x, y)), s.r * S, s.ore});
    }
    // One candidate per 5 m square, jittered: natural spacing without overlaps.
    constexpr float kSpacing = 5.f;
    const int n = static_cast<int>(2.f * half / kSpacing);
    const uint32_t seed = cfg.seed + 1000u;
    for (int cy = 0; cy < n; ++cy)
        for (int cx = 0; cx < n; ++cx)
        {
            const auto rnd = [&](uint32_t k) { return Hash01(uint32_t(cx), uint32_t(cy), seed + k); };
            const float x = -half + (cx + 0.15f + 0.7f * rnd(1)) * kSpacing, y = -half + (cy + 0.15f + 0.7f * rnd(2)) * kSpacing;
            const float u = x / S, v = y / S;
            if (std::fabs(u) > 252.f || std::fabs(v) > 252.f) continue;
            const Place p = Locate(u, v);
            if (p.stream < 6.5f || p.road < 7.f) continue;
            bool clear = true;
            float cliff = 1e9f;
            MapPoi::Type area = MapPoi::Depot; // none
            for (int k = 0; k < kSiteCount; ++k)
            {
                if (IsArea(kSites[k])) { if (p.site[k] < kSites[k].r + kAreaReach && AreaDistance(k, u, v, p, cfg.seed) < kSites[k].r) area = kSites[k].type; }
                else if (kSites[k].type == MapPoi::Cliff) cliff = p.site[k];
                else if (kSites[k].type != MapPoi::OreDeposit && p.site[k] < kSites[k].r + 4.f) clear = false;
            }
            if (!clear) continue;
            const TerrainSample s = terrain.Sample(x, y);
            const float across = std::fabs(v - Axis(u));
            const float wood = Fbm(u / 40.f, v / 40.f, seed + 9u, 3) + 0.35f * Smooth01((across - 60.f) / 60.f);
            const float pick = rnd(3);
            const bool soil = s.soil != ESoil::Bedrock && s.normal.z > 0.82f;
            const float crags = area == MapPoi::Depot ? Crags(u, v, p, cfg.seed) : 0.f;
            if (crags > 0.3f)
            {
                // Blocks that have fallen lie at the foot of the faces, small ones between big ones; bushes sit on the ledges.
                for (uint32_t q = 0; q < 4; ++q)
                {
                    const float ox = x + (rnd(30 + q) - 0.5f) * kSpacing, oy = y + (rnd(40 + q) - 0.5f) * kSpacing, a = rnd(60 + q);
                    const float h = terrain.HeightAt(ox, oy), size = 0.3f + 1.7f * a * a * a, seat = 0.45f + 0.45f * size; // room for the whole stone
                    float rise = 0.f, rough = 0.f;
                    for (int dy = -1; dy <= 1; ++dy)
                        for (int dx = -1; dx <= 1; ++dx)
                        {
                            rise = std::max(rise, terrain.HeightAt(ox + 2.4f * float(dx), oy + 2.4f * float(dy)) - h);
                            rough = std::max(rough, std::fabs(terrain.HeightAt(ox + seat * float(dx), oy + seat * float(dy)) - h));
                        }
                    MapScatter o;
                    o.pos = Vec3(ox, oy, h);
                    o.yaw = rnd(50 + q) * 2.f * kPi;
                    if (rise > 2.2f && rough < 0.5f && rnd(70 + q) < (cliff < 90.f ? 0.95f : 0.18f)) { o.type = MapScatter::Rock; o.scale = size; }
                    else if (rough < 0.4f && terrain.SoilAtDepth(ox, oy, 0.01f) != ESoil::Bedrock && rnd(80 + q) < (cliff < 90.f ? 0.30f : 0.07f)) { o.type = MapScatter::Bush; o.scale = 0.35f + 0.5f * a; }
                    else continue;
                    scatter.push_back(o);
                }
            }
            MapScatter m;
            m.pos = Vec3(x, y, s.height);
            m.yaw = rnd(4) * 2.f * kPi;
            if (area != MapPoi::Depot)
            {
                // Open working ground with its own plants and stones.
                const float bush = area == MapPoi::WetGround ? 0.10f : area == MapPoi::DryGround ? 0.07f : area == MapPoi::SandGround ? 0.03f : 0.02f;
                const float birch = area == MapPoi::WetGround ? 0.04f : 0.f;
                const float rock = area == MapPoi::StonyGround ? 0.5f : area == MapPoi::GravelPit ? 0.07f : area == MapPoi::DryGround ? 0.03f : 0.f;
                if (area == MapPoi::StonyGround)
                    for (uint32_t q = 0; q < 3; ++q) // many small ones between the big ones
                    {
                        if (rnd(20 + q) > 0.6f) continue;
                        MapScatter o;
                        const float ox = x + (rnd(30 + q) - 0.5f) * kSpacing, oy = y + (rnd(40 + q) - 0.5f) * kSpacing;
                        o.type = MapScatter::Rock;
                        o.pos = Vec3(ox, oy, terrain.HeightAt(ox, oy));
                        o.yaw = rnd(50 + q) * 2.f * kPi;
                        o.scale = 0.3f + 0.35f * rnd(60 + q);
                        scatter.push_back(o);
                    }
                if (s.waterDepth > 0.02f || pick > bush + birch + rock) continue;
                const float a = rnd(6);
                if (pick < bush) { m.type = MapScatter::Bush; m.scale = 0.5f + 0.6f * a; }
                else if (pick < bush + birch) { m.type = MapScatter::Birch; m.scale = 0.6f + 0.4f * a; }
                else { m.type = MapScatter::Rock; m.scale = area == MapPoi::StonyGround ? 0.5f + 1.9f * a * a : 0.3f + 0.6f * a * a; }
                scatter.push_back(m);
                continue;
            }
            if (soil && cliff > 22.f && pick < Clamp(0.05f + 1.1f * wood, 0.01f, 0.5f) * (1.f - 0.55f * crags))
            {
                const bool pine = rnd(5) < Clamp(0.25f + (across - 60.f) / 90.f, 0.15f, 0.95f);
                m.type = pine ? MapScatter::Pine : MapScatter::Birch;
                m.scale = 0.7f + 0.6f * rnd(6);
            }
            else if (soil && pick > 0.90f - 0.12f * Clamp(wood + 0.3f, 0.f, 1.f)) { m.type = MapScatter::Bush; m.scale = 0.6f + 0.8f * rnd(6); }
            else if (s.normal.z > 0.6f && rnd(7) < (soil ? 0.018f : 0.07f) + (cliff < 45.f && v > Axis(u) - 78.f ? 0.10f : 0.f))
            {
                const float a = rnd(6);
                m.type = MapScatter::Rock;
                m.scale = 0.35f + 1.5f * a * a * a;
            }
            else continue;
            scatter.push_back(m);
        }
}
} // namespace terra
