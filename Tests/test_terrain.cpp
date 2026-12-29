// Physical behaviour of the terrain core. Prints the measured values; exits non-zero on failure.
#include "Terrain/TerrainImpl.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace terra;

static int failures = 0;
static void Check(bool ok, const char* what) { if (!ok) ++failures; std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what); }
static double Ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void Run(ITerrain& t, float seconds) { for (int i = 0, n = int(seconds * 30.f + 0.5f); i < n; ++i) t.Step(1.f / 30.f); }
static std::unique_ptr<Terrain> Flat(int cells)
{
    TerrainConfig c; c.cellsX = c.cellsY = cells; c.flat = true;
    return std::make_unique<Terrain>(c);
}
static double WaterVolume(Terrain& t) { double s = 0; for (float w : t.Data().water) s += w; return s * t.CellSize() * t.CellSize(); }
static double SoilWater(Terrain& t) { double s = 0; for (float m : t.Data().moisture) s += m; return s * kSoilStorage * t.CellSize() * t.CellSize(); }
static SoilLoad Load(ESoil s, float v, float m) { SoilLoad l; l.volume[int(s)] = v; l.moisture = m; return l; }

static void TestPush()
{
    std::printf("Dozer push, 3.5 m blade, 0.2 m cut, 10 m\n");
    auto t = Flat(257);
    const double m0 = t->TotalMass();
    EdgeStroke s;
    s.facing = Vec3(1, 0, 0); s.faceHeight = 1.2f;
    EdgeResult r, mid;
    float x = -8.f;
    for (int k = 0; x < 2.f; ++k)
    {
        s.prevA = Vec3(x, -1.75f, -0.2f); s.prevB = Vec3(x, 1.75f, -0.2f);
        x += 1.f / 120.f;
        s.currA = Vec3(x, -1.75f, -0.2f); s.currB = Vec3(x, 1.75f, -0.2f);
        r = t->CutEdge(s);
        if (k == 300) mid = r;
        if (k % 4 == 3) t->Step(1.f / 30.f);
    }
    float side = 0.f;
    for (float yy = 1.8f; yy < 4.f; yy += 0.25f) side = std::max(side, t->HeightAt(-3.f, yy));
    std::printf("  after 2.5 m: cut %.3f m, surcharge %.2f m, pushed %.2f m3; after 10 m: cut %.3f, surcharge %.2f, pushed %.2f m3\n",
        mid.cutDepth, mid.surcharge, mid.pushedVolume, r.cutDepth, r.surcharge, r.pushedVolume);
    std::printf("  floor behind blade %.3f m, side windrow %.2f m\n", t->HeightAt(-3.f, 0.f), side);
    Check(r.cutDepth > 0.15f && r.cutDepth < 0.25f, "cut depth reported");
    Check(r.pushedVolume > mid.pushedVolume && r.pushedVolume > 1.f, "heap grows in front");
    Check(std::fabs(t->HeightAt(-3.f, 0.f) + 0.2f) < 0.04f, "clean floor behind the blade, no leak through it");
    Check(side > 0.05f, "spills round the sides");
    Run(*t, 6.f);
    const double err = t->TotalMass() - m0;
    std::printf("  mass error %.3f kg of %.0f kg moved\n", err, 3.5 * 10 * 0.2 * 1500);
    Check(std::fabs(err) < 0.001 * 3.5 * 10 * 0.2 * 1500, "mass conserved within 0.1% of what moved");
}

static void TestBucket()
{
    std::printf("Bucket fill to 2.5 m3 and dump\n");
    auto t = Flat(129);
    const double m0 = t->TotalMass();
    SoilLoad total;
    EdgeStroke s;
    s.facing = Vec3(1, 0, 0); s.faceHeight = 1.0f;
    float x = -5.f, wet = 0.f;
    for (int k = 0; x < 5.f; ++k)
    {
        s.prevA = Vec3(x, -1.3f, -0.4f); s.prevB = Vec3(x, 1.3f, -0.4f);
        x += 1.f / 120.f;
        s.currA = Vec3(x, -1.3f, -0.4f); s.currB = Vec3(x, 1.3f, -0.4f);
        s.capacity = std::max(0.f, 2.5f - total.Total());
        const EdgeResult r = t->CutEdge(s);
        for (int i = 0; i < kSoilCount; ++i) total.volume[i] += r.picked.volume[i];
        if (r.picked.Total() > 0.f) wet = r.picked.moisture;
        if (k % 4 == 3) t->Step(1.f / 30.f);
        if (total.Total() > 2.499f) break;
    }
    total.moisture = wet;
    std::printf("  filled %.3f m3 (%.0f kg) in %.2f m\n", total.Total(), total.Mass(), x + 5.f);
    Check(std::fabs(total.Total() - 2.5f) < 0.01f, "bucket fills to capacity");
    Check(std::fabs(t->TotalMass() + total.Mass() - m0) < 0.001 * total.Mass(), "terrain + bucket mass conserved");
    t->Deposit(Vec3(3.f, 5.f, 2.5f), 0.8f, total);
    const size_t falling = t->Clods().size();
    Run(*t, 60.f); // resting clods stay visible for up to 45 s
    std::printf("  dumped with %zu falling clods, error %.3f kg\n", falling, t->TotalMass() - m0);
    Check(falling > 0 && t->Clods().empty(), "clods fall and settle");
    Check(std::fabs(t->TotalMass() - m0) < 0.001 * total.Mass(), "mass conserved after dumping");
}

static float PileAngle(ESoil soil, float moist, float volume)
{
    auto t = Flat(161);
    for (int k = 0; k < 40; ++k) { t->Deposit(Vec3(0, 0, 0), 0.6f, Load(soil, volume / 40.f, moist)); Run(*t, 0.2f); }
    Run(*t, 6.f);
    // Mean slope of the flank between 25% and 75% of the height, over 16 directions.
    const float top = t->HeightAt(0, 0);
    float sum = 0.f;
    for (int d = 0; d < 16; ++d)
    {
        const float c = std::cos(d * kPi / 8), s = std::sin(d * kPi / 8);
        float r75 = 0.f, r25 = 0.f;
        for (float r = 0.f; r < 12.f; r += 0.02f)
        {
            const float h = t->HeightAt(c * r, s * r);
            if (h > 0.75f * top) r75 = r;
            if (h > 0.25f * top) r25 = r;
        }
        sum += std::atan2(0.5f * top, r25 - r75) / 16.f;
    }
    std::printf("  pile height %.2f m, angle %.1f deg, repose %.1f deg, still queued %zu\n", top,
        sum * 180 / kPi, GetSoilProps(soil, moist).reposeAngle * 180 / kPi, t->QueuedCells());
    return sum * 180 / kPi;
}

