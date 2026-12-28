// Digging, pouring and pressing. Every edit is measured on the samples it changes, so that mass is what the field says.
#include "VolumeField.h"

#include <queue>

namespace terra
{
namespace
{
constexpr float kCrest = 0.8f;          // cells, how wide a heap is rounded at its top
constexpr float kUneven = 0.8f;         // share by which the soil may lie flatter close to where it lands, here more, there less
constexpr int kLanding = 2;             // cells; further out every flank has the angle of repose, but no two the same start
constexpr float kPourSlack = 1.f;      // cells a heap may step down before the soil counts as falling over an edge
constexpr int kMaxFalls = 48;          // edges one pour may fall over
constexpr double kExact = 1e-3;        // kg
constexpr int kSix[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
// 0..1, smooth, over a few cells: heaps are never exact cones. The same place always gives the same.
float Uneven(int x, int y)
{
    const auto at = [](int i, int j)
    {
        uint32_t h = static_cast<uint32_t>(i) * 374761393u ^ static_cast<uint32_t>(j) * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return static_cast<float>((h ^ (h >> 16)) & 0xffffu) / 65535.f;
    };
    constexpr int kSize = 3;
    const int i = x / kSize, j = y / kSize;
    const float u = Smooth01(float(x % kSize) / kSize), v = Smooth01(float(y % kSize) / kSize);
    return Lerp(Lerp(at(i, j), at(i + 1, j), u), Lerp(at(i, j + 1), at(i + 1, j + 1), u), v);
}
bool Finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
} // namespace

void VolumeField::AddTo(Sum& sum, const VolumeSample& s, double mass) const
{
    const SoilModel& model = GetSoilModel();
    const SoilMaterial& m = model.material[s.soil];
    const int soil = m.hardness >= model.globals.rockHardness ? static_cast<int>(m.breaksInto) : s.soil; // broken rock stays broken
    sum.volume[soil] += mass / density[soil][0];
    sum.wet += mass * s.moisture / 255.0;
    sum.kg += mass;
}

SoilLoad VolumeField::ToLoad(const Sum& sum)
{
    SoilLoad l;
    for (int s = 0; s < kSoilCount; ++s) l.volume[s] = static_cast<float>(sum.volume[s]);
    l.moisture = sum.kg > 0.0 ? static_cast<float>(sum.wet / sum.kg) : 0.f;
    return l;
}

// ---------------------------------------------------------------- repair of the distances

// A cut that ends exactly at a surface leaves samples with a share of ground and no ground next to them: no mesh would
// show it, but it would weigh. Returns the kg that left.
double VolumeField::DropGhosts(const Box& box, Sum* load)
{
    double out = 0.0;
    const float half = 0.5f * cfg.voxel;
    for (int z = box.lo[2]; z <= box.hi[2]; ++z)
        for (int y = box.lo[1]; y <= box.hi[1]; ++y)
            for (int x = box.lo[0]; x <= box.hi[0]; ++x)
            {
                VolumeSample s = At(x, y, z);
                const float d = s.distance * unit;
                if (d < 0.f || d >= half) continue;
                bool alone = true;
                for (const int(&o)[3] : kSix) alone = alone && !Solid(x + o[0], y + o[1], z + o[2]);
                if (!alone) continue;
                const double before = MassOf(s);
                s.distance = Pack(half + unit);
                const double gone = before - MassOf(s);
                if (load) AddTo(*load, s, gone);
                out += gone;
                Write(x, y, z, s);
            }
    return out;
}

// Distances that an edit left too long or too short are worked out again from the surface outwards. Samples that hold
// a share of ground (closer than half a voxel) are never changed: this is about slopes and ray steps, not about mass.
void VolumeField::Redistance(Box box)
{
    if (box.Empty()) return;
    const int nx = box.hi[0] - box.lo[0] + 3, ny = box.hi[1] - box.lo[1] + 3, nz = box.hi[2] - box.lo[2] + 3;
    const auto id = [=](int x, int y, int z) { return (z * ny + y) * nx + x; };
    std::vector<float> now(size_t(nx) * ny * nz), best(now.size());
    for (int z = 0; z < nz; ++z)
        for (int y = 0; y < ny; ++y)
            for (int x = 0; x < nx; ++x) now[id(x, y, z)] = D(box.lo[0] - 1 + x, box.lo[1] - 1 + y, box.lo[2] - 1 + z);
    const float h = cfg.voxel, half = 0.5f * h;
    const float steps[4] = {0.f, h, h * 1.41421356f, h * 1.73205081f};
    best = now;
    std::vector<uint8_t> fixed(now.size(), 1);
    for (int z = 1; z < nz - 1; ++z)
        for (int y = 1; y < ny - 1; ++y)
            for (int x = 1; x < nx - 1; ++x)
            {
                const int i = id(x, y, z);
                const bool in = now[i] < 0.f;
                if (std::fabs(now[i]) <= half) continue;
                const bool edge = (now[i - 1] < 0.f) != in || (now[i + 1] < 0.f) != in || (now[i - nx] < 0.f) != in || (now[i + nx] < 0.f) != in ||
                    (now[i - nx * ny] < 0.f) != in || (now[i + nx * ny] < 0.f) != in;
                fixed[i] = 0;
                if (!edge) best[i] = in ? -band : band;
            }
    for (int pass = 0; pass < 2; ++pass)
    {
        const int s = pass == 0 ? -1 : 1;
        for (int c = 0; c < (nz - 2) * (ny - 2) * (nx - 2); ++c)
        {
            const int k = pass == 0 ? c : (nz - 2) * (ny - 2) * (nx - 2) - 1 - c;
            const int x = 1 + k % (nx - 2), y = 1 + k / (nx - 2) % (ny - 2), z = 1 + k / (nx - 2) / (ny - 2);
            const int i = id(x, y, z);
            if (fixed[i]) continue;
            const bool in = now[i] < 0.f;
            float m = std::fabs(best[i]);
            for (int q = 0; q < 13; ++q) // half of the 26 neighbours: those the pass has already done
            {
                const int g = q + 14, a = g % 3 - 1, b = g / 3 % 3 - 1, e = g / 9 - 1;
                const float v = best[id(x + s * a, y + s * b, z + s * e)], step = steps[std::abs(a) + std::abs(b) + std::abs(e)];
                m = std::min(m, (v < 0.f) == in ? std::fabs(v) + step : std::max(half, step - std::fabs(v)));
            }
            best[i] = in ? -m : m;
        }
    }
    for (int z = 1; z < nz - 1; ++z)
        for (int y = 1; y < ny - 1; ++y)
            for (int x = 1; x < nx - 1; ++x)
            {
                const int i = id(x, y, z);
                if (fixed[i]) continue;
                // Steps along the lattice are up to a tenth longer than the straight line: exact values stay.
                const float was = std::fabs(now[i]), found = std::fabs(best[i]);
                if (was <= found + 2.f * unit && was >= 0.85f * found) continue;
                VolumeSample v = At(box.lo[0] - 1 + x, box.lo[1] - 1 + y, box.lo[2] - 1 + z);
                v.distance = Pack(now[i] < 0.f ? -std::max(found, half + unit) : std::max(found, half + unit));
                Write(box.lo[0] - 1 + x, box.lo[1] - 1 + y, box.lo[2] - 1 + z, v);
            }
}

// Moves the surface in the given samples up or down until the mass has changed by `kg`. The side of the surface a sample
// is on stays. Returns what it managed.
double VolumeField::Balance(const std::vector<int>& at, double kg)
{
    struct Part { int x, y, z; float d; double perMetre; };
    std::vector<Part> parts;
    const float half = 0.5f * cfg.voxel, edge = 0.002f * cfg.voxel;
    for (int i : at)
    {
        const int x = i % dim[0], y = i / dim[0] % dim[1], z = i / dim[0] / dim[1];
        const VolumeSample& s = At(x, y, z);
        const float d = s.distance * unit;
        if (std::fabs(d) < half) parts.push_back({x, y, z, d, density[s.soil][s.compaction] * cellVolume / cfg.voxel});
    }
    const auto moved = [&](const Part& p, float by) { return p.d < 0.f ? Clamp(p.d - by, -half, -edge) : Clamp(p.d - by, edge, half); };
    const auto total = [&](float by) { double m = 0.0; for (const Part& p : parts) m += (p.d - moved(p, by)) * p.perMetre; return m; };
    float lo = -cfg.voxel, hi = cfg.voxel;
    for (int i = 0; i < 30; ++i) { const float mid = 0.5f * (lo + hi); (total(mid) < kg ? lo : hi) = mid; }
    double done = 0.0;
    const auto apply = [&](Part& p, float to)
    {
        VolumeSample s = At(p.x, p.y, p.z);
        const double before = MassOf(s);
        const int16_t q = Pack(to);
        if ((q < 0) != (s.distance < 0)) return;
        s.distance = q;
        done += MassOf(s) - before;
        p.d = q * unit;
        Write(p.x, p.y, p.z, s);
    };
    for (Part& p : parts) apply(p, moved(p, hi));
    // Rounding leaves some grams: single samples take them.
    for (Part& p : parts)
    {
        if (std::fabs(kg - done) < kExact) break;
        apply(p, moved(p, static_cast<float>((kg - done) / p.perMetre)));
    }
    return done;
}

// ---------------------------------------------------------------- digging

VolumeDig VolumeField::Excavate(const VolumeBrush& brush, float pressure, float capacity)
{
    VolumeDig r;
    Vec3 lo, hi;
    brush.Bounds(lo, hi);
    if (!Finite(lo) || !Finite(hi) || !(pressure >= 0.f)) return r;
    const Vec3 pad(band, band, band);
    const Box box = Clip(lo - pad, hi + pad);
    if (box.Empty()) return r;

    struct Cut { int x, y, z; float tool; bool ground; };
    std::vector<Cut> cuts;
    uint32_t lastKey = ~0u;
    SoilResponse soil;
    for (int z = box.lo[2]; z <= box.hi[2]; ++z)
        for (int y = box.lo[1]; y <= box.hi[1]; ++y)
            for (int x = box.lo[0]; x <= box.hi[0]; ++x)
            {
                const float tool = -brush.Distance(PointOf(x, y, z));
                const VolumeSample& s = At(x, y, z);
                const float d = s.distance * unit;
                if (tool <= d || (s.distance == 32767)) continue;
                const float share = Fill(d) - Fill(tool);
                if (share <= 0.f) { cuts.push_back({x, y, z, tool, false}); continue; }
                if (z < floorCells) { r.blocked = true; continue; }
                const uint32_t key = s.soil | uint32_t(s.moisture) << 8 | uint32_t(s.compaction) << 16;
                if (key != lastKey) { soil = EvaluateSoil(static_cast<ESoil>(s.soil), s.moisture / 255.f, s.compaction / 255.f); lastKey = key; }
                // Depth counts from the nearest open surface: a wall is as easy to dig into as the ground from above.
                const float need = soil.Penetration(-d);
                if (need > pressure)
                {
                    r.blocked = true;
                    r.blockedVolume += share * static_cast<float>(cellVolume);
                    if (need > r.blockedPa) { r.blockedPa = need; r.blockedBy = static_cast<ESoil>(s.soil); }
                    continue;
                }
                cuts.push_back({x, y, z, tool, true});
            }

    // A full bucket takes no more: the same shape, drawn in until it fits.
    const auto cutTo = [&](const Cut& c, float inset) { VolumeSample s = At(c.x, c.y, c.z); s.distance = std::max(s.distance, Pack(c.tool - inset)); return s; };
    float inset = 0.f;
    if (capacity > 0.f)
    {
        const auto loose = [&](float in)
        {
            Sum sum;
            for (const Cut& c : cuts) if (c.ground) { const VolumeSample& s = At(c.x, c.y, c.z); AddTo(sum, s, MassOf(s) - MassOf(cutTo(c, in))); }
            double v = 0.0;
            for (double q : sum.volume) v += q;
            return v;
        };
        if (loose(0.f) > capacity)
        {
            float none = Length(hi - lo), some = 0.f;
            for (int i = 0; i < 24; ++i) { const float mid = 0.5f * (none + some); (loose(mid) > capacity ? some : none) = mid; }
            inset = none;
        }
    }
    Sum sum;
    for (const Cut& c : cuts)
    {
        const VolumeSample s = At(c.x, c.y, c.z), cut = cutTo(c, inset);
        if (cut.distance == s.distance) continue;
        if (c.ground) AddTo(sum, s, MassOf(s) - MassOf(cut));
        else if (MassOf(cut) != MassOf(s)) continue;
        Write(c.x, c.y, c.z, cut);
    }
    if (!dirty.empty())
    {
        DropGhosts(box, &sum);
        Redistance(box);
    }
    r.load = ToLoad(sum);
    r.mass = sum.kg;
    TakeTouched(r.chunks);
    return r;
}

// ---------------------------------------------------------------- pouring

struct VolumeField::Heap
{
    int x = 0, y = 0;              // the column it is poured on
    float ground = 0.f, roof = 0.f;// cells
    float slope = 0.f;             // never steeper than this
    float apex = 0.f, crest = 0.f; // cells; the top is rounded by this much
    VolumeSample soil;             // what is poured
    bool mayFall = true;           // stops at edges and reports them
    bool falls = false;
    int fallX = 0, fallY = 0;
    float fallFrom = 0.f;
    std::vector<Column> columns;
    std::vector<int> seen;         // per column of the map: the last Spread that reached it
    int round = 0;
    Box box;
    std::vector<int> surface;      // samples of the new soil that are partly filled
};

float VolumeField::SurfaceBetween(int x, int y, int below) const
{
    const float a = D(x, y, below), b = D(x, y, below + 1);
    return below + (a == b ? 0.5f : Clamp(a / (a - b), 0.f, 1.f));
}

bool VolumeField::OpenAt(int x, int y, float z) const
{
    const int k = static_cast<int>(std::floor(z));
    return Lerp(D(x, y, k), D(x, y, k + 1), z - k) >= 0.f;
}

// The open space in a column that touches [low, from]: from its ground up to `from`, or to its roof if that is lower.
bool VolumeField::FindSpan(int x, int y, float from, float low, Column& out) const
{
    if (x < 2 || y < 2 || x > dim[0] - 3 || y > dim[1] - 3) return false;
    int k = static_cast<int>(std::floor(from));
    out.x = x;
    out.y = y;
    out.top = from;
    out.roofed = false;
    if (!OpenAt(x, y, from))
    {
        const int end = std::max(1, static_cast<int>(std::floor(low)));
        while (k >= end && Solid(x, y, k)) --k;
        if (k < end) return false;
        out.top = SurfaceBetween(x, y, k);
        out.roofed = true;
        if (out.top <= low + 0.05f) return false;
    }
    while (k > 0 && !Solid(x, y, k)) --k;
    out.ground = k > 0 ? SurfaceBetween(x, y, k) : 1.5f;
    return out.top > out.ground;
}

// All columns a heap with this top covers: the soil runs from column to column at its angle of repose, under overhangs
// and through openings, but not into spaces it has no way to.
void VolumeField::Spread(Heap& heap, float apex) const
{
    // Sixteen directions keep the foot of the heap round to about 3 %.
    static const int kWay[16][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}, {2, 1}, {2, -1}, {-2, 1}, {-2, -1}, {1, 2}, {1, -2}, {-1, 2}, {-1, -2}};
    const auto lower = [](const Column& a, const Column& b) { return a.top < b.top; };
    std::priority_queue<Column, std::vector<Column>, decltype(lower)> open(lower);
    heap.columns.clear();
    heap.falls = false;
    ++heap.round;
    heap.apex = apex;
    Column c;
    if (!FindSpan(heap.x, heap.y, apex, heap.ground, c)) return;
    open.push(c);
    while (!open.empty())
    {
        c = open.top();
        open.pop();
        int& seen = heap.seen[size_t(c.y) * dim[0] + c.x];
        if (seen == heap.round) continue;
        seen = heap.round;
        heap.columns.push_back(c);
        for (const int(&w)[2] : kWay)
        {
            const int x = c.x + w[0], y = c.y + w[1];
            if (x < 2 || y < 2 || x > dim[0] - 3 || y > dim[1] - 3 || heap.seen[size_t(y) * dim[0] + x] == heap.round) continue;
            const int ax = std::abs(x - heap.x), ay = std::abs(y - heap.y);
            const float run = heap.slope * (std::max(ax, ay) <= kLanding ? 1.f - kUneven * Uneven(x, y) : 1.f) * std::sqrt(static_cast<float>(w[0] * w[0] + w[1] * w[1]));
            const float top = c.top - run;
            Column n;
            if (!FindSpan(x, y, top, c.ground, n)) continue;
            if (w[0] != 0 && w[1] != 0) // no way through a corner where two walls meet
            {
                const int sx = w[0] > 0 ? 1 : -1, sy = w[1] > 0 ? 1 : -1;
                const bool one = std::abs(w[0]) >= std::abs(w[1]) ? OpenAt(c.x + sx, c.y, n.top) : OpenAt(c.x, c.y + sy, n.top);
                const bool two = std::abs(w[0]) == 2 || std::abs(w[1]) == 2 ? OpenAt(c.x + sx, c.y + sy, n.top) : OpenAt(c.x, c.y + sy, n.top);
                if (!one && !two) continue;
            }
            if (heap.mayFall && n.ground < c.ground - run - kPourSlack)
            {
                if (!heap.falls) { heap.falls = true; heap.fallX = x; heap.fallY = y; heap.fallFrom = n.top; }
                continue;
            }
            open.push(n);
        }
    }
}

// The kg that filling the columns adds; with `write` it does it.
double VolumeField::Pile(Heap& heap, bool write)
{
    double kg = 0.0, drift = 0.0; // drift: kg of the new soil beyond what was added
    float cosine = 1.f; // of the slope of the heap in the column
    const auto put = [&](int x, int y, int z, float surface)
    {
        const VolumeSample& old = At(x, y, z);
        if (z < 2 || z > dim[2] - 3) return;
        const int16_t d = std::max(std::min(old.distance, Pack((z - surface) * cosine * cfg.voxel)), Pack(Wall(x, y, z)));
        if (d >= old.distance) return;
        VolumeSample s = old;
        const float before = Fill(old.distance * unit), after = Fill(d * unit);
        // A sample has one soil. Where old and new share one, the choice keeps the sum of each soil right.
        if (after > before && s.soil != heap.soil.soil)
        {
            const double had = before * cellVolume * density[old.soil][old.compaction], added = (after - before) * cellVolume * density[old.soil][old.compaction];
            if (before <= 0.f || (before < 0.85f && drift <= 0.0)) { s = heap.soil; drift += had; }
            else drift -= added;
        }
        else if (after > before) // the same soil, looser: the mixture weighs what both weigh
        {
            const float* rho = density[s.soil];
            const float mean = (before * rho[old.compaction] + (after - before) * rho[0]) / after, share = before / after;
            int c = 0;
            while (c < old.compaction && rho[c] < mean) ++c;
            s.compaction = static_cast<uint8_t>(c);
            s.moisture = static_cast<uint8_t>(share * old.moisture + (1.f - share) * heap.soil.moisture + 0.5f);
        }
        s.distance = d;
        kg += MassOf(s) - MassOf(old);
        if (!write) return;
        if (after > 0.f && after < 1.f && s.soil == heap.soil.soil) heap.surface.push_back((z * dim[1] + y) * dim[0] + x);
        heap.box.lo[0] = std::min(heap.box.lo[0], x); heap.box.hi[0] = std::max(heap.box.hi[0], x);
        heap.box.lo[1] = std::min(heap.box.lo[1], y); heap.box.hi[1] = std::max(heap.box.hi[1], y);
        heap.box.lo[2] = std::min(heap.box.lo[2], z); heap.box.hi[2] = std::max(heap.box.hi[2], z);
        Write(x, y, z, s);
    };
    for (const Column& c : heap.columns)
    {
        const int first = static_cast<int>(std::floor(c.top));
        // A hyperbola instead of a point: flat in the middle, further down as steep as the rest.
        const float below = heap.apex - c.top, round = std::sqrt(below * below + heap.crest * heap.crest), tilt = heap.slope * (round > 0.f ? below / round : 1.f);
        cosine = 1.f / std::sqrt(1.f + tilt * tilt);
        const float reach = cfg.bandCells / cosine;
        const float surface = c.roofed ? c.top + 1.f : heap.apex - round; // against a roof the space is filled to the brim
        if (surface <= c.ground) continue;
        if (c.roofed) { if (Solid(c.x, c.y, first + 1)) put(c.x, c.y, first + 1, surface); }
        else for (int z = first + 1; z < surface + reach && !Solid(c.x, c.y, z); ++z) put(c.x, c.y, z, surface);
        int z = first;
        for (; z > c.ground - 0.5f && !Solid(c.x, c.y, z); --z) put(c.x, c.y, z, surface); // a sample at the very surface counts as air
        // The old surface is filled up however deep it now lies, or a hollow would stay there.
        for (; z >= 2 && Solid(c.x, c.y, z) && (z > surface - reach || D(c.x, c.y, z) > -0.5f * cfg.voxel); --z) put(c.x, c.y, z, surface);
    }
    return kg;
}

VolumeDump VolumeField::Deposit(const Vec3& pos, const SoilLoad& load)
{
    VolumeDump r;
    r.left = load;
    if (!Finite(pos) || !(load.moisture >= 0.f && load.moisture <= 1.f)) return r;
    struct Part { int soil; SoilResponse how; };
    std::vector<Part> parts;
    for (int s = 0; s < kSoilCount; ++s)
        if (load.volume[s] > 0.f && std::isfinite(load.volume[s])) parts.push_back({s, EvaluateSoil(static_cast<ESoil>(s), load.moisture, 0.f)});
    // The steepest first: flatter soils then run over it.
    std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.how.repose != b.how.repose ? a.how.repose > b.how.repose : a.soil < b.soil; });

    Heap heap;
    heap.seen.assign(size_t(dim[0]) * dim[1], 0);
    for (const Part& part : parts)
    {
        const double full = double(load.volume[part.soil]) * density[part.soil][0];
        double rest = full;
        heap.soil = VolumeSample();
        heap.soil.soil = static_cast<uint8_t>(part.soil);
        heap.soil.moisture = static_cast<uint8_t>(load.moisture * 255.f + 0.5f);
        heap.slope = std::tan(part.how.repose);
        float fx = (pos.x - origin.x) / cfg.voxel, fy = (pos.y - origin.y) / cfg.voxel, fz = (pos.z - origin.z) / cfg.voxel;
        for (int fall = 0; fall < kMaxFalls && std::fabs(rest) > kExact; ++fall)
        {
            heap.x = static_cast<int>(Clamp(fx + 0.5f, 2.f, dim[0] - 3.f));
            heap.y = static_cast<int>(Clamp(fy + 0.5f, 2.f, dim[1] - 3.f));
            const float sky = dim[2] - 4.f;
            fz = Clamp(fz, 2.f, sky);
            while (fz < sky && !OpenAt(heap.x, heap.y, fz)) fz = std::min(sky, fz + 0.25f);
            Column c;
            if (!FindSpan(heap.x, heap.y, fz, 0.f, c)) break;
            heap.ground = c.ground;
            int up = static_cast<int>(std::ceil(fz));
            while (up < sky && !Solid(heap.x, heap.y, up)) ++up;
            heap.roof = Solid(heap.x, heap.y, up) ? SurfaceBetween(heap.x, heap.y, up - 1) : sky;
            heap.crest = heap.roof < sky ? 0.f : kCrest * heap.slope; // under a roof every corner counts
            heap.mayFall = fall < kMaxFalls - 8;

            // The highest top that neither holds too much nor lets soil fall over an edge.
            const auto tooHigh = [&](float top) { Spread(heap, top); return heap.falls || Pile(heap, false) > rest; };
            float lo = heap.ground, hi = std::min(heap.roof, heap.ground + heap.crest + 1.f);
            while (hi < heap.roof && !tooHigh(hi)) { lo = hi; hi = std::min(heap.roof, heap.ground + 2.f * (hi - heap.ground)); }
            for (int i = 0; i < 26; ++i) { const float mid = 0.5f * (lo + hi); (tooHigh(mid) ? hi : lo) = mid; }
            Spread(heap, hi);
            const bool falls = heap.falls;
            const int nextX = heap.fallX, nextY = heap.fallY;
            const float nextZ = heap.fallFrom;
            Spread(heap, lo);
            heap.surface.clear();
            heap.box = {{dim[0], dim[1], dim[2]}, {-1, -1, -1}};
            double placed = Pile(heap, true);
            if (!heap.box.Empty())
            {
                const Vec3 pad(band, band, band);
                const Box wide = Clip(PointOf(heap.box.lo[0], heap.box.lo[1], heap.box.lo[2]) - pad, PointOf(heap.box.hi[0], heap.box.hi[1], heap.box.hi[2]) + pad);
                placed -= DropGhosts(wide, nullptr);
                // A heap that reaches a lower spot grows in a jump; the difference goes on its surface.
                if (!falls) placed += Balance(heap.surface, rest - placed);
                Redistance(wide);
            }
            rest -= placed;
            if (falls) { fx = float(nextX); fy = float(nextY); fz = nextZ; }
            else if (placed < 0.01 * rest) break; // the space is full
        }
        r.mass += full - rest;
        r.left.volume[part.soil] = std::fabs(rest) > 10.0 * kExact ? static_cast<float>(rest / density[part.soil][0]) : 0.f;
    }
    TakeTouched(r.chunks);
    return r;
}

