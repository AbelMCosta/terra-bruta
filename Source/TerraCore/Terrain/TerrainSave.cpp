// Saves only what differs from the generated world: a day of digging is a few megabytes.
#include "GrainSim.h"

#include <cstring>
#include <memory>

namespace terra
{
namespace
{
constexpr uint32_t kMagic = 0x52544254u; // "TBTR"
constexpr uint32_t kFormatVersion = 4, kTwoSoilFormat = 3; // the earlier one still loads
constexpr uint32_t kGeneratorVersion = 4;

struct SaveHeader
{
    uint32_t magic, format, generator, seed;
    int32_t cellsX, cellsY;
    float cellSize;
    uint32_t flat;
    uint64_t payload;  // bytes after the header
    uint32_t checksum; // FNV-1a of the payload
    uint32_t reserved;
};
static_assert(sizeof(SaveHeader) == 48, "saved to disk");

uint32_t Fnv(const uint8_t* p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
    return h;
}

struct SaveWriter
{
    std::vector<uint8_t>& out;
    template <class T> void Put(const T& v) { Raw(&v, sizeof(T)); }
    void Raw(const void* p, size_t n)
    {
        const uint8_t* b = static_cast<const uint8_t*>(p);
        out.insert(out.end(), b, b + n);
    }
};
struct SaveReader
{
    const uint8_t* p;
    size_t left;
    bool ok = true;
    template <class T> T Get() { T v{}; Raw(&v, sizeof(T)); return v; }
    void Raw(void* dst, size_t n)
    {
        if (!ok || n > left) { ok = false; return; }
        std::memcpy(dst, p, n);
        p += n;
        left -= n;
    }
};
bool Sane(float v, float lo, float hi) { return v >= lo && v <= hi; } // false for NaN

struct CellRecord { Column c; float comp; uint8_t grass; uint8_t pad[3]; };
static_assert(sizeof(CellRecord) == 52, "saved to disk");
// Format 3 and before: two loose soils in a column.
struct OldCell { float rock, bank[kBankLayers], loose[2]; uint8_t bankSoil[kBankLayers], looseSoil[2], pad0[2]; float comp; uint8_t grass, pad1[3]; };
static_assert(sizeof(OldCell) == 44, "saved to disk");
CellRecord Upgrade(const OldCell& o)
{
    CellRecord c{};
    c.c.rock = o.rock;
    std::copy(o.bank, o.bank + kBankLayers, c.c.bank);
    std::copy(o.bankSoil, o.bankSoil + kBankLayers, c.c.bankSoil);
    std::copy(o.loose, o.loose + 2, c.c.loose);
    std::copy(o.looseSoil, o.looseSoil + 2, c.c.looseSoil);
    c.comp = o.comp;
    c.grass = o.grass;
    return c;
}
} // namespace

namespace
{
// What a save holds, copied out of the terrain in one go; the slow part (packing, checksum) can then run on any thread.
struct SaveCopy
{
    SaveHeader hd{};
    std::vector<uint8_t> first, last;          // before and after the cells and the water
    std::vector<std::pair<int, int>> runs;     // disturbed cells along the rows: first, count
    std::vector<CellRecord> cells;             // of all runs, one after the other
    std::vector<float> moisture, water;
};

void Pack(const SaveCopy& s, std::vector<uint8_t>& out)
{
    out.clear();
    out.reserve(sizeof(SaveHeader) + s.first.size() + s.last.size() + s.runs.size() * 8 + s.cells.size() * sizeof(CellRecord) + s.moisture.size());
    SaveWriter w{out};
    w.Put(s.hd);
    w.Raw(s.first.data(), s.first.size());
    w.Put(static_cast<uint32_t>(s.runs.size()));
    const CellRecord* cell = s.cells.data();
    for (const auto& r : s.runs)
    {
        w.Put(static_cast<int32_t>(r.first));
        w.Put(static_cast<int32_t>(r.second));
        w.Raw(cell, size_t(r.second) * sizeof(CellRecord));
        cell += r.second;
    }
    // Moisture everywhere (8 bit, run-length), water where present.
    const int n = static_cast<int>(s.moisture.size());
    const auto rle = [&](auto&& value)
    {
        for (int i = 0; i < n;)
        {
            const uint8_t v = value(i);
            int k = 1;
            while (i + k < n && k < 65535 && value(i + k) == v) ++k;
            w.Put(static_cast<uint16_t>(k));
            w.Put(v);
            i += k;
        }
    };
    rle([&](int i) { return static_cast<uint8_t>(Clamp(s.moisture[i], 0.f, 1.f) * 255.f + 0.5f); });
    rle([&](int i) { return static_cast<uint8_t>(s.water[i] > 0.f ? 1 : 0); });
    for (int i = 0; i < n; ++i) if (s.water[i] > 0.f) w.Put(s.water[i]);
    w.Raw(s.last.data(), s.last.size());

    SaveHeader hd = s.hd;
    hd.payload = out.size() - sizeof(SaveHeader);
    hd.checksum = Fnv(out.data() + sizeof(SaveHeader), out.size() - sizeof(SaveHeader));
    std::memcpy(out.data(), &hd, sizeof(hd));
}
} // namespace

void Terrain::Save(std::vector<uint8_t>& out) const { SaveLater()(out); }

std::function<void(std::vector<uint8_t>&)> Terrain::SaveLater() const
{
    const LaidDown laid(grains); // a file holds soil at rest; in the world the grains stay as they are
    const auto s = std::make_shared<SaveCopy>();
    SaveWriter w{s->first};
    w.Put(time);
    w.Put(waterLost);
    w.Put(rain);
    w.Put(rng);
    for (const auto& row : pockets)
        for (const Pocket& p : row)
        {
            const float f[6] = {p.volume, p.next, p.moisture, p.pos.x, p.pos.y, p.pos.z};
            w.Raw(f, sizeof(f));
        }
    const int n = g.nx * g.ny;
    // Soil in the water is saved as if it had come to rest where it is.
    const auto carries = [&](int i)
    {
        if (const uint16_t in = siltIn[BlockOf(i)]) for (int q = 0; q < kSoilCount; ++q) if ((in >> q & 1) && silt[q][i] > 0.f) return true;
        return false;
    };
    const bool muddy = std::any_of(siltIn.begin(), siltIn.end(), [](uint16_t in) { return in != 0; });
    const auto kept = [&](int i) { return g.touched[i] || (muddy && carries(i)); };
    size_t total = 0;
    for (int i = 0; i < n;)
    {
        if (!kept(i)) { ++i; continue; }
        const int from = i;
        while (i < n && kept(i)) ++i;
        s->runs.push_back({from, i - from});
        total += size_t(i - from);
    }
    s->cells.reserve(total);
    for (const auto& r : s->runs)
        for (int i = r.first; i < r.first + r.second; ++i)
        {
            CellRecord c{};
            c.c = g.col[i];
            c.comp = g.comp[i];
            c.grass = g.grass[i];
            if (muddy && carries(i))
                for (int q = 0; q < kSoilCount; ++q)
                    if ((siltIn[BlockOf(i)] >> q & 1) && silt[q][i] > 0.f) LayLoose(c.c, q, silt[q][i] / Soils().density[q]);
            s->cells.push_back(c);
        }
    s->moisture = g.moisture;
    s->water = g.water;
    SaveWriter tail{s->last};
    uint32_t live = 0;
    for (const Clod& c : clods) live += c.radius > 0.f;
    tail.Put(live);
    for (const Clod& c : clods)
    {
        if (c.radius <= 0.f) continue; // merged since the last step
        const float f[9] = {c.pos.x, c.pos.y, c.pos.z, c.vel.x, c.vel.y, c.vel.z, c.radius, c.moisture, c.age};
        tail.Raw(f, sizeof(f));
        tail.Put(static_cast<uint32_t>(c.soil));
    }
    SaveHeader& hd = s->hd;
    hd.magic = kMagic;
    hd.format = kFormatVersion;
    hd.generator = kGeneratorVersion;
    hd.seed = cfg.seed;
    hd.cellsX = g.nx;
    hd.cellsY = g.ny;
    hd.cellSize = g.cell;
    hd.flat = cfg.flat ? 1u : 0u;
    return [s](std::vector<uint8_t>& out) { Pack(*s, out); };
}
bool IsOldTerrainSave(const uint8_t* data, size_t size)
{
    if (!data || size < sizeof(SaveHeader)) return false;
    SaveHeader hd;
    std::memcpy(&hd, data, sizeof(hd));
    return hd.magic == kMagic && (hd.format < kTwoSoilFormat || hd.generator < kGeneratorVersion);
}

bool Terrain::Load(const uint8_t* data, size_t size)
{
    if (!data || size < sizeof(SaveHeader)) return false;
    SaveHeader hd;
    std::memcpy(&hd, data, sizeof(hd));
    if (hd.magic != kMagic || (hd.format != kFormatVersion && hd.format != kTwoSoilFormat) || hd.generator != kGeneratorVersion) return false;
    // The save stores differences from the generated world, so it needs the same configuration.
    if (hd.seed != cfg.seed || hd.cellsX != g.nx || hd.cellsY != g.ny || hd.cellSize != g.cell || (hd.flat != 0) != cfg.flat) return false;
    if (hd.payload != size - sizeof(SaveHeader) || hd.checksum != Fnv(data + sizeof(SaveHeader), size - sizeof(SaveHeader))) return false;

    Grid ng;
    ng.Allocate(cfg);
    GenerateGrid(cfg, ng, pool);
    const int n = ng.nx * ng.ny;
    SaveReader r{data + sizeof(SaveHeader), size - sizeof(SaveHeader)};
    const double newTime = r.Get<double>(), newLost = r.Get<double>();
    const float newRain = r.Get<float>();
    const uint32_t newRng = r.Get<uint32_t>();
    if (!r.ok || !(newTime >= 0.0 && newTime < 1e12) || !(std::fabs(newLost) < 1e15) || !Sane(newRain, 0.f, 300.f) || newRng == 0) return false;

    Pocket newPockets[kSoilCount][2];
    for (auto& row : newPockets)
        for (Pocket& p : row)
        {
            float f[6] = {};
            r.Raw(f, sizeof(f));
            for (float q : f) if (!r.ok || !Sane(q, -1e5f, 1e5f)) return false;
            if (f[0] < 0.f || f[0] > 100.f || f[1] < 0.f || f[1] > 0.5f || !Sane(f[2], 0.f, 1.f)) return false;
            p.volume = f[0];
            p.next = f[1];
            p.moisture = f[2];
            p.pos = Vec3(f[3], f[4], f[5]);
            p.last = newTime;
        }
    const uint32_t runs = r.Get<uint32_t>();
    int64_t last = 0;
    for (uint32_t k = 0; k < runs; ++k)
    {
        const int64_t s = r.Get<int32_t>(), len = r.Get<int32_t>();
        if (!r.ok || s < last || len <= 0 || s + len > n) return false;
        last = s + len;
        for (int64_t i = s; i < last; ++i)
        {
            const CellRecord c = hd.format == kTwoSoilFormat ? Upgrade(r.Get<OldCell>()) : r.Get<CellRecord>();
            if (!r.ok || !Sane(c.comp, 0.f, 1.f) || !Sane(c.c.rock, -1e4f, 1e4f)) return false;
            for (int q = 0; q < kBankLayers; ++q)
                if (!Sane(c.c.bank[q], 0.f, 1e4f) || c.c.bankSoil[q] >= kSoilCount) return false;
            for (int q = 0; q < kLooseSoils; ++q)
                if (!Sane(c.c.loose[q], 0.f, 1e4f) || (c.c.loose[q] > 0.f && c.c.looseSoil[q] >= kSoilCount)) return false;
            ng.col[i] = c.c;
            ng.comp[i] = c.comp;
            ng.grass[i] = c.grass;
            ng.touched[i] = 1;
            ng.h[i] = ColumnHeight(c.c, c.comp);
        }
    }
    const auto rle = [&](auto&& apply)
    {
        for (int i = 0; i < n;)
        {
            const int k = r.Get<uint16_t>();
            const uint8_t v = r.Get<uint8_t>();
            if (!r.ok || k == 0 || k > n - i) return false;
            for (int q = 0; q < k; ++q) apply(i + q, v);
            i += k;
        }
        return true;
    };
    if (!rle([&](int i, uint8_t v) { ng.moisture[i] = v / 255.f; })) return false;
    if (!rle([&](int i, uint8_t v) { ng.water[i] = v; })) return false;
    for (int i = 0; i < n; ++i)
    {
        if (ng.water[i] <= 0.f) continue;
        ng.water[i] = r.Get<float>();
        if (!r.ok || !Sane(ng.water[i], 0.f, 1e3f)) return false;
    }
    const uint32_t count = r.Get<uint32_t>();
    if (!r.ok || count > 100000u) return false;
    std::vector<Clod> newClods;
    for (uint32_t k = 0; k < count; ++k)
    {
        float f[9] = {};
        r.Raw(f, sizeof(f));
        const uint32_t soil = r.Get<uint32_t>();
        if (!r.ok || soil >= uint32_t(kSoilCount) || !Sane(f[6], 0.f, 1.f) || !Sane(f[7], 0.f, 1.f)) return false;
        for (float v : f) if (!Sane(v, -1e5f, 1e5f)) return false;
        Clod c;
        c.pos = Vec3(f[0], f[1], f[2]);
        c.vel = Vec3(f[3], f[4], f[5]);
        c.radius = f[6];
        c.moisture = f[7];
        c.age = f[8];
        c.soil = static_cast<ESoil>(soil);
        newClods.push_back(c);
    }
    if (!r.ok || r.left != 0) return false;

    if (grains) grains->MergeAll(); // they belong to the world that is replaced
    g = std::move(ng);
    time = newTime;
    waterLost = newLost;
    rain = newRain;
    rng = newRng;
    ResetRuntime();
    std::copy(&newPockets[0][0], &newPockets[0][0] + kSoilCount * 2, &pockets[0][0]);
    // Orientation is not saved: pieces keep their place but may lie differently.
    for (const Clod& c : newClods) if (c.radius > 0.f) { AddClod(c.pos, c.vel, c.radius, static_cast<int>(c.soil), c.moisture); clods.back().age = c.age; }
    rng = newRng;
    IndexClods();
    for (int i = 0; i < n; ++i) if (g.touched[i]) Push(i); // slides interrupted by the save continue
    return true;
}
} // namespace terra