static float WallAngle(ESoil soil, float moist, float& crest)
{
    // 3 m deep vertical cut in one bank material; angle of what is left after 20 s.
    auto t = Flat(129);
    Grid& g = t->Data();
    for (int i = 0; i < g.nx * g.ny; ++i)
    {
        Column& c = g.col[i];
        c.bank[0] = 0.f; c.bank[1] = 6.f; c.bankSoil[1] = uint8_t(soil);
        g.moisture[i] = moist;
        if (i % g.nx < g.nx / 2) c.bank[1] = 3.f;
    }
    for (int i = 0; i < g.nx * g.ny; ++i) t->Refresh(i);
    size_t pieces = 0;
    for (int k = 0; k < 600; ++k) { t->Step(1.f / 30.f); pieces = std::max(pieces, t->Clods().size()); }
    std::printf("  wall of soil %d at moisture %.2f released up to %zu pieces\n", int(soil), moist, pieces);
    float lo = 100.f, hi = -100.f; // x where the profile crosses 20% and 80% of the wall
    for (float x = -15.f; x < 15.f; x += 0.02f)
    {
        const float h = t->HeightAt(x, 0.f);
        if (h > -2.4f && lo > 50.f) lo = x;
        if (h > -0.6f && hi < -50.f) hi = x;
    }
    crest = hi;
    return std::atan2(1.8f, std::max(hi - lo, 0.01f)) * 180 / kPi;
}

static void TestSlopes()
{
    std::printf("Slopes\n");
    const float dry = PileAngle(ESoil::Sand, 0.05f, 12.f);
    Check(std::fabs(dry - GetSoilProps(ESoil::Sand, 0.05f).reposeAngle * 180 / kPi) < 4.f, "dry sand pile near its repose angle");
    const float mud = PileAngle(ESoil::Mud, 0.95f, 12.f);
    Check(mud < 14.f, "wet mud spreads flat");
    {
        // A pit between heaps of loose sand: it fills from all sides, but no column jumps up.
        auto t = Flat(129);
        Grid& g = t->Data();
        for (int y = 0; y < g.ny; ++y) for (int x = 0; x < g.nx; ++x)
            if (std::abs(x - 64) > 2 || std::abs(y - 64) > 2)
            {
                Column& c = g.col[y * g.nx + x];
                c.loose[0] = 1.5f; c.looseSoil[0] = uint8_t(ESoil::Sand); g.moisture[y * g.nx + x] = 0.05f;
            }
        for (int i = 0; i < g.nx * g.ny; ++i) t->Refresh(i);
        std::vector<float> was = g.h;
        const float deep = g.h[64 * g.nx + 64];
        float jump = 0.f;
        for (int k = 0; k < 600; ++k)
        {
            t->Step(1.f / 60.f);
            for (size_t i = 0; i < was.size(); ++i) jump = std::max(jump, g.h[i] - was[i]);
            was = g.h;
        }
        std::printf("  pit in sand: up to %.3f m higher in a step, filled by %.2f m\n", jump, g.h[64 * g.nx + 64] - deep);
        Check(jump < 0.08f, "a pit does not fill at once");
        Check(g.h[64 * g.nx + 64] > deep + 0.5f, "but it does fill");
    }
    float crestSand, crestClay, crestWet;
    const float sand = WallAngle(ESoil::Sand, 0.05f, crestSand), clay = WallAngle(ESoil::Clay, 0.30f, crestClay), wet = WallAngle(ESoil::Clay, 1.f, crestWet);
    std::printf("  3 m wall: sand %.0f deg, moist clay %.0f deg, saturated clay %.0f deg\n", sand, clay, wet);
    Check(clay > 75.f, "moist clay wall stands");
    Check(sand < 42.f, "sand wall slumps");
    Check(wet < clay - 15.f, "saturated clay fails");
}

// A trench 3 m wide and 8 m long is taken down 0.25 m every 2 s until a side fails.
static void TestSlab()
{
    std::printf("Trench deepened 0.25 m every 2 s\n");
    struct Case { const char* name; ESoil soil; float moist; float stood, failed; } cases[] = {
        {"moist clay", ESoil::Clay, 0.3f, 0.f, 0.f}, {"moist topsoil", ESoil::Topsoil, 0.28f, 0.f, 0.f}, {"dry sand", ESoil::Sand, 0.05f, 0.f, 0.f}};
    for (Case& c : cases)
    {
        auto t = Flat(129);
        Grid& g = t->Data();
        for (int i = 0; i < g.nx * g.ny; ++i) { Column& k = g.col[i]; k.rock = -12.f; k.bank[0] = 12.f; k.bankSoil[0] = uint8_t(c.soil); for (int q = 1; q < kBankLayers; ++q) k.bank[q] = 0.f; g.moisture[i] = c.moist; t->Refresh(i); }
        const auto bank = [&] { double s = 0; for (const Column& k : g.col) s += k.bank[0]; return s * g.cell * g.cell; };
        float wait = -1.f, last = 0.f;
        double slab = 0.0, dug = 0.0;
        size_t pieces = 0;
        const double m0 = t->TotalMass();
        while (c.failed == 0.f && c.stood < 11.f)
        {
            const float depth = c.stood + 0.25f;
            EdgeStroke s;
            s.facing = Vec3(1, 0, 0); s.faceHeight = 12.f; s.capacity = 1000.f;
            for (float x = -4.f; x < 4.f; x += 0.1f)
            {
                s.prevA = Vec3(x, -1.5f, -depth); s.prevB = Vec3(x, 1.5f, -depth);
                s.currA = Vec3(x + 0.1f, -1.5f, -depth); s.currB = Vec3(x + 0.1f, 1.5f, -depth);
                dug += t->CutEdge(s).picked.Mass();
            }
            const double b0 = bank();
            const size_t p0 = t->Clods().size();
            double b1 = b0;
            for (int k = 1; k <= 60; ++k)
            {
                t->Step(1.f / 30.f);
                const double b2 = bank();
                if (b1 - b2 > 1e-4) { if (wait < 0.f) wait = k / 30.f; last = k / 30.f; }
                b1 = b2;
                if (wait >= 0.f) pieces = std::max(pieces, t->Clods().size() - std::min(p0, t->Clods().size()));
            }
            if (wait >= 0.f)
            {
                for (int k = 0; k < 240; ++k) { t->Step(1.f / 30.f); const double b2 = bank(); if (b1 - b2 > 1e-4) last = 2.f + (k + 1) / 30.f; b1 = b2; pieces = std::max(pieces, t->Clods().size()); }
                c.failed = depth;
                slab = b0 - b1;
            }
            else c.stood = depth;
        }
        std::printf("  %-13s stood at %.2f m, failed at %.2f m: first slab %.2f s after the cut, last %.2f s; %.2f m3 fell, up to %zu pieces; mass error %.2f of %.0f kg dug\n",
            c.name, c.stood, c.failed, wait, last, slab, pieces, t->TotalMass() + dug - m0, dug);
        Check(std::fabs(t->TotalMass() + dug - m0) < 0.001 * dug, "mass conserved");
        if (c.soil != ESoil::Sand) Check(c.stood > 0.5f && c.failed > 0.f && slab > 0.1 && pieces > 10, "cohesive face holds, then fails in pieces");
    }
    Check(cases[0].stood > cases[1].stood && cases[1].stood > cases[2].stood, "clay stands higher than topsoil, topsoil higher than sand");
}