// ---------------------------------------------------------------- pressing

VolumePress VolumeField::Compact(const Vec3& pos, float radius, float pressure)
{
    VolumePress r;
    if (!Finite(pos) || !(radius > 0.f) || !(pressure > 0.f)) return r;
    const float h = cfg.voxel, px = (pos.x - origin.x) / h, py = (pos.y - origin.y) / h, pz = (pos.z - origin.z) / h, reach = std::max(radius / h, 0.71f);
    struct Spot { int x, y; float ground, upright, down; };
    std::vector<Spot> spots;
    double gained = 0.0;
    Box box = {{dim[0], dim[1], dim[2]}, {-1, -1, -1}};
    for (int y = static_cast<int>(Clamp(py - reach, 2.f, dim[1] - 3.f)); y <= Clamp(py + reach, 2.f, dim[1] - 3.f); ++y)
        for (int x = static_cast<int>(Clamp(px - reach, 2.f, dim[0] - 3.f)); x <= Clamp(px + reach, 2.f, dim[0] - 3.f); ++x)
        {
            if ((x - px) * (x - px) + (y - py) * (y - py) > reach * reach) continue;
            float from = Clamp(pz, 2.f, dim[2] - 4.f);
            const float highest = std::min(from + cfg.bandCells, dim[2] - 4.f);
            while (from < highest && !OpenAt(x, y, from)) from += 0.5f;
            Column c;
            if (!OpenAt(x, y, from) || !FindSpan(x, y, from, 0.f, c) || c.ground < pz - cfg.bandCells) continue;
            Spot s{x, y, c.ground, Clamp(Normal(PointOf(x, y, 0) + Vec3(0.f, 0.f, c.ground * h)).z, 0.3f, 1.f), 0.f};
            for (int z = static_cast<int>(std::floor(c.ground)) + 1; z >= floorCells; --z)
            {
                VolumeSample q = At(x, y, z);
                const float depth = std::max(0.f, (c.ground - z) * h);
                if (depth > 0.f && q.distance >= 0) break; // a cave: nothing carries the pressure on
                // Pressure under the middle of a round plate (Boussinesq).
                const float a = depth > 0.f ? radius / depth : 1e6f;
                const float part = 1.f - 1.f / std::pow(1.f + a * a, 1.5f);
                if (part < 0.005f) break;
                const float packed = PackedCompaction(static_cast<ESoil>(q.soil), q.moisture / 255.f, pressure * part);
                const uint8_t to = static_cast<uint8_t>(Clamp(packed, 0.f, 1.f) * 255.f);
                if (to <= q.compaction) continue;
                const double before = MassOf(q);
                const float was = density[q.soil][q.compaction];
                q.compaction = to;
                gained += MassOf(q) - before;
                s.down += Fill(q.distance * unit) * (1.f - was / density[q.soil][to]);
                Write(x, y, z, q);
            }
            box.lo[0] = std::min(box.lo[0], x); box.hi[0] = std::max(box.hi[0], x);
            box.lo[1] = std::min(box.lo[1], y); box.hi[1] = std::max(box.hi[1], y);
            box.lo[2] = std::min(box.lo[2], static_cast<int>(c.ground)); box.hi[2] = std::max(box.hi[2], static_cast<int>(c.ground));
            spots.push_back(s);
        }
    if (gained <= 0.0) { TakeTouched(r.chunks); return r; }

    // The ground settles by what the grains moved together; the factor makes the sum exact.
    std::vector<int> surface;
    const auto lowered = [&](float factor, bool write)
    {
        double kg = 0.0;
        for (const Spot& s : spots)
        {
            const float ground = s.ground - s.down * factor;
            for (int z = static_cast<int>(s.ground + cfg.bandCells); z > ground - cfg.bandCells && z >= floorCells; --z)
            {
                VolumeSample q = At(s.x, s.y, z);
                const double before = MassOf(q);
                const int16_t d = Pack((z - ground) * s.upright * h);
                if (z < s.ground && q.distance >= 0) break;
                if (d <= q.distance) continue;
                q.distance = d;
                kg += before - MassOf(q);
                if (write) { Write(s.x, s.y, z, q); if (std::fabs(d * unit) < 0.5f * h) surface.push_back((z * dim[1] + s.y) * dim[0] + s.x); }
            }
        }
        return kg;
    };
    float lo = 0.f, hi = 2.f;
    while (hi < 200.f && lowered(hi, false) < gained) hi *= 2.f; // beside an edge the ground gives way further
    for (int i = 0; i < 24; ++i) { const float mid = 0.5f * (lo + hi); (lowered(mid, false) < gained ? lo : hi) = mid; }
    double lost = lowered(hi, true);
    const Vec3 pad(band, band, band);
    const Box wide = Clip(PointOf(box.lo[0], box.lo[1], box.lo[2]) - pad, PointOf(box.hi[0], box.hi[1], box.hi[2]) + pad);
    lost += DropGhosts(wide, nullptr);
    r.massError = gained - lost;
    r.massError += Balance(surface, lost - gained);
    Redistance(wide);
    for (const Spot& s : spots) r.sinkage += s.down * hi * h / spots.size();
    TakeTouched(r.chunks);
    return r;
}
} // namespace terra