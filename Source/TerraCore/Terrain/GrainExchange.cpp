// Soil passing between the terrain columns and the grains. Runs on the calling thread, while no solve
// is running. Amounts are bank m3, as in the columns, so mass is exact whatever the packing.
#include "GrainSim.h"

#include <chrono>

namespace terra
{
namespace
{
double Now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
int CrewSize(int threads)
{
    if (threads > 0) return threads;
    const int hw = static_cast<int>(std::thread::hardware_concurrency());
    return std::max(1, std::min(hw / 2 - 2, 10)); // the game and the renderer need theirs
}
}

GrainSim::GrainSim(Terrain& terrain, int cap, int threads) : t(terrain), crew(CrewSize(threads)), capacity(cap)
{
    cell = t.g.cell;
    t.grains = this;
}

std::unique_ptr<GrainField> CreateGrainField(ITerrain& terrain, int capacity, int threads)
{
    if (capacity <= 0)
    {
        const float n = static_cast<float>(CrewSize(threads));
        capacity = static_cast<int>(2600.f * n / (1.f + 0.07f * n));
    }
    return std::make_unique<GrainSim>(static_cast<Terrain&>(terrain), capacity, threads);
}

// Radius (m) of one grain of soil with these grain shares, by two random numbers in 0..1: lumps or crumbs, and the size in the class.
static float GrainRadius(const GrainMix& mix, float lump, float size)
{
    return lump < mix.clods + mix.lumps ? Lerp(kGrainLump, kGrainMax, size) : Lerp(kGrainMin, kGrainFine, size);
}

// Mean volume of a grain that GrainRadius gives.
static float MeanBall(const GrainMix& mix)
{
    const auto cube = [](float a, float b) { return 0.25f * (a + b) * (a * a + b * b); };
    return 4.f / 3.f * kPi * Lerp(cube(kGrainMin, kGrainFine), cube(kGrainLump, kGrainMax), mix.clods + mix.lumps);
}

GrainSim::Grip GrainSim::GripOf(int soil, float moist) const
{
    const SoilFast& f = Soils().Get(soil, moist);
    const float loose = Soils().density[soil] / Soils().swell[soil];
    // Broken soil keeps about 1/400 of its strength between the grains. As an acceleration of a grain of
    // mean size: c pi r^2 / m = 3 c / (4 rho r).
    const float stick = std::max(0.f, f.cohesion * 0.0025f - 10.f) * 0.75f / (loose * 0.035f);
    // The angle of repose in the table already holds what cohesion adds to it: that part is
    // taken off the friction (twice, since a grain is held by more than one neighbour).
    return {std::max(0.5f * f.tanRepose, f.tanRepose - 2.f * stick / kGravity), std::min(stick, 60.f)};
}

double GrainSim::Mass() const
{
    double m = 0.0;
    for (const Body& b : body) m += double(b.eq) * Soils().density[b.soil];
    for (int s = 0; s < kSoilCount; ++s) m += rest[s].eq * Soils().density[s];
    for (const Stream& k : streams) for (int s = 0; s < kSoilCount; ++s) m += double(k.mix.eq[s]) * Soils().density[s];
    return m;
}

void GrainSim::AddGrain(const Vec3& p, const Vec3& v, float radius, float eq, int soil, float moist)
{
    node.push_back({{p.x, p.y, p.z, radius}, {p.x, p.y, p.z, 1.f / (radius * radius * radius)}});
    body.push_back({v, eq, p, 0.f, moist, ++nextId, static_cast<uint8_t>(soil), 0, 0, 0, 0, {}});
    grip.push_back(GripOf(soil, moist));
    ++stats.spawned;
}

void GrainSim::PutBack(const Vec3& p, int soil, float eq, float moist)
{
    // Shared by the four columns around it, so the surface rises smoothly.
    const float fx = Clamp((p.x - t.g.origin.x) / cell, 0.f, float(t.g.nx - 1) - 0.001f), fy = Clamp((p.y - t.g.origin.y) / cell, 0.f, float(t.g.ny - 1) - 0.001f);
    const int x = static_cast<int>(fx), y = static_cast<int>(fy), i = y * t.g.nx + x;
    const float u = fx - x, v = fy - y, depth = eq / (cell * cell);
    const int at[4] = {i, i + 1, i + t.g.nx, i + t.g.nx + 1};
    const float w[4] = {(1.f - u) * (1.f - v), u * (1.f - v), (1.f - u) * v, u * v};
    for (int k = 0; k < 4; ++k)
        if (w[k] > 0.f) { t.AddLooseOne(at[k], soil, depth * w[k], moist); t.Refresh(at[k]); }
}

void GrainSim::Spawn(int soil, float eq, float moist, const Vec3& lo, const Vec3& hi, const Vec3& vel, const std::vector<GrainTool>* tools, float size, bool within)
{
    const GrainMix mix = GetGrainMix(static_cast<ESoil>(soil), moist);
    const float swell = Soils().swell[soil];
    // Fewer and bigger grains when the budget runs short.
    const float crowd = 1.f + 0.45f * Smooth01((float(node.size()) / capacity - 0.5f) / 0.5f);
    Rest& r = rest[soil];
    r.eq += eq;
    r.pos = (lo + hi) * 0.5f;
    r.moisture = moist;
    r.last = time;
    const size_t first = node.size();
    while (int(node.size()) < capacity)
    {
        // Drawn once and kept until enough soil has come for it, or thin bites would only give crumbs.
        if (r.next <= 0.f) { const float a = Random(); r.next = GrainRadius(mix, a, Random()); }
        const float radius = std::min(size > 1.f ? kGrainBig : kGrainMax, std::max(size, crowd) * r.next);
        const float need = Ball(radius) / (kGrainPack * swell);
        if (r.eq < need) break;
        r.eq -= need;
        r.next = 0.f;
        // Of a few random places the one furthest from the grains just made.
        // Loosened soil: the whole grain lies where the soil was, or the surface would jump up by its radius.
        const float inset = within ? std::min(radius, 0.5f * (hi.z - lo.z)) : 0.f;
        Vec3 best;
        float far = -1.f;
        for (int c = 0; c < 6 && far < 4.f * radius * radius; ++c)
        {
            Vec3 p(Lerp(lo.x, hi.x, Random()), Lerp(lo.y, hi.y, Random()), Lerp(lo.z + inset, hi.z - inset, Random()));
            for (int k = 0; tools && k < int(tools->size()); ++k)
            {
                // Soil starts on the working side of a plate, never inside or behind it.
                const GrainTool& g = (*tools)[k];
                if (LengthSq(g.inner) < 0.5f) continue;
                Vec3 l = g.curr.ToLocal(p);
                const float depth = Dot(l, g.inner), half = std::fabs(g.inner.x) * g.half.x + std::fabs(g.inner.y) * g.half.y + std::fabs(g.inner.z) * g.half.z;
                const Vec3 rim(g.half.x + 0.13f, g.half.y + 0.13f, g.half.z + 0.13f);
                if (std::fabs(l.x) > rim.x || std::fabs(l.y) > rim.y || std::fabs(l.z) > rim.z || depth > half + radius) continue;
                l += g.inner * (half + radius + 0.12f * Random() - depth);
                p = g.curr.ToWorld(l);
            }
            float near = 1e9f;
            for (size_t k = first; k < node.size(); ++k) near = std::min(near, Sq(node[k].p.x - p.x) + Sq(node[k].p.y - p.y) + Sq(node[k].p.z - p.z));
            if (near > far) { far = near; best = p; }
        }
        AddGrain(best, vel + Vec3(Random() - 0.5f, Random() - 0.5f, Random() - 0.5f) * 0.1f, radius, need, soil, moist);
    }
    if (int(node.size()) >= capacity && r.eq > 0.0) Lay(soil);
}

void GrainSim::Lay(int soil)
{
    // Soil that finds no grain becomes ground at once and lies down thin: it must never wait and come out as a tower.
    Rest& r = rest[soil];
    Mix m;
    m.Add(soil, static_cast<float>(r.eq));
    t.SpreadThin(r.pos, m, r.moisture);
    r.eq = 0.0;
}

void GrainSim::Pour(const Vec3& p, float radius, const Vec3& vel, const SoilLoad& load)
{
    Finish();
    for (int s = 0; s < kSoilCount; ++s)
        if (load.volume[s] > 0.f) Spawn(s, load.volume[s] / Soils().swell[s], load.moisture, p - Vec3(radius, radius, radius), p + Vec3(radius, radius, radius), vel, nullptr);
}

void GrainSim::Carve(const std::vector<GrainTool>& tools)
{
    // The ground cannot hold a tool: in every column that a cutting part went through, the soil above
    // the lowest point of that part comes loose where it is.
    if (tools.empty()) return;
    Grid& g = t.g;
    std::vector<int> hit;
    if (low.size() != g.h.size()) low.assign(g.h.size(), 1e9f);
    Vec3 vel;
    int cutters = 0;
    for (const GrainTool& k : tools)
    {
        if (!k.cuts) continue;
        ++cutters;
        vel += (k.curr.pos - k.prev.pos) / step;
        const int nx = 1 + static_cast<int>(2.f * k.half.x / 0.11f), ny = 1 + static_cast<int>(2.f * k.half.y / 0.11f), nz = 1 + static_cast<int>(2.f * k.half.z / 0.11f);
        const int along = 1 + static_cast<int>(Length(k.curr.pos - k.prev.pos) / 0.1f);
        for (int s = 1; s <= along; ++s)
        {
            const Vec3 back = (k.prev.pos - k.curr.pos) * (1.f - float(s) / along);
            for (int a = 0; a <= nx; ++a)
                for (int b = 0; b <= ny; ++b)
                    for (int c = 0; c <= nz; ++c)
                    {
                        const Vec3 l((2.f * a / nx - 1.f) * k.half.x, (2.f * b / ny - 1.f) * k.half.y, (2.f * c / nz - 1.f) * k.half.z);
                        const Vec3 w = k.curr.ToWorld(l) + back;
                        const int i = t.CellAt(w.x, w.y);
                        if (w.z >= g.h[i] - 0.004f || w.z >= low[i]) continue;
                        if (low[i] > 1e8f) hit.push_back(i);
                        low[i] = w.z;
                    }
        }
    }
    if (cutters) vel = vel / float(cutters);
    const float area = cell * cell, rate = Clamp(0.12f + 2.f * Length(vel) * step / cell, 0.f, 1.f);
    for (int i : hit)
    {
        // A cell comes loose while the tool crosses it, not all at once.
        const float from = g.h[i], deep = from - low[i], to = deep < 0.015f ? low[i] : from - deep * rate;
        low[i] = 1e9f;
        if (!t.blocked[i]) { t.blocked[i] = 1; t.blockedCells.push_back(i); }
        if (int(node.size()) >= capacity) continue; // the tool passes through: checked by the caller's stats
        Mix m;
        bool rock = false;
        const float moist = g.moisture[i];
        if (t.TakeTop(i, from - to, false, m, rock) <= 0.f) continue;
        t.Refresh(i);
        t.WakeFar(i);
        const float x = g.origin.x + float(i % g.nx) * cell, y = g.origin.y + float(i / g.nx) * cell, half = 0.5f * cell;
        for (int s = 0; s < kSoilCount; ++s)
            if (m.eq[s] > 0.f) Spawn(s, m.eq[s] * area, moist, Vec3(x - half, y - half, to + 0.02f), Vec3(x + half, y + half, std::max(from, to + 0.12f)), vel * 0.8f, &tools, 1.f, true);
    }
}

constexpr float kPacked = 0.6f; // compaction that the weight of a heap can give
constexpr float kLong = 8.f; // s of rest after which a grain goes on its own

void GrainSim::MergeHeaps(float wait)
{
    // A heap that lies still becomes ground in one step and keeps its shape. Layer by layer the upper grains
    // would slide off the smooth ground that rises below them. Heaps are told apart on a coarse map.
    constexpr float kSpot = 0.5f;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const Node& n : node) { x0 = std::min(x0, n.p.x); y0 = std::min(y0, n.p.y); x1 = std::max(x1, n.p.x); y1 = std::max(y1, n.p.y); }
    if (node.empty() || (x1 - x0) * (y1 - y0) > kSpot * kSpot * 1.2e6f) return;
    const int nx = static_cast<int>((x1 - x0) / kSpot) + 3, ny = static_cast<int>((y1 - y0) / kSpot) + 3;
    const auto spotOf = [&](float x, float y) { return (static_cast<int>((y - y0) / kSpot) + 1) * nx + static_cast<int>((x - x0) / kSpot) + 1; };
    spots.assign(size_t(nx) * ny, Spot());
    const auto calm = [&](const Body& b) { return b.asleep && b.still > wait; };
    // Grains deep inside tremble under the weight; only what can be seen counts.
    const auto slow = [&](size_t i) { return LengthSq(body[i].vel) < Sq(0.05f) || node[i].p.z < t.HeightAt(node[i].p.x, node[i].p.y) + HeapAt(node[i].p.x, node[i].p.y) - 0.15f; };
    for (size_t i = 0; i < node.size(); ++i) { Spot& s = spots[spotOf(node[i].p.x, node[i].p.y)]; ++s.grains; s.top = std::max(s.top, node[i].p.z); if (!calm(body[i])) ++s.busy; if (!slow(i)) ++s.fast; }
    const auto mark = [&](float cx, float cy, float rx, float ry, float bottom, bool Spot::* what)
    {
        const int a0 = std::max(1, static_cast<int>((cx - rx - x0) / kSpot) + 1), a1 = std::min(nx - 2, static_cast<int>((cx + rx - x0) / kSpot) + 1);
        const int b0 = std::max(1, static_cast<int>((cy - ry - y0) / kSpot) + 1), b1 = std::min(ny - 2, static_cast<int>((cy + ry - y0) / kSpot) + 1);
        for (int b = b0; b <= b1; ++b) for (int a = a0; a <= a1; ++a) if (bottom < spots[size_t(b) * nx + a].top) spots[size_t(b) * nx + a].*what = true;
    };
    for (const Landing& k : landings) mark(k.pos.x, k.pos.y, k.reach, k.reach, -1e8f, &Spot::growing);
    for (const GrainTool& k : pending)
    {
        const Vec3 ex = k.curr.rot.Rotate(Vec3(k.half.x, 0, 0)), ey = k.curr.rot.Rotate(Vec3(0, k.half.y, 0)), ez = k.curr.rot.Rotate(Vec3(0, 0, k.half.z));
        const bool rests = LengthSq(k.curr.pos - k.prev.pos) < Sq(0.002f) && LengthSq(k.curr.rot.Rotate(Vec3(1, 1, 0)) - k.prev.rot.Rotate(Vec3(1, 1, 0))) < Sq(0.002f);
        // Soil this close to a tool is kept awake by it.
        mark(k.curr.pos.x, k.curr.pos.y, std::fabs(ex.x) + std::fabs(ey.x) + std::fabs(ez.x) + 0.65f, std::fabs(ex.y) + std::fabs(ey.y) + std::fabs(ez.y) + 0.65f,
             k.curr.pos.z - std::fabs(ex.z) - std::fabs(ey.z) - std::fabs(ez.z) - 0.65f, rests ? &Spot::still : &Spot::tool);
    }
    // A machine that stands with its blade in a heap and pushes hardly moves, but the soil before it is still being worked.
    if (!works.empty())
        for (int k = 0; k < nx * ny; ++k)
            if (spots[k].grains && Worked(x0 + (k % nx - 0.5f) * kSpot, y0 + (k / nx - 0.5f) * kSpot)) spots[k].tool = true;
    int heaps = 0, going = 0;
    // What touches a tool or has a plate below it, in a bucket or a bed, stays loose.
    const auto kept = [&](const Point& p)
    {
        for (const GrainTool& k : pending)
        {
            const Vec3 l = k.curr.ToLocal(Vec3(p.x, p.y, p.z));
            if (std::fabs(l.x) < k.half.x + 0.15f && std::fabs(l.y) < k.half.y + 0.15f && std::fabs(l.z) < k.half.z + 0.15f) return true;
            const Vec3 ex = k.curr.rot.Rotate(Vec3(k.half.x, 0, 0)), ey = k.curr.rot.Rotate(Vec3(0, k.half.y, 0)), ez = k.curr.rot.Rotate(Vec3(0, 0, k.half.z));
            if (p.z > k.curr.pos.z && std::fabs(p.x - k.curr.pos.x) < std::fabs(ex.x) + std::fabs(ey.x) + std::fabs(ez.x) + 0.1f &&
                std::fabs(p.y - k.curr.pos.y) < std::fabs(ex.y) + std::fabs(ey.y) + std::fabs(ez.y) + 0.1f) return true;
        }
        return false;
    };
    for (int k = 0; k < nx * ny; ++k)
    {
        if (!spots[k].grains || spots[k].heap) continue;
        ++heaps;
        flood.assign(1, k);
        spots[k].heap = heaps;
        int all = 0, busy = 0, fast = 0;
        bool growing = false, worked = false;
        for (size_t q = 0; q < flood.size(); ++q)
        {
            const Spot& s = spots[flood[q]];
            all += s.grains; growing = growing || s.growing; worked = worked || s.tool;
            if (!s.tool && !s.still) { busy += s.busy; fast += s.fast; }
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx)
                {
                    Spot& o = spots[flood[q] + dy * nx + dx];
                    if (o.grains && !o.heap) { o.heap = heaps; flood.push_back(flood[q] + dy * nx + dx); }
                }
        }
        // What a blade leaves behind lies still though it is joined to the soil that is still pushed: judged place by place.
        // Waiting for all of it would keep a whole windrow loose, until there are no grains left for the blade itself.
        const auto rests = [&](int q)
        {
            if (spots[q].tool || spots[q].growing || spots[q].fast) return false;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) if (spots[q + dy * nx + dx].tool) return false;
            return true;
        };
        if (worked) flood.erase(std::remove_if(flood.begin(), flood.end(), [&](int q) { return !rests(q); }), flood.end());
        else if (growing || (busy * 16 > all && fast * 200 > all)) continue; // deep in a large heap many grains creep for ever
        if (flood.empty()) continue;

        going += all;
        int ax = nx, ay = ny, bx = 0, by = 0;
        for (int q : flood)
        {
            spots[q].go = !spots[q].tool;
            ax = std::min(ax, q % nx); bx = std::max(bx, q % nx); ay = std::min(ay, q / nx); by = std::max(by, q / nx);
        }
        if (!worked) t.fresh.push_back({x0 + (ax - 3) * kSpot, y0 + (ay - 3) * kSpot, x0 + (bx + 2) * kSpot, y0 + (by + 2) * kSpot, t.time + 2.0});
    }
    if (!going) return;
    // Summed per column first: one change of the terrain for each, however many grains lie on it.
    const Grid& g = t.g;
    // Grains may lie beyond the border: the outermost cells take them, so there are always two in each direction.
    const int cx0 = std::min(g.nx - 2, std::max(0, static_cast<int>((x0 - g.origin.x) / cell))), cy0 = std::min(g.ny - 2, std::max(0, static_cast<int>((y0 - g.origin.y) / cell)));
    const int cnx = std::max(cx0 + 1, std::min(g.nx - 1, static_cast<int>((x1 - g.origin.x) / cell) + 1)) - cx0 + 1, cny = std::max(cy0 + 1, std::min(g.ny - 1, static_cast<int>((y1 - g.origin.y) / cell) + 1)) - cy0 + 1;
    piles.assign(size_t(cnx) * cny, -1);
    crest.assign(size_t(cnx) * cny, -1e9f);
    sums.clear();
    // A blade squeezes its heap: such grains hold more soil than fits below the surface that is seen of them. A column
    // takes only what does fit; the rest stays loose on top and runs off, instead of the ground jumping up.
    fits.assign(size_t(cnx) * cny, 0.f);
    const auto depthOf = [&](const Body& b) { return b.eq * Lerp(Soils().swell[b.soil], Soils().shrink[b.soil], kPacked) / (cell * cell); };
    const auto columnOf = [&](const Point& p) { return static_cast<int>(Clamp((p.y - g.origin.y) / cell - cy0 + 0.5f, 0.f, float(cny - 1))) * cnx + static_cast<int>(Clamp((p.x - g.origin.x) / cell - cx0 + 0.5f, 0.f, float(cnx - 1))); };
    const auto goes = [&](size_t i) { const Spot& spot = spots[spotOf(node[i].p.x, node[i].p.y)]; return spot.go && (calm(body[i]) || slow(i)) && !(spot.still && kept(node[i].p)); };
    for (size_t i = 0; i < node.size(); ++i)
        if (goes(i))
        {
            const int k = columnOf(node[i].p);
            crest[k] = std::max(crest[k], node[i].p.z + 0.5f * node[i].p.r);
        }
    for (int y = 0; y < cny; ++y)
        for (int x = 0; x < cnx; ++x)
        {
            if (crest[size_t(y) * cnx + x] < -1e8f) continue;
            // Nor may it rise into a machine: its tracks would be thrown up. What lies there waits for Press.
            const float top = std::min(crest[size_t(y) * cnx + x], Under(g.origin.x + (cx0 + x) * cell, g.origin.y + (cy0 + y) * cell));
            fits[size_t(y) * cnx + x] = top - g.h[size_t(cy0 + y) * g.nx + cx0 + x];
        }
    crest.assign(size_t(cnx) * cny, -1e9f);
    size_t keep = 0;
    for (size_t i = 0; i < node.size(); ++i)
    {
        const Body& b = body[i];
        // The lower ones come first (Sort). Drawn by lot instead, a column could take half as much again as fits.
        float* left = goes(i) ? &fits[columnOf(node[i].p)] : nullptr;
        if (left && *left >= 0.5f * depthOf(b))
        {
            *left -= depthOf(b);
            const float fx = Clamp((node[i].p.x - g.origin.x) / cell - cx0, 0.f, float(cnx - 1) - 0.001f), fy = Clamp((node[i].p.y - g.origin.y) / cell - cy0, 0.f, float(cny - 1) - 0.001f);
            const int x = static_cast<int>(fx), y = static_cast<int>(fy);
            const float u = fx - x, v = fy - y, w[4] = {(1.f - u) * (1.f - v), u * (1.f - v), (1.f - u) * v, u * v};
            for (int k = 0; k < 4; ++k)
            {
                int& head = piles[size_t(y + k / 2) * cnx + x + k % 2];
                if (w[k] > 0.3f)
                {
                    float& high = crest[size_t(y + k / 2) * cnx + x + k % 2];
                    high = std::max(high, node[i].p.z + 0.5f * node[i].p.r);
                }
                int at = head;
                while (at >= 0 && sums[at].soil != b.soil) at = sums[at].next;
                if (at < 0) { at = static_cast<int>(sums.size()); sums.push_back({b.soil, head, 0.f, 0.f}); head = at; }
                sums[at].eq += b.eq * w[k];
                sums[at].wet += b.eq * w[k] * b.moisture;
            }
            ++stats.merged;
            continue;
        }
        if (keep != i) { node[keep] = node[i]; body[keep] = body[i]; grip[keep] = grip[i]; }
        ++keep;
    }
    node.resize(keep); body.resize(keep); grip.resize(keep);
    for (int y = 0; y < cny; ++y)
        for (int x = 0; x < cnx; ++x)
        {
            const int head = piles[size_t(y) * cnx + x], i = (cy0 + y) * g.nx + cx0 + x;
            for (int at = head; at >= 0; at = sums[at].next)
                if (sums[at].eq > 0.f) t.AddLooseOne(i, sums[at].soil, sums[at].eq / (cell * cell), sums[at].wet / sums[at].eq);
            if (head < 0) continue;
            t.Refresh(i);
            // The weight of the heap has packed its grains: the ground must not stand higher than what was seen of them.
            float sum = 0.f;
            int count = 0;
            for (int yy = std::max(0, y - 1); yy <= std::min(cny - 1, y + 1); ++yy)
                for (int xx = std::max(0, x - 1); xx <= std::min(cnx - 1, x + 1); ++xx)
                    if (const float high = crest[size_t(yy) * cnx + xx]; high > -1e8f) { sum += high; ++count; }
            const Column& c = t.g.col[i];
            const float most = LooseHeight(c, 0.f), least = LooseHeight(c, 1.f), want = sum / count - BankTop(c);
            if (t.g.h[i] - BankTop(c) <= want || most - least < 1e-4f) continue;
            // Poured mud is not firm because it lies in a heap: it would keep its waves instead of running flat.
            const float packed = LooseSoil(c) == int(ESoil::Mud) ? 0.2f : kPacked;
            t.g.comp[i] = std::max(t.g.comp[i], std::min(packed, (most - want) / (most - least)));
            t.Refresh(i);
        }
}