static void TestTraffic()
{
    std::printf("Tyre at 150 kPa, radius 0.3 m, passes of 0.25 s, 0.5 s apart\n");
    struct Case { const char* name; ESoil soil; float moist; float rut[4]; float under = 0.f; } cases[] = {
        {"moist topsoil", ESoil::Topsoil, 0.28f, {}}, {"wet topsoil", ESoil::Topsoil, 0.9f, {}},
        {"dry sand", ESoil::Sand, 0.05f, {}}, {"moist clay", ESoil::Clay, 0.3f, {}}, {"wet mud", ESoil::Mud, 0.95f, {}}};
    for (Case& c : cases)
    {
        auto t = Flat(65);
        Grid& g = t->Data();
        for (int i = 0; i < g.nx * g.ny; ++i) { g.col[i].bankSoil[0] = uint8_t(c.soil); g.col[i].bank[0] = 1.f; g.col[i].bank[1] = 5.f; g.moisture[i] = c.moist; if (c.soil == ESoil::Mud) g.comp[i] = 0.1f; t->Refresh(i); }
        const double m0 = t->TotalMass();
        const int passes[4] = {1, 5, 20, 60};
        for (int p = 0, k = 0; k < 4; ++p)
        {
            if (p == passes[k]) c.rut[k++] = -t->HeightAt(0, 0);
            for (int q = 0; q < 30; ++q) { t->Compact(Vec3(0, 0, 0), 0.3f, 150e3f, 1.f / 120.f); if (q % 4 == 3) t->Step(1.f / 30.f); }
            Run(*t, 0.5f);
        }
        const float before = -t->HeightAt(0, 0);
        for (int q = 0; q < 3600; ++q) { t->Compact(Vec3(0, 0, 0), 0.3f, 150e3f, 1.f / 120.f); if (q % 4 == 3) t->Step(1.f / 30.f); }
        c.under = -t->HeightAt(0, 0);
        std::printf("  then parked for 30 s: %.3f -> %.3f m\n", before, c.under);
        const TerrainSample s = t->Sample(0, 0);
        std::printf("  %-14s rut after 1/5/20/60 passes: %.3f %.3f %.3f %.3f m, compaction %.2f, berm %.3f m, grass %.2f\n",
            c.name, c.rut[0], c.rut[1], c.rut[2], c.rut[3], s.compaction, t->HeightAt(0.5f, 0.f), s.grass);
        Check(std::fabs(t->TotalMass() - m0) < 0.5, "mass conserved");
    }
    Check(cases[4].under > cases[1].under && cases[1].rut[3] > 2.f * cases[0].rut[3], "a wheel sinks deeper in mud than in wet soil, wet ruts deeper than moist");
    Check(cases[0].rut[3] < 0.10f, "moist topsoil carries a tyre");
    // Two percent more or less water moves the rut by as much as the limit below leaves: the mean of three.
    float wet[4] = {};
    for (const float moist : {0.88f, 0.90f, 0.92f})
    {
        auto t = Flat(65);
        Grid& g = t->Data();
        for (int i = 0; i < g.nx * g.ny; ++i) { g.col[i].bank[0] = 1.f; g.col[i].bank[1] = 5.f; g.moisture[i] = moist; t->Refresh(i); }
        const int passes[4] = {1, 5, 20, 60};
        for (int p = 0, k = 0; k < 4; ++p)
        {
            if (p == passes[k]) wet[k++] -= t->HeightAt(0, 0) / 3.f;
            for (int q = 0; q < 30; ++q) { t->Compact(Vec3(0, 0, 0), 0.3f, 150e3f, 1.f / 120.f); if (q % 4 == 3) t->Step(1.f / 30.f); }
            Run(*t, 0.5f);
        }
    }
    std::printf("  wet topsoil, mean of three: %.3f %.3f %.3f %.3f m\n", wet[0], wet[1], wet[2], wet[3]);
    for (int k = 0; k < 2; ++k)
    {
        const float* r = k ? wet : cases[k].rut;
        Check(r[1] > 1.2f * r[0] && r[2] > 1.2f * r[1], "repeated passes deepen the rut");
        Check((r[3] - r[2]) / 40.f < 0.3f * (r[1] - r[0]) / 4.f, "towards a limit");
    }
    // Loose fill rolled by a compactor loses volume and gains strength.
    auto t = Flat(65);
    for (int k = 0; k < 60; ++k) t->Deposit(Vec3(0, 0, 0), 2.5f, Load(ESoil::Topsoil, 0.1f, 0.28f));
    Run(*t, 3.f);
    const double m0 = t->TotalMass();
    const float h0 = t->HeightAt(0, 0);
    for (int k = 0; k < 240; ++k) { t->Compact(Vec3(0, 0, 0), 1.0f, 500e3f, 1.f / 120.f); if (k % 4 == 3) t->Step(1.f / 30.f); }
    std::printf("  loose fill %.3f -> %.3f m, compaction %.2f\n", h0, t->HeightAt(0, 0), t->Sample(0, 0).compaction);
    Check(t->HeightAt(0, 0) < h0 * 0.95f && t->Sample(0, 0).compaction > 0.8f, "roller compacts loose fill");
    Check(std::fabs(t->TotalMass() - m0) < 0.5, "mass conserved by compaction");
}

// An empty 30 t truck (three axles, 10 km/h) over a meadow: one trip leaves the grass, many wear it off.
static void TestGrass()
{
    std::printf("Grass under a three-axle truck\n");
    auto t = Flat(129);
    const auto mean = [&](float y) { float s = 0.f; for (float x = -3.f; x <= 3.f; x += 0.25f) s += t->Sample(x, y).grass / 25.f; return s; };
    const float fresh = mean(0.f);
    float after[4] = {}, beside = 0.f;
    int at = 0;
    for (int trip = 1; trip <= 60; ++trip)
    {
        for (int axle = 0; axle < 3; ++axle)
            for (float x = -5.f; x < 5.f; x += 2.8f / 30.f) t->Compact(Vec3(x, 0.f, 0.f), 0.35f, 200e3f, 1.f / 30.f);
        Run(*t, 0.5f);
        if (trip == 1) beside = mean(0.5f);
        if (trip == 1 || trip == 5 || trip == 20 || trip == 60) after[at++] = mean(0.f);
    }
    std::printf("  cover %.2f; after 1/5/20/60 trips %.2f %.2f %.2f %.2f, beside the wheel after one %.2f\n", fresh, after[0], after[1], after[2], after[3], beside);
    Check(after[0] > 0.7f * fresh && beside > 0.6f * fresh, "one trip flattens the grass but leaves it");
    Check(after[2] < 0.35f * fresh, "traffic wears a bare track");
}

static void TestShearFracture()
{
    std::printf("Wheel spin and rock breaking\n");
    auto t = Flat(129);
    const double m0 = t->TotalMass();
    size_t most = 0;
    float reach = 0.f;
    for (int k = 0; k < 480; ++k)
    {
        t->Shear(Vec3(0, 0, 0), 0.35f, Vec3(6, 0, 0), 25e3f, 1.f / 120.f);
        if (k % 4 == 3) t->Step(1.f / 30.f);
        most = std::max(most, t->Clods().size());
        for (const Clod& c : t->Clods()) reach = std::max(reach, -c.pos.x);
    }
    const float rut = -t->HeightAt(0, 0);
    Run(*t, 60.f);
    std::printf("  4 s at 6 m/s slip: rut %.2f m, up to %zu clods in the air, thrown %.1f m, error %.3f kg\n", rut, most, reach, t->TotalMass() - m0);
    Check(rut > 0.05f && rut < 0.8f, "spinning digs a rut");
    Check(most > 5 && reach > 1.f && t->Clods().empty(), "clods fly along -slip and settle");
    Check(std::fabs(t->TotalMass() - m0) < 0.3, "mass conserved with clods");

    Grid& g = t->Data();
    for (int i = 0; i < g.nx * g.ny; ++i) { Column c; c.rock = 0.f; g.col[i] = c; g.comp[i] = 1.f; t->Refresh(i); }
    const double m1 = t->TotalMass();
    EdgeStroke s;
    s.facing = Vec3(1, 0, 0);
    s.prevA = Vec3(-1, -1, -0.2f); s.prevB = Vec3(-1, 1, -0.2f); s.currA = Vec3(-0.9f, -1, -0.2f); s.currB = Vec3(-0.9f, 1, -0.2f);
    const EdgeResult r = t->CutEdge(s);
    Check(r.blockedByRock && t->HeightAt(-1.f, 0.f) > -0.001f, "blade cannot cut rock");
    float broken = 0.f;
    for (int k = 0; k < 1200; ++k) broken += t->Fracture(Vec3(0, 0, 0), 0.4f, 30e3f / 120.f);
    std::printf("  30 kW hammer for 10 s: %.3f m3 of rock, rubble %.2f m, error %.2f kg\n", broken, t->Sample(0, 0).looseDepth, t->TotalMass() - m1);
    Check(broken > 0.01f && t->Sample(0, 0).soil == ESoil::Rubble, "rock becomes fragmented rock");
    Check(std::fabs(t->TotalMass() - m1) < 0.5, "mass conserved by breaking");
}

static void TestGrains()
{
    std::printf("Grain sizes and clods\n");
    struct { const char* name; ESoil soil; float moist; } mix[] = {{"dry sand", ESoil::Sand, 0.05f}, {"moist topsoil", ESoil::Topsoil, 0.35f}, {"wet clay", ESoil::Clay, 0.9f}, {"gravel", ESoil::Gravel, 0.1f}};
    float coarse[4] = {};
    for (int q = 0; q < 4; ++q)
    {
        auto t = Flat(129);
        const double m0 = t->TotalMass();
        std::vector<SoilEvent> ev;
        double reported = 0.0;
        for (int k = 0; k < 60; ++k) t->Deposit(Vec3(0, 0, 4.f), 0.8f, Load(mix[q].soil, 0.05f, mix[q].moist));
        ConsumeSoilEvents(*t, ev);
        for (const SoilEvent& e : ev) if (e.kind == SoilEvent::Dump) reported += e.volume;
        const double added = t->TotalMass() - m0;
        double kg[4] = {}; int n = 0; float big = 0.f;
        const double rho = GetSoilProps(mix[q].soil, 0).density;
        for (const Clod& c : t->Clods()) { const double w = 4.18879 * c.radius * c.radius * c.radius * rho; ++n; big = std::max(big, c.radius); kg[c.radius > 0.1f ? 0 : c.radius > 0.05f ? 1 : c.radius > 0.03f ? 2 : 3] += w; }
        const GrainMix g = GetGrainMix(mix[q].soil, mix[q].moist);
        coarse[q] = float((kg[0] + kg[1] + kg[2] + kg[3]) / added);
        std::printf("  %-13s clods %2.0f%% lumps %2.0f%% crumbs %2.0f%% fines %2.0f%%; 3 m3 dumped: %d pieces, %.0f%% of the mass (>20 cm %.0f, 10-20 cm %.0f, 6-10 cm %.0f, 3-6 cm %.0f kg), largest %.0f cm; reported %.2f m3\n",
            mix[q].name, g.clods * 100, g.lumps * 100, g.crumbs * 100, g.fines * 100, n, coarse[q] * 100, kg[0], kg[1], kg[2], kg[3], big * 200, reported);
        Run(*t, 60.f);
        const double err = t->TotalMass() - m0 - added;
        Check(std::fabs(err) < 0.001 * added, "mass conserved after flying, splitting and settling");
    }
    Check(coarse[0] < 0.01f && coarse[2] > 0.5f && coarse[1] > 0.2f && coarse[1] < coarse[2], "sand pours, topsoil crumbles, wet clay stays in slabs");

    // The same 20 clay clods of 24 cm dropped 2.5 m on firm ground.
    size_t pieces[2];
    for (int q = 0; q < 2; ++q)
    {
        auto t = Flat(129);
        const double m0 = t->TotalMass();
        for (int k = 0; k < 20; ++k) t->Spawn(Vec3(-8.f + 0.8f * k, 0, 2.5f), Vec3(), 0.12f, ESoil::Clay, q ? 0.95f : 0.05f);
        const double m1 = t->TotalMass();
        Run(*t, 1.5f);
        pieces[q] = t->Clods().size();
        std::printf("  20 %s clay clods dropped 2.5 m: %zu pieces, mass error %.4f of %.0f kg\n", q ? "wet" : "dry", pieces[q], t->TotalMass() - m1, m1 - m0);
        Check(std::fabs(t->TotalMass() - m1) < 0.001 * (m1 - m0), "mass conserved by splitting");
    }
    Check(pieces[0] > 60 && pieces[1] < 25, "dry clods shatter, wet ones hold");

    // A cone of moist topsoil: where do coarse and small pieces stop?
    {
        auto t = Flat(161);
        for (int k = 0; k < 60; ++k) { t->Deposit(Vec3(0, 0, 0), 0.8f, Load(ESoil::Gravel, 0.25f, 0.1f)); Run(*t, 0.1f); }
        Run(*t, 60.f);
        for (int k = 0; k < 200; ++k) { const float a = k * 2.4f, r = 0.3f; t->Spawn(Vec3(std::cos(a) * r, std::sin(a) * r, t->HeightAt(0, 0) + 0.3f), Vec3(), k & 1 ? 0.12f : 0.02f, ESoil::Gravel, 0.1f); }
        Run(*t, 2.5f);
        double far[2] = {}, slow[2] = {}; int n[2] = {};
        for (const Clod& c : t->Clods()) { const int b = c.radius > 0.06f; far[b] += std::hypot(c.pos.x, c.pos.y); slow[b] += Length(c.vel); ++n[b]; }
        std::printf("  on a gravel cone %.2f m high: 24 cm stones stop %.2f m from the axis (%d), 4 cm stones %.2f m (%d)\n", t->HeightAt(0, 0), far[1] / std::max(n[1], 1), n[1], far[0] / std::max(n[0], 1), n[0]);
        Check(n[1] > 50 && far[1] / n[1] > 1.3 * far[0] / std::max(n[0], 1), "coarse pieces roll to the foot");
    }

    // Thousands of clods at once.
    auto t = Flat(513);
    const double m0 = t->TotalMass();
    for (int k = 0; k < 4000; ++k) t->Spawn(Vec3(-40.f + 0.02f * k, -20.f + float(k % 160) * 0.25f, 3.f + 0.01f * float(k % 97)), Vec3(1.f, 0.5f, 2.f), 0.02f + 0.0001f * float(k % 500), k & 1 ? ESoil::Gravel : ESoil::Clay, 0.3f);
    const double m1 = t->TotalMass();
    double total = 0, worst = 0; size_t active = 0;
    for (int k = 0; k < 60; ++k) { const double s = Ms(); t->Step(1.f / 30.f); const double e = Ms() - s; total += e; worst = std::max(worst, e); active += t->Clods().size(); }
    std::printf("  4000 clods (%zu alive on average): Step %.3f ms mean, %.3f worst\n", active / 60, total / 60, worst);
    Check(total / 60 < 2.0, "step under 2 ms with 4000 clods");
    Run(*t, 60.f);
    std::printf("  after settling: %zu left, mass error %.3f of %.0f kg\n", t->Clods().size(), t->TotalMass() - m1, m1 - m0);
    Check(std::fabs(t->TotalMass() - m1) < 0.001 * (m1 - m0) && t->Clods().empty(), "thousands of clods conserve mass");
}