void GrainSim::Fuse()
{
    // Small grains taken up at the start of a push would ride in the heap for ever and use up the budget. Two that
    // touch, of one soil and out of sight, become one: mass, momentum and volume are kept.
    const int want = capacity * 7 / 20, over = int(node.size()) - want;
    if (over <= 0 || pairs.empty()) return;
    constexpr int kFused = 480; // in a step
    constexpr float kHidden = 0.12f; // m below the surface of the heap
    int left = std::min(kFused, over / 8 + 1);
    const int n = static_cast<int>(node.size());
    bool any = false;
    const size_t lists = std::min(pairs.size(), tiles.size());
    for (size_t k = 0; k < lists && left > 0; ++k)
    {
        // Evenly from all tiles, starting somewhere else each time.
        const std::vector<Pair>& list = pairs[(k + tick) % lists];
        int here = 1 + left / static_cast<int>(lists - k);
        for (size_t c = tick % 5; c < list.size() && here > 0 && left > 0; c += 5)
        {
            const int a = list[c].a, b = list[c].b;
            if (a >= n || b >= n || a == b) continue;
            Point &p = node[a].p, &q = node[b].p;
            Body &u = body[a], &v = body[b];
            if (u.soil != v.soil || u.eq <= 0.f || v.eq <= 0.f || u.asleep || v.asleep) continue;
            const float r = std::cbrt(p.r * p.r * p.r + q.r * q.r * q.r);
            if (r > kGrainBig || Sq(p.x - q.x) + Sq(p.y - q.y) + Sq(p.z - q.z) > Sq(p.r + q.r)) continue;
            const float share = v.eq / (u.eq + v.eq);
            const Vec3 at(Lerp(p.x, q.x, share), Lerp(p.y, q.y, share), Lerp(p.z, q.z, share));
            if (at.z + r > t.HeightAt(at.x, at.y) + HeapAt(at.x, at.y) - kHidden) continue;
            u.vel = u.vel + (v.vel - u.vel) * share;
            u.moisture = Lerp(u.moisture, v.moisture, share);
            u.eq += v.eq;
            u.anchor = at;
            u.still = 0.f;
            node[a] = {{at.x, at.y, at.z, r}, {at.x, at.y, at.z, 1.f / (r * r * r)}};
            grip[a] = GripOf(u.soil, u.moisture);
            v.eq = 0.f;
            any = true;
            --here;
            --left;
        }
    }
    if (!any) return;
    size_t keep = 0;
    for (size_t i = 0; i < node.size(); ++i)
    {
        if (body[i].eq <= 0.f) continue;
        if (keep != i) { node[keep] = node[i]; body[keep] = body[i]; grip[keep] = grip[i]; }
        ++keep;
    }
    node.resize(keep); body.resize(keep); grip.resize(keep);
}