static void TestWater()
{
    std::printf("Water\n");
    auto t = Flat(257);
    Grid& g = t->Data();
    // A clay slope (6%) into a basin in the middle of the map.
    for (int y = 0; y < g.ny; ++y)
        for (int x = 0; x < g.nx; ++x)
        {
            const float wx = g.origin.x + x * g.cell, wy = g.origin.y + y * g.cell;
            const float r = std::hypot(wx, wy);
            const int i = y * g.nx + x;
            g.col[i].bank[0] = 0.f;
            t->SetHeight(x, y, r < 6.f ? 0.f : (r - 6.f) * 0.06f);
        }
    Run(*t, 1.f);
    const double w0 = WaterVolume(*t) + SoilWater(*t) + t->WaterLost();
    t->AddWater(Vec3(20.f, 0, 0), 2.f, 20.f);
    float arrival = -1.f;
    for (int k = 0; k < 30 * 60; ++k)
    {
        t->Step(1.f / 30.f);
        if (arrival < 0.f && t->Sample(6.f, 0.f).waterDepth > 0.005f) arrival = (k + 1) / 30.f;
    }
    Run(*t, 120.f); // the wave from the sudden release sloshes for a while
    const double pool = WaterVolume(*t), sum = pool + SoilWater(*t) + t->WaterLost() - w0;
    float lo = 1e9f, hi = -1e9f;
    for (float x = -5.f; x <= 5.f; x += 0.5f) { const TerrainSample s = t->Sample(x, 0); lo = std::min(lo, s.height + s.waterDepth); hi = std::max(hi, s.height + s.waterDepth); }
    std::printf("  20 m3 released 14 m uphill: reached the basin in %.1f s, pool depth %.3f m, level spread %.4f m, uphill left %.4f m\n",
        arrival, t->Sample(0, 0).waterDepth, hi - lo, t->Sample(20.f, 0).waterDepth);
    std::printf("  accounted %.4f of 20 m3 (free %.2f)\n", sum, pool);
    Check(arrival > 2.f && arrival < 25.f, "runs downhill at a natural speed");
    Check(t->Sample(0, 0).waterDepth > 0.08f && t->Sample(20.f, 0).waterDepth < 0.01f, "pools at the bottom");
    Check(hi - lo < 0.02f, "pool surface is level");
    Check(std::fabs(sum - 20.0) < 0.05, "water volume accounted for");

    const double before = WaterVolume(*t);
    t->AddWater(Vec3(0, 0, 0), 2.f, -0.5f);
    const double pumped = before - WaterVolume(*t);
    float outside = t->Sample(3.f, 0.f).waterDepth;
    t->AddWater(Vec3(0, 0, 0), 2.f, -1000.f);
    float least = 1e9f;
    for (float w : g.water) least = std::min(least, w);
    std::printf("  pump: asked 0.5 m3, got %.4f; asked 1000 m3: centre %.4f m, lowest depth %.4f m\n", pumped, t->Sample(0, 0).waterDepth, least);
    Check(std::fabs(pumped - 0.5) < 0.002, "negative AddWater removes exactly that volume");
    Check(t->Sample(0, 0).waterDepth == 0.f && least >= 0.f && t->Sample(3.f, 0.f).waterDepth == outside, "never below zero, nothing outside the radius");

    // Rain on flat ground with a compacted rut.
    auto f = Flat(129);
    for (int k = 0; k < 600; ++k) for (float x = -3.f; x <= 3.f; x += 0.25f) f->Compact(Vec3(x, 0, 0), 0.4f, 400e3f, 1.f / 120.f);
    f->SetRain(25.f);
    Run(*f, 120.f);
    const TerrainSample rut = f->Sample(0, 0), open = f->Sample(8.f, 8.f);
    std::printf("  25 mm/h for 2 min: rut water %.3f m, open ground %.3f m, open moisture %.2f\n", rut.waterDepth, open.waterDepth, open.moisture);
    Check(rut.waterDepth > open.waterDepth + 0.01f, "ruts hold puddles");
    Check(open.moisture > 0.4f, "rain wets the soil");
    f->SetRain(0.f);
    Run(*f, 600.f);
    std::printf("  10 min later: rut water %.3f m, open moisture %.2f\n", f->Sample(0, 0).waterDepth, f->Sample(8.f, 8.f).moisture);
    Check(f->Sample(8.f, 8.f).moisture < open.moisture, "soil dries");
}

static void TestDeepWater()
{
    std::printf("Deep pools (20 m wide clay pit)\n");
    for (const float depth : {0.3f, 0.45f, 0.8f, 1.5f, 3.33f, 6.f})
    {
        auto t = Flat(129);
        Grid& g = t->Data();
        for (int y = 0; y < g.ny; ++y)
            for (int x = 0; x < g.nx; ++x)
            {
                const int i = y * g.nx + x;
                g.col[i].bank[0] = 0.f;
                g.moisture[i] = 1.f;
                const bool pit = std::fabs(g.origin.x + x * g.cell) < 10.f && std::fabs(g.origin.y + y * g.cell) < 10.f;
                g.col[i].bank[1] = 5.6f;
                g.col[i].rock = (pit ? 0.f : depth + 1.f) - 5.6f;
                if (pit) g.water[i] = depth;
            }
        // Rock walls: only the water is tested here, not the banks.
        for (int i = 0; i < g.nx * g.ny; ++i) { Column& c = g.col[i]; c.rock += c.bank[1]; c.bank[1] = 0.f; g.comp[i] = 1.f; t->Refresh(i); }
        t->AddWater(Vec3(0, 0, 0), 9.f, 1e-4f); // wakes it with the slightest unevenness
        const auto volume = [&] { return WaterVolume(*t) + SoilWater(*t) + t->WaterLost(); };
        const double v0 = volume();
        float lo = 1e9f, hi = 0.f;
        const auto scan = [&]
        {
            for (int i = 0; i < g.nx * g.ny; ++i)
                if (std::fabs(g.origin.x + (i % g.nx) * g.cell) < 9.f && std::fabs(g.origin.y + (i / g.nx) * g.cell) < 9.f) { lo = std::min(lo, g.water[i]); hi = std::max(hi, g.water[i]); }
        };
        for (int k = 0; k < 1800; ++k) { t->Step(1.f / 30.f); scan(); }
        const float stillLo = lo, stillHi = hi;
        // 6 m3 appear at one side; every 50th step is a frame hitch.
        const double v1 = volume();
        t->AddWater(Vec3(-7.f, 3.f, 0), 1.5f, 6.f);
        lo = 1e9f; hi = 0.f;
        for (int k = 0; k < 5400; ++k) { t->Step(k % 50 == 0 ? 0.1f : 1.f / 30.f); if (k < 300) scan(); }
        const float peakLo = lo, peakHi = hi;
        lo = 1e9f; hi = 0.f;
        scan();
        const double err = volume() - v1 - 6.0;
        std::printf("  %.2f m: still 60 s %.4f..%.4f m; disturbed %.3f..%.3f, after 3 min %.4f..%.4f m; volume error %.4f and %.4f of %.0f m3\n",
            depth, stillLo, stillHi, peakLo, peakHi, lo, hi, v1 - v0, err, v0);
        Check(stillLo > 0.99f * depth && stillHi < 1.01f * depth, "still pool keeps its depth within 1%");
        // What may remain is a slow slosh of the whole basin (a seiche), never chop between cells.
        float chop = 0.f;
        for (int i = g.nx; i < g.nx * g.ny - g.nx; ++i)
            if (std::fabs(g.origin.x + (i % g.nx) * g.cell) < 9.f && std::fabs(g.origin.y + (i / g.nx) * g.cell) < 9.f)
                chop = std::max(chop, std::max(std::fabs(g.water[i] - g.water[i + 1]), std::fabs(g.water[i] - g.water[i + g.nx])));
        std::printf("    largest step between cells %.4f m\n", chop);
        Check(hi - lo < 0.06f && chop < 0.002f, "disturbed pool settles");
        Check(std::fabs(v1 - v0) < 0.001 * v0 && std::fabs(err) < 0.001 * v0, "volume balance");
    }
}

static void TestSaveLoad()
{
    std::printf("Save and load\n");
    TerrainConfig cfg; cfg.cellsX = cfg.cellsY = 513;
    Terrain a(cfg), b(cfg);
    a.SetRain(10.f);
    a.Deposit(Vec3(5, 5, 40), 1.f, Load(ESoil::GoldOre, 3.f, 0.2f));
    for (int k = 0; k < 60; ++k) { a.Compact(Vec3(0, 3, 0), 0.4f, 2e5f, 0.008f); a.Shear(Vec3(1, 3, 0), 0.4f, Vec3(5, 0, 0), 3e4f, 0.008f); if (k % 4 == 0) a.Step(1.f / 30.f); }
    std::vector<uint8_t> data;
    a.Save(data);
    Check(b.Load(data.data(), data.size()), "loads its own save");
    size_t live = 0;
    for (const Clod& c : a.Clods()) live += c.radius > 0.f; // others merged since the last step
    float dh = 0, dw = 0, dm = 0;
    for (int i = 0; i < 513 * 513; ++i)
    {
        dh = std::max(dh, std::fabs(a.Data().h[i] - b.Data().h[i]));
        dw = std::max(dw, std::fabs(a.Data().water[i] - b.Data().water[i]));
        dm = std::max(dm, std::fabs(a.Data().moisture[i] - b.Data().moisture[i]));
    }
    std::printf("  %zu KB, max difference: height %g m, water %g m, moisture %g; clods %zu/%zu\n", data.size() / 1024, dh, dw, dm, live, b.Clods().size());
    Check(dh < 1e-5f && dw == 0.f && dm < 0.003f && live == b.Clods().size() && live > 20, "round trip");
    Check(std::fabs(a.TotalMass() - b.TotalMass()) < 1.0 && b.Rain() == 10.f, "mass and rain restored");
    bool rejected = true;
    for (size_t n : {size_t(0), size_t(10), size_t(47), size_t(60), data.size() / 2, data.size() - 1}) rejected &= !b.Load(data.data(), n);
    std::vector<uint8_t> bad = data;
    bad[bad.size() / 3] ^= 0x40;
    rejected &= !b.Load(bad.data(), bad.size());
    const double m = b.TotalMass();
    Check(rejected && std::fabs(m - a.TotalMass()) < 1.0, "truncated and corrupt data rejected, terrain unchanged");
    TerrainConfig other = cfg; other.seed = 2;
    Terrain c(other);
    Check(!c.Load(data.data(), data.size()), "save of another world rejected");
}