void GrainSim::Merge()
{
    // Layer by layer only where a heap never comes to rest as a whole, or when the grains run short.
    const float full = float(node.size()) / capacity, wait = full < 0.7f ? kLong : Lerp(0.8f, 0.4f, Smooth01((full - 0.7f) / 0.2f));
    carried = 0.0;
    double loose[kSoilCount] = {}, wet[kSoilCount] = {};
    for (const Body& b : body) { loose[b.soil] += b.eq; wet[b.soil] += double(b.eq) * b.moisture; }
    for (int s = 0; s < kSoilCount; ++s)
        if (loose[s] > 0.0) carried += loose[s] * Soils().swell[s] * kGrainPack / MeanBall(GetGrainMix(static_cast<ESoil>(s), static_cast<float>(wet[s] / loose[s])));
    size_t keep = 0;
    // A heap that still grows stays loose: on layers that are smooth ground already the next ones slide off and
    // the heap gets no point. Not when the grains run short.
    for (size_t k = 0; k < landings.size();)
        if (landings[k].until < time) { landings[k] = landings.back(); landings.pop_back(); } else ++k;
    works.erase(std::remove_if(works.begin(), works.end(), [&](const Work& w) { return w.until < time; }), works.end());
    if (merging && ++rounds % 12 == 0) MergeHeaps(0.8f);
    int budget = 200 + int(node.size()) / 20; // spread over some frames, bottom layers first as they qualify
    for (size_t i = 0; i < node.size(); ++i)
    {
        const Body& b = body[i];
        bool go = merging && budget > 0 && b.asleep && b.low && b.still > wait && (works.empty() || !Worked(node[i].p.x, node[i].p.y));
        for (size_t k = 0; k < landings.size() && go && full <= 0.85f; ++k)
            go = Sq(node[i].p.x - landings[k].pos.x) + Sq(node[i].p.y - landings[k].pos.y) > Sq(landings[k].reach);
        for (size_t k = 0; k < pending.size() && go; ++k)
        {
            // What lies against a tool or in it stays loose.
            const GrainTool& g = pending[k];
            const Vec3 l = g.curr.ToLocal(Vec3(node[i].p.x, node[i].p.y, node[i].p.z));
            go = std::fabs(l.x) > g.half.x + 0.15f || std::fabs(l.y) > g.half.y + 0.15f || std::fabs(l.z) > g.half.z + 0.15f;
        }
        // Grains that a blade has squeezed into each other hold more soil than fits below them. The ground rises to
        // where the grain lies and no further; the next one waits until it has been lifted.
        go = go && t.HeightAt(node[i].p.x, node[i].p.y) < std::min(node[i].p.z + 0.5f * node[i].p.r, Under(node[i].p.x, node[i].p.y));
        // Nor do several of them lift one column in the same step: the others follow one by one.
        go = go && t.Raised(t.CellAt(node[i].p.x, node[i].p.y)) + 0.5f * b.eq / (cell * cell) < 0.08f;
        if (go)
        {
            PutBack(Vec3(node[i].p.x, node[i].p.y, node[i].p.z), b.soil, b.eq, b.moisture);
            --budget;
            ++stats.merged;
            continue;
        }
        if (keep != i) { node[keep] = node[i]; body[keep] = body[i]; grip[keep] = grip[i]; }
        ++keep;
    }
    node.resize(keep); body.resize(keep); grip.resize(keep);
    for (int s = 0; s < kSoilCount; ++s)
        if (rest[s].eq > 0.0 && time - rest[s].last > 1.0) Lay(s);
}