static void TestWorld()
{
    std::printf("Full 2049x2049 world\n");
    double s = Ms();
    Terrain t((TerrainConfig()));
    std::printf("  generated in %.0f ms\n", Ms() - s);
    Check(Ms() - s < 5000, "generated in a few seconds");
    std::vector<MapPoi> pois; std::vector<MapScatter> scatter;
    GetMapLayout(TerrainConfig(), t, pois, scatter);
    int kinds[4] = {};
    for (const MapScatter& m : scatter) ++kinds[m.type];
    std::printf("  %zu POIs; pines %d, birches %d, bushes %d, rocks %d\n", pois.size(), kinds[0], kinds[1], kinds[2], kinds[3]);
    float lo = 1e9f, hi = -1e9f;
    for (float h : t.Data().h) { lo = std::min(lo, h); hi = std::max(hi, h); }
    std::printf("  heights %.1f .. %.1f m\n", lo, hi);
    for (const MapPoi& p : pois)
    {
        if (p.type == MapPoi::OreDeposit)
        {
            float d = 0.f; while (d < 12.f && t.SoilAtDepth(p.pos.x, p.pos.y, d) != p.ore) d += 0.05f;
            float e = d; while (e < 15.f && t.SoilAtDepth(p.pos.x, p.pos.y, e) == p.ore) e += 0.05f;
            std::printf("  ore %d at %.0f,%.0f: from %.2f to %.2f m deep\n", int(p.ore), p.pos.x, p.pos.y, d, e);
            Check(d < 6.f && d > 0.3f && e - d > 0.8f, "deposit buried and reachable");
        }
        else if (p.type <= MapPoi::Crusher)
        {
            float a = 1e9f, b = -1e9f;
            for (float x = -0.6f; x <= 0.6f; x += 0.1f) for (float y = -0.6f; y <= 0.6f; y += 0.1f) { const float h = t.HeightAt(p.pos.x + x * p.radius, p.pos.y + y * p.radius); a = std::min(a, h); b = std::max(b, h); }
            Check(b - a < 0.15f, "pad is flat");
        }
        else if (p.type == MapPoi::Bog) { std::printf("  bog water %.2f m, soil %d\n", t.Sample(p.pos.x, p.pos.y).waterDepth, int(t.Sample(p.pos.x, p.pos.y).soil)); Check(t.Sample(p.pos.x, p.pos.y).waterDepth > 0.1f && t.Sample(p.pos.x, p.pos.y).soil == ESoil::Mud, "bog is wet mud"); }
        else if (p.type == MapPoi::Cliff) { const float drop = t.HeightAt(p.pos.x, p.pos.y) - t.HeightAt(p.pos.x, p.pos.y + 4.f); std::printf("  cliff drop %.1f m\n", drop); Check(drop > 9.f, "cliff to jump from"); }
    }
    // Rock: ledges with earth on them in the cliff, blocks at its foot with room to lie, none laid bare in the meadows.
    for (const MapPoi& p : pois)
    {
        if (p.type != MapPoi::Cliff) continue;
        const float foot = t.HeightAt(p.pos.x, p.pos.y + 12.f), top = t.HeightAt(p.pos.x, p.pos.y - 12.f);
        int ledge = 0, green = 0, stones = 0, badSeat = 0;
        for (float x = p.pos.x - 40.f; x < p.pos.x + 40.f; x += 0.5f)
            for (float y = p.pos.y - 8.f; y < p.pos.y + 14.f; y += 0.5f)
            {
                const TerrainSample c = t.Sample(x, y);
                if (c.height < foot + 2.5f || c.height > top - 2.5f || c.normal.z < 0.8f) continue;
                ++ledge; green += c.soil != ESoil::Bedrock;
            }
        for (const MapScatter& m : scatter)
        {
            if (m.type != MapScatter::Rock || std::fabs(m.pos.x - p.pos.x) > 50.f || std::fabs(m.pos.y - p.pos.y) > 20.f) continue;
            ++stones;
            const float r = 0.35f + 0.35f * m.scale;
            for (float a = 0.f; a < 6.f; a += 1.f) if (std::fabs(t.HeightAt(m.pos.x + r * std::cos(a), m.pos.y + r * std::sin(a)) - m.pos.z) > 0.8f) { ++badSeat; break; }
        }
        int bare = 0, meadowCells = 0;
        for (float x = -240.f; x < 240.f; x += 1.f)
            for (float v = -60.f; v < 80.f; v += 1.f)
            {
                const float y = 38.f * std::sin(x / 85.f) + v;
                bool other = std::fabs(x - p.pos.x) < 80.f && y < p.pos.y + 25.f;
                for (const MapPoi& q : pois) other |= q.type == MapPoi::StonyGround && std::hypot(x - q.pos.x, y - q.pos.y) < q.radius + 22.f;
                if (other) continue;
                ++meadowCells; bare += t.SoilAtDepth(x, y, 0.01f) == ESoil::Bedrock;
            }
        std::printf("  cliff: %.0f m2 of ledges, %.0f with earth; %d blocks, %d without room; bare rock in the meadows %d of %d\n", ledge * 0.25f, green * 0.25f, stones, badSeat, bare, meadowCells);
        Check(ledge > 200 && green > 80, "ledges in the cliff");
        Check(stones > 15 && badSeat <= stones / 10, "blocks at its foot");
        Check(bare == 0, "no bedrock in the meadows");
    }
    // Uneven ground: height range and steepness of the grassland in 20 m squares, prepared places left out.
    std::vector<float> range;
    int meadow = 0, steep = 0, impassable = 0;
    for (float y = -240.f; y < 240.f; y += 20.f)
        for (float x = -240.f; x < 240.f; x += 20.f)
        {
            if (std::fabs(y + 10.f - 38.f * std::sin((x + 10.f) / 85.f)) > 85.f) continue; // the mountains are steep anyway
            float a = 1e9f, b = -1e9f;
            int green = 0;
            for (float q = 0.f; q < 20.f; q += 2.f)
                for (float w = 0.f; w < 20.f; w += 2.f)
                {
                    const TerrainSample c = t.Sample(x + q, y + w);
                    a = std::min(a, c.height); b = std::max(b, c.height);
                    if (c.grass < 0.2f) continue;
                    ++green; ++meadow;
                    const float rise = std::hypot(t.HeightAt(x + q + 2.f, y + w) - c.height, t.HeightAt(x + q, y + w + 2.f) - c.height) * 0.5f;
                    steep += rise > 0.12f; impassable += rise > 0.5f;
                }
            if (green > 70) range.push_back(b - a);
        }
    std::sort(range.begin(), range.end());
    std::printf("  grassland: %zu squares of 20 m, height range %.1f / %.1f / %.1f m (10%%, median, 90%%); steeper than 12%%: %.0f%%, than 50%%: %.1f%%\n", range.size(),
        range[range.size() / 10], range[range.size() / 2], range[range.size() * 9 / 10], 100.f * steep / meadow, 100.f * impassable / meadow);
    Check(range[range.size() / 10] > 0.8f && range[range.size() / 2] > 1.8f, "hardly any flat grassland: there is always something to level");
    Check(impassable < meadow * 0.05f, "machines can still get about");
    const double m0 = t.TotalMass();
    double total = 0, worst = 0;
    Run(t, 240.f);
    float stream = 0.f;
    for (float y = -120.f; y < 40.f; y += 0.25f) { const TerrainSample q = t.Sample(-100.f, y); if (q.soil == ESoil::Gravel) stream = std::max(stream, q.waterDepth); }
    std::printf("  stream depth after 4 min %.2f m\n", stream);
    Check(stream > 0.12f && stream < 0.5f, "stream keeps flowing");    // Best of five 2 s windows: other programs on the machine only ever add time.
    double idle = 1e9;
    for (int q = 0; q < 5; ++q)
    {
        double window = 0;
        for (int k = 0; k < 60; ++k) { s = Ms(); t.Step(1.f / 30.f); const double e = Ms() - s; window += e; worst = std::max(worst, e); }
        total += window;
        idle = std::min(idle, window / 60);
    }
    std::vector<int> dirty;
    t.ConsumeDirtyChunks(dirty);
    int chunks = 0, soilChunks = 0;
    std::vector<uint32_t> versions;
    for (int c = 0; c < 32 * 32; ++c) versions.push_back(TerrainSoilVersion(t, c));
    for (int k = 0; k < 30; ++k) { t.Step(1.f / 30.f); t.ConsumeDirtyChunks(dirty); chunks += int(dirty.size()); }
    for (int c = 0; c < 32 * 32; ++c) soilChunks += TerrainSoilVersion(t, c) != versions[c];
    Check(soilChunks < 10, "idle world does not rebuild soil meshes");
    std::printf("  idle Step %.3f ms in the best window, %.3f mean, %.3f worst, %d water blocks awake, %d dirty chunks per s (%d with soil)\n", idle, total / 300, worst, t.AwakeWaterBlocks(), chunks, soilChunks);
    Check(idle < 0.5, "idle step under 0.5 ms");
    Check(std::fabs(t.TotalMass() - m0) < 1.0, "world is stable when left alone");

    // Four dozers pushing at 1.5 m/s with tracks compacting and slipping.
    total = worst = 0;
    double tool = 0, toolWorst = 0;
    size_t queued = 0, clodsMost = 0;
    const float px[4] = {-20, 20, 150, 200}, py[4] = {20, 45, 60, 80};
    for (int k = 0; k < 600; ++k)
    {
        s = Ms();
        for (int sub = 0; sub < 4; ++sub)
            for (int q = 0; q < 4; ++q)
            {
                const float x = px[q] + (k * 4 + sub) * 1.5f / 120.f, x0 = x - 1.5f / 120.f, z = t.HeightAt(x + 0.8f, py[q]) - 0.18f;
                EdgeStroke e;
                e.facing = Vec3(1, 0, 0); e.faceHeight = 1.2f;
                e.prevA = Vec3(x0, py[q] - 1.8f, z); e.prevB = Vec3(x0, py[q] + 1.8f, z);
                e.currA = Vec3(x, py[q] - 1.8f, z); e.currB = Vec3(x, py[q] + 1.8f, z);
                t.CutEdge(e);
                for (int w = 0; w < 6; ++w)
                {
                    const Vec3 c(x - 2.f - (w / 2) * 0.8f, py[q] + (w % 2 ? 1.f : -1.f), 0);
                    t.Compact(c, 0.35f, 60e3f, 1.f / 120.f);
                    t.Shear(c, 0.35f, Vec3(0.4f, 0, 0), 30e3f, 1.f / 120.f);
                }
            }
        const double e1 = Ms() - s;
        tool += e1; toolWorst = std::max(toolWorst, e1);
        s = Ms();
        t.Step(1.f / 30.f);
        const double e2 = Ms() - s;
        total += e2; worst = std::max(worst, e2);
        queued = std::max(queued, t.QueuedCells());
        clodsMost = std::max(clodsMost, t.Clods().size());
    }
    std::printf("  4 work areas: Step %.3f ms mean, %.3f worst; tool calls %.3f ms per 1/30 s (%.3f worst); queue up to %zu cells, up to %zu clods\n", total / 600, worst, tool / 600, toolWorst, queued, clodsMost);
    Check(total / 600 < 3.0, "step under 3 ms with 4 active work areas");
    std::vector<uint8_t> save;
    s = Ms(); t.Save(save); const double sv = Ms() - s;
    {
        s = Ms(); const auto later = t.SaveLater(); const double copy = Ms() - s;
        std::vector<uint8_t> second;
        t.SetHeight(500, 500, t.HeightAt(0.f, 0.f) + 3.f); // what happens after the copy does not reach the file
        later(second);
        std::printf("  copy for a save in the background %.1f ms\n", copy);
        Check(second == save, "a save packed later is the same file");
        t.Load(save.data(), save.size());
    }
    s = Ms(); const bool loaded = t.Load(save.data(), save.size());
    std::printf("  save %.0f ms, %zu KB; load %.0f ms\n", sv, save.size() / 1024, Ms() - s);
    Check(loaded, "world save loads");

    t.SetRain(30.f);
    Run(t, 60.f);
    total = worst = 0;
    for (int k = 0; k < 90; ++k) { s = Ms(); t.Step(1.f / 30.f); const double e = Ms() - s; total += e; worst = std::max(worst, e); }
    std::printf("  heavy rain over the whole map: Step %.2f ms mean, %.2f worst, %d water blocks awake\n", total / 90, worst, t.AwakeWaterBlocks());
    s = Ms();
    int hits = 0;
    for (int k = 0; k < 1000; ++k) hits += t.Raycast(Vec3(-200.f + 0.4f * k, 0, 90), Normalize(Vec3(0.5f, 0.6f, -0.25f)), 600.f).hit;
    std::printf("  long ray cast %.2f us, %d of 1000 hit\n", Ms() - s, hits);
}

// The earth on the ledges of the cliff and the mountains must stay when something disturbs it: a cell is only checked for
// stability once it is touched, so a map that lies still is no proof.
void TestCrags()
{
    std::printf("Crags\n");
    TerrainConfig cfg;
    Terrain t(cfg);
    std::vector<MapPoi> pois; std::vector<MapScatter> scatter;
    GetMapLayout(cfg, t, pois, scatter);
    Grid& g = t.Data();
    const std::vector<float> before = g.h;
    std::vector<int> cells;
    for (int i = 0; i < g.nx * g.ny; ++i)
    {
        const float x = g.origin.x + (i % g.nx) * g.cell, y = g.origin.y + (i / g.nx) * g.cell;
        bool in = std::fabs(y - 38.f * std::sin(x / 85.f)) > 105.f;
        for (const MapPoi& p : pois)
        {
            if (p.type == MapPoi::Cliff) in |= std::fabs(x - p.pos.x) < 60.f && std::fabs(y - p.pos.y) < 20.f;
            else if (p.type == MapPoi::GravelPit && std::hypot(x - p.pos.x, y - p.pos.y) < p.radius + 25.f) { in = false; break; } // a working face, meant to run
        }
        if (in) { cells.push_back(i); t.Refresh(i); }
    }
    for (int k = 0; k < 30 * 60 && t.QueuedCells() > 0; ++k) t.Step(1.f / 30.f);
    int moved = 0; double volume = 0.0;
    for (int i : cells) { const float d = std::fabs(g.h[i] - before[i]); if (d > 0.005f) { ++moved; volume += double(d) * g.cell * g.cell; } }
    std::printf("  %zu cells touched, %d moved by more than 5 mm, %.2f m3\n", cells.size(), moved, volume);
    Check(cells.size() > 100000 && t.QueuedCells() == 0, "everything was checked");
    Check(moved < 100, "the ledges keep their earth");
}

// Without an argument everything runs; "test.exe 0 4" runs every fourth test from the first, to split the suite.
int main(int argc, char** argv)
{
    void (*const tests[])() = {TestPush, TestBucket, TestSlopes, TestSlab, TestTraffic, TestGrass, TestShearFracture,
        TestGrains, TestWater, TestDeepWater, TestSaveLoad, TestWorld, TestCrags};
    const int first = argc > 2 ? std::atoi(argv[1]) : 0, step = argc > 2 ? std::max(1, std::atoi(argv[2])) : 1;
    for (int i = first; i < int(sizeof(tests) / sizeof(tests[0])); i += step) tests[i]();
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