void GrainSim::PutDown()
{
    for (size_t i = 0; i < node.size(); ++i) PutBack(Vec3(node[i].p.x, node[i].p.y, node[i].p.z), body[i].soil, body[i].eq, body[i].moisture);
    for (const Stream& k : streams) t.Spread(k.pos, k.radius, k.mix, k.moisture);
    for (int s = 0; s < kSoilCount; ++s)
    {
        if (rest[s].eq <= 0.0) continue;
        Mix m;
        m.Add(s, static_cast<float>(rest[s].eq));
        t.SpreadThin(rest[s].pos, m, rest[s].moisture);
    }
}

void GrainSim::MergeAll()
{
    Finish();
    PutDown();
    node.clear(); body.clear(); grip.clear(); shown.clear();
    heapKnown = false;
    streams.clear();
    for (Rest& r : rest) r.eq = 0.0;
    stats.active = stats.asleep = 0;
}

void GrainSim::Window(float dt)
{
    // Heights around all grains, wide enough for what they can travel during the solve.
    Vec3 lo(1e9f, 1e9f, 0.f), hi(-1e9f, -1e9f, 0.f);
    for (size_t i = 0; i < node.size(); ++i)
    {
        const float r = 0.3f + Length(body[i].vel) * dt;
        lo.x = std::min(lo.x, node[i].p.x - r); lo.y = std::min(lo.y, node[i].p.y - r);
        hi.x = std::max(hi.x, node[i].p.x + r); hi.y = std::max(hi.y, node[i].p.y + r);
    }
    const Grid& g = t.g;
    gx0 = static_cast<int>(Clamp(std::floor((lo.x - g.origin.x) / cell), 0.f, float(g.nx - 3)));
    gy0 = static_cast<int>(Clamp(std::floor((lo.y - g.origin.y) / cell), 0.f, float(g.ny - 3)));
    gnx = static_cast<int>(Clamp(std::ceil((hi.x - g.origin.x) / cell), float(gx0 + 2), float(g.nx - 1))) - gx0 + 1;
    gny = static_cast<int>(Clamp(std::ceil((hi.y - g.origin.y) / cell), float(gy0 + 2), float(g.ny - 1))) - gy0 + 1;
    ground.resize(size_t(gnx) * gny);
    for (int y = 0; y < gny; ++y) std::copy_n(&g.h[size_t(gy0 + y) * g.nx + gx0], gnx, &ground[size_t(y) * gnx]);
    corner = Vec3(g.origin.x + gx0 * cell, g.origin.y + gy0 * cell, 0.f);
    const float tile = kGrainCell * kTileSide;
    const int nx = static_cast<int>(gnx * cell / tile) + 1, ny = static_cast<int>(gny * cell / tile) + 1;
    mapX = nx;
    mapY = ny;
    usedTiles.clear();
    tileMap.assign(size_t(nx) * ny, -1);
}

void GrainSim::Begin(float dt, const GrainTool* tools, int count)
{
    Finish();
    const double t0 = Now();
    dt = Clamp(dt, 0.f, 0.1f);
    time += dt;
    debt += dt;
    // At very high frame rates several frames share one step: the tool keeps where it started.
    if (debt > dt + 1e-6f && int(pending.size()) == count)
        for (int k = 0; k < count; ++k) { const Transform from = pending[k].prev; pending[k] = tools[k]; pending[k].prev = from; }
    else pending.assign(tools, tools + count);
    const int steps = static_cast<int>(debt / kGrainStep + 0.01f);
    if (steps < 1)
    {
        if (after) { solving = true; crew.Start(after); }
        return;
    }
    step = std::max(debt, 1e-4f);
    debt = std::max(0.f, debt - steps * kGrainStep);
    stats.spawned = stats.merged = 0;
    Fuse();
    AddMachines();
    count = static_cast<int>(pending.size());
    Merge();
    Carve(pending);
    heapKnown = false;
    RunStreams();
    heapKnown = false;
    wakeAll = moving.size() != pending.size();
    moving = pending;
    pending.clear();
    if (node.empty()) { shown.clear(); forces.assign(count, Vec3()); stats.active = stats.asleep = stats.pairs = 0; stats.gameMs = static_cast<float>(Now() - t0); if (after) { solving = true; crew.Start(after); } return; }
    Window(steps * kGrainStep);
    // A long frame must not make the next one longer: the steps it asks for are cut to what the contacts allow, and the
    // grains fall a little behind the clock instead. Counted, not timed, so that the outcome is the same everywhere.
    constexpr int kContacts = 130000;
    const int run = std::min(steps, std::max(1, std::min(5, kContacts / std::max(1, perStep))));
    solving = true;
    crew.Start([this, run] { Solve(run); perStep = stats.pairs / run; if (after) after(); });
    stats.gameMs = static_cast<float>(Now() - t0);
}

void GrainSim::Finish()
{
    if (!solving) return;
    const double t0 = Now();
    crew.Wait();
    solving = false;
    stats.waitMs = static_cast<float>(Now() - t0);
}
} // namespace terra
