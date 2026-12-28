// The material engine: each of the eight materials alone, then in the ground: dug, carried, dumped and compacted.
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test soil -Dirs Soil,Terrain,Physics
#include "IPhysics.h"
#include "Soil/SoilModel.h"
#include "Terrain/TerrainImpl.h"
#include "Terrain/ToolSurfaces.h"

#include <cstdio>
#include <limits>

using namespace terra;

namespace
{
int failed = 0;
void Check(bool ok, const char* what) { if (!ok) ++failed; std::printf("    %s %s\n", ok ? "ok  " : "FAIL", what); }
constexpr float kDeg = 180.f / kPi;
const char* const kName[kSoilConditionCount] = {"dry earth", "wet earth", "clay", "sand", "gravel", "fragmented rock", "mud", "compacted earth"};
SoilState State(ESoilCondition c) { return GetSoilModel().condition[int(c)]; }
SoilResponse At(ESoilCondition c) { return EvaluateSoil(State(c)); }

std::unique_ptr<Terrain> Ground(int cells, ESoil soil, float moisture, float compaction)
{
    TerrainConfig c;
    c.cellsX = c.cellsY = cells;
    c.flat = true;
    auto t = std::make_unique<Terrain>(c);
    Grid& g = t->Data();
    for (int i = 0; i < g.nx * g.ny; ++i)
    {
        Column k;
        k.rock = -4.f;
        k.bank[0] = 4.f;
        k.bankSoil[0] = uint8_t(soil);
        g.col[i] = k; g.comp[i] = compaction; g.moisture[i] = moisture; g.grass[i] = 0; g.water[i] = 0.f;
        t->Refresh(i);
    }
    return t;
}
void Settle(ITerrain& t, float seconds) { for (int k = 0; k < int(seconds * 30.f); ++k) t.Step(1.f / 30.f); }
double SolidVolume(Terrain& t) { double v = 0; const Grid& g = t.Data(); for (float h : g.h) v += h; return v * g.cell * g.cell; }

// ---- the numbers of one material ----
void Alone(ESoilCondition c)
{
    const SoilState s = State(c);
    const SoilResponse r = At(c);
    std::printf("%s\n    %.0f kg/m3, cohesion %.1f kPa, friction %.0f deg, repose %.0f deg, shear at 50 kPa %.1f kPa, penetration at 0.2 m %.0f kPa\n",
        kName[int(c)], r.density, r.cohesion / 1000.f, r.friction * kDeg, r.repose * kDeg, r.ShearStrength(50e3f) / 1000.f, r.Penetration(0.2f) / 1000.f);
    ESoilCondition named{};
    Check(SoilConditionOf(s.soil, s.moisture, s.compaction, named) && named == c, "its example is recognised by name");
    const float loose = EvaluateSoil(s.soil, s.moisture, 0.f).density, dense = EvaluateSoil(s.soil, s.moisture, 1.f).density;
    const SoilMaterial& m = GetSoilModel().material[int(s.soil)];
    Check(loose < m.density && dense >= m.density, "loose is lighter and compacted at least as heavy as undisturbed");
    Check(std::fabs(EvaluateSoil(s.soil, s.moisture, NaturalCompaction(s.soil)).density - m.density) < 1.f, "natural compaction gives the undisturbed density");
    bool finite = true, firmer = true, continuous = true;
    SoilResponse last;
    for (int w = 0; w <= 40; ++w)
    {
        for (int k = 0; k <= 20; ++k)
        {
            const SoilResponse a = EvaluateSoil(s.soil, w / 40.f, k / 20.f);
            finite = finite && std::isfinite(a.density + a.cohesion + a.friction + a.repose + a.Penetration(1.f)) && a.density > 0.f && a.cohesion >= 0.f && a.friction > 0.f && a.repose > 0.f;
            if (k > 0) firmer = firmer && a.ShearStrength(50e3f) >= last.ShearStrength(50e3f) && a.Penetration(0.2f) >= last.Penetration(0.2f) && a.density >= last.density;
            last = a;
        }
        if (w > 0)
        {
            const float a = EvaluateSoil(s.soil, (w - 1) / 40.f, 0.5f).ShearStrength(50e3f), b = EvaluateSoil(s.soil, w / 40.f, 0.5f).ShearStrength(50e3f);
            continuous = continuous && std::fabs(a - b) < 0.25f * std::max(a, b);
        }
    }
    Check(finite, "every state gives usable values");
    Check(firmer, "compaction never weakens it");
    Check(continuous, "strength changes with water without jumps");
    Check(r.ShearStrength(100e3f) > r.ShearStrength(20e3f) && r.Penetration(0.5f) > r.Penetration(0.f), "stronger under load and deeper down");
}

void Between()
{
    std::printf("How they compare\n");
    using C = ESoilCondition;
    const auto shear = [](C c) { return At(c).ShearStrength(50e3f); };
    const auto push = [](C c) { return At(c).Penetration(0.2f); };
    Check(shear(C::WetEarth) < 0.8f * shear(C::DryEarth), "wet earth is weaker than dry earth");
    Check(shear(C::PackedEarth) > 1.1f * shear(C::DryEarth) && push(C::PackedEarth) > 1.8f * push(C::DryEarth), "compacted earth is stronger and much harder to penetrate");
    Check(At(C::PackedEarth).density > At(C::DryEarth).density * 1.1f, "compacted earth is denser");
    bool weakest = true;
    for (int c = 0; c < kSoilConditionCount; ++c) if (c != int(C::Mud)) weakest = weakest && shear(C::Mud) < shear(C(c)) && push(C::Mud) < push(C(c));
    Check(weakest, "mud is the weakest of all and the easiest to penetrate");
    const SoilState clay = State(C::Clay);
    Check(EvaluateSoil(ESoil::Clay, 0.05f, clay.compaction).cohesion > 10.f * At(C::Sand).cohesion, "clay holds by cohesion, sand hardly");
    Check(EvaluateSoil(ESoil::Clay, 0.9f, clay.compaction).cohesion < 0.35f * EvaluateSoil(ESoil::Clay, 0.1f, clay.compaction).cohesion, "soaked clay loses most of its cohesion");
    Check(EvaluateSoil(ESoil::Sand, 0.3f, 0.3f).cohesion > 3.f * EvaluateSoil(ESoil::Sand, 0.f, 0.3f).cohesion && EvaluateSoil(ESoil::Sand, 1.f, 0.3f).cohesion < EvaluateSoil(ESoil::Sand, 0.3f, 0.3f).cohesion, "damp sand holds together, dry and drowned sand does not");
    Check(std::fabs(EvaluateSoil(ESoil::Gravel, 1.f, 0.4f).ShearStrength(50e3f) / EvaluateSoil(ESoil::Gravel, 0.f, 0.4f).ShearStrength(50e3f) - 1.f) < 0.12f, "water hardly changes gravel");
    Check(At(C::Rubble).friction > At(C::Gravel).friction && At(C::Rubble).repose > At(C::Gravel).repose && push(C::Rubble) > push(C::Gravel), "fragmented rock interlocks better than gravel");
    Check(PackedCompaction(ESoil::Topsoil, 0.9f, 200e3f) < 0.6f * PackedCompaction(ESoil::Topsoil, 0.2f, 200e3f) && PackedCompaction(ESoil::Topsoil, 0.2f, 300e3f) > PackedCompaction(ESoil::Topsoil, 0.2f, 50e3f), "rollers pack more with more pressure, and badly in wet earth");
}

// ---- the same material through a whole job ----
void Job(ESoilCondition c)
{
    const SoilState s = State(c);
    std::printf("%s: dig, carry, dump, compact\n", kName[int(c)]);
    auto t = Ground(129, s.soil, s.moisture, s.compaction);
    const double m0 = t->TotalMass();
    // Dig with a 2 m bucket.
    EdgeStroke e;
    e.facing = Vec3(1, 0, 0); e.faceHeight = 0.8f; e.capacity = 3.f;
    SoilLoad load;
    double v0 = SolidVolume(*t), bank = 0;
    for (int k = 0; k < 240; ++k)
    {
        const float x = -10.f + k * 0.02f;
        e.prevA = Vec3(x, -1, -0.2f); e.prevB = Vec3(x, 1, -0.2f); e.currA = Vec3(x + 0.02f, -1, -0.2f); e.currB = Vec3(x + 0.02f, 1, -0.2f);
        e.capacity = 3.f - load.Total();
        const EdgeResult r = t->CutEdge(e);
        const float a = load.Total(), b = r.picked.Total();
        if (a + b > 0.f) load.moisture = (load.moisture * a + r.picked.moisture * b) / (a + b);
        for (int q = 0; q < kSoilCount; ++q) load.volume[q] += r.picked.volume[q];
    }
    const double carried = load.Mass();
    Check(load.Total() > 0.5f && std::fabs(t->TotalMass() + carried - m0) < 1e-4 * carried + 0.5, "digging moves mass from the ground to the bucket, none is lost");
    bank = carried / GetSoilModel().material[int(s.soil)].density;
    Check(std::fabs(load.Total() / bank - GetSoilModel().material[int(s.soil)].swell) < 0.01, "in the bucket it takes its loose volume");
    (void)v0;
    // Dump on rock, where it can be measured.
    auto r = Ground(129, s.soil, s.moisture, s.compaction);
    Grid& g = r->Data();
    for (int i = 0; i < g.nx * g.ny; ++i) { Column k; k.rock = 0.f; g.col[i] = k; g.comp[i] = 1.f; r->Refresh(i); }
    const double base = r->TotalMass(), flat = SolidVolume(*r);
    SoilLoad much = load;
    const float scale = 12.f / load.Total();
    for (float& v : much.volume) v *= scale;
    r->Deposit(Vec3(0, 0, 1.f), 0.8f, much);
    Settle(*r, 40.f);
    Check(std::fabs(r->TotalMass() - base - much.Mass()) < 1e-4 * much.Mass() + 0.5, "dumping puts all of its mass back");
    const double heap = SolidVolume(*r) - flat;
    float peak = 0.f, reach = 0.f;
    for (int y = 0; y < g.ny; ++y) for (int x = 0; x < g.nx; ++x)
    {
        const float h = g.h[y * g.nx + x];
        peak = std::max(peak, h);
        if (h > 0.05f) reach = std::max(reach, std::hypot(g.origin.x + x * g.cell, g.origin.y + y * g.cell));
    }
    const float steep = std::atan(peak / reach) * kDeg, repose = EvaluateSoil(s.soil, much.moisture, 0.f).repose * kDeg;
    std::printf("    heap of %.1f m3: %.2f m high, slope %.0f deg (repose %.0f)\n", heap, peak, steep, repose);
    Check(std::fabs(heap / much.Total() - 1.0) < 0.05, "the heap has the volume of the load");
    Check(steep < repose + 4.f && steep > 0.45f * repose, "the heap rests near its angle of repose");
    // Roll it.
    const double before = SolidVolume(*r), mass = r->TotalMass();
    float loosest = 1.f;
    for (int pass = 0; pass < 8; ++pass)
        for (float y = -5.f; y <= 5.f; y += 0.4f) for (float x = -5.f; x <= 5.f; x += 0.4f) r->Compact(Vec3(x, y, 0.f), 0.45f, 300e3f, 0.1f);
    const int mid = (g.ny / 2) * g.nx + g.nx / 2;
    loosest = g.comp[mid];
    const double after = SolidVolume(*r) - flat;
    std::printf("    rolled: compaction %.2f, volume %.2f -> %.2f m3, mass error %.3f kg\n", loosest, before - flat, after, r->TotalMass() - mass);
    Check(std::fabs(r->TotalMass() - mass) < 1e-4 * much.Mass() + 0.5, "rolling keeps its mass");
    Check(after < heap && std::fabs(r->TotalMass() - base - much.Mass()) < 1.0, "rolling makes it smaller, not lighter");
    Check(loosest > 0.8f * PackedCompaction(s.soil, much.moisture, 300e3f), "it reaches the compaction the pressure allows");
}

void Tools()
{
    std::printf("Tools and wheels feel the state\n");
    const auto cut = [](ESoilCondition c)
    {
        EdgeResult r;
        r.cutDepth = 0.2f; r.soil = State(c).soil; r.moisture = State(c).moisture;
        return ComputeCuttingForce(r, 1.f, 1.f, 0.5f);
    };
    const auto pull = [](ESoilCondition c)
    {
        TractionInput in;
        in.normalLoad = 40e3f; in.width = 0.5f; in.length = 0.5f; in.surfaceSpeed = 2.f; in.forwardSpeed = 1.f; in.lugFactor = 1.4f;
        in.ground.soil = State(c).soil; in.ground.moisture = State(c).moisture; in.ground.compaction = State(c).compaction;
        return ComputeTraction(in);
    };
    using C = ESoilCondition;
    for (int c = 0; c < kSoilConditionCount; ++c) std::printf("    %-16s cut %.1f kN/m, pull %.1f kN, sinks %.2f m\n", kName[c], cut(C(c)) / 1000.f, pull(C(c)).longitudinal / 1000.f, pull(C(c)).sinkage);
    Check(cut(C::Clay) > 2.f * cut(C::Sand) && cut(C::Mud) < cut(C::DryEarth), "clay costs more force than sand, mud less than dry earth");
    Check(pull(C::PackedEarth).longitudinal > pull(C::WetEarth).longitudinal && pull(C::WetEarth).longitudinal > pull(C::Mud).longitudinal, "compacted earth pulls better than wet earth, mud worst");
    Check(pull(C::Mud).sinkage > 2.f * pull(C::PackedEarth).sinkage, "wheels sink in mud, not in compacted earth");
}

// Layers: the tool meets them in order, and rain turns one state into the other.
void Layers()
{
    std::printf("Layers and weather\n");
    TerrainConfig cfg;
    cfg.cellsX = cfg.cellsY = 65; cfg.flat = true;
    Terrain t(cfg);
    Grid& g = t.Data();
    const ESoil order[4] = {ESoil::Topsoil, ESoil::Sand, ESoil::Clay, ESoil::Gravel};
    for (int i = 0; i < g.nx * g.ny; ++i)
    {
        Column c;
        c.rock = -2.f;
        for (int k = 0; k < 4; ++k) { c.bank[k] = 0.5f; c.bankSoil[k] = uint8_t(order[k]); }
        g.col[i] = c; g.moisture[i] = 0.1f; g.comp[i] = 0.45f; g.grass[i] = 0;
        t.Refresh(i);
    }
    bool ordered = true;
    for (int k = 0; k < 4; ++k) ordered = ordered && t.SoilAtDepth(0, 0, 0.25f + 0.5f * k) == order[k];
    Check(ordered && t.SoilAtDepth(0, 0, 2.3f) == ESoil::Bedrock, "four layers over bedrock, in order");
    EdgeStroke e;
    e.facing = Vec3(1, 0, 0); e.faceHeight = 2.f; e.capacity = 50.f;
    e.prevA = Vec3(-2, -1, -1.25f); e.prevB = Vec3(-2, 1, -1.25f); e.currA = Vec3(-1.9f, -1, -1.25f); e.currB = Vec3(-1.9f, 1, -1.25f);
    const double m0 = t.TotalMass();
    const EdgeResult r = t.CutEdge(e);
    const float* v = r.picked.volume;
    Check(v[int(ESoil::Topsoil)] > 0.f && v[int(ESoil::Sand)] > 0.f && v[int(ESoil::Clay)] > 0.f && v[int(ESoil::Gravel)] == 0.f, "a cut through three layers brings up exactly those three");
    Check(std::fabs(t.TotalMass() + r.picked.Mass() - m0) < 0.5, "and their mass adds up");

    ESoilCondition named{};
    const TerrainSample dry = t.Sample(4, 4);
    Check(SoilConditionOf(dry.soil, dry.moisture, dry.compaction, named) && named == ESoilCondition::DryEarth, "dry earth before the rain");
    const double kg = t.TotalMass();
    t.SetRain(60.f);
    Settle(t, 360.f); // the earth drinks about 0.24 mm/s, whatever falls on it
    const TerrainSample wet = t.Sample(4, 4);
    Check(SoilConditionOf(wet.soil, wet.moisture, wet.compaction, named) && named == ESoilCondition::WetEarth && std::fabs(t.TotalMass() - kg) < 0.5, "wet earth after it, with the same solid mass");
    Check(EvaluateSoil(wet.soil, wet.moisture, wet.compaction).ShearStrength(50e3f) < EvaluateSoil(dry.soil, dry.moisture, dry.compaction).ShearStrength(50e3f), "and it is weaker");
}

// Grains that leave the map must not stop the game, and their mass stays.
void Border()
{
    std::printf("Digging at the edge of the map\n");
    bool kept = true;
    for (int side = 0; side < 4; ++side)
    {
        TerrainConfig cfg;
        cfg.cellsX = cfg.cellsY = 65; cfg.flat = true;
        std::unique_ptr<ITerrain> t = CreateTerrain(cfg);
        EnableGrains(*t);
        const Vec3 out(side == 0 ? 1.f : side == 1 ? -1.f : 0.f, side == 2 ? 1.f : side == 3 ? -1.f : 0.f, 0.f);
        const double m0 = t->TotalMass();
        SoilLoad sand;
        sand.volume[int(ESoil::Sand)] = 0.3f; sand.moisture = 0.05f;
        static_cast<Terrain&>(*t).PourFrom(out * 8.6f + Vec3(0.f, 0.f, 1.5f), 0.4f, out * 3.f, sand);
        Settle(*t, 20.f);
        kept = kept && std::fabs(t->TotalMass() - m0 - sand.Mass()) < 1.0;
    }
    Check(kept, "soil thrown over any of the four edges is kept");
}

void Settings()
{
    std::printf("Configuration\n");
    const SoilModel before = GetSoilModel();
    std::string why;
    Check(CheckSoilModel(before, &why), "the default values are accepted");
    const auto refused = [&](void (*spoil)(SoilModel&)) { SoilModel m = before; spoil(m); return !SetSoilModel(m, &why) && !why.empty(); };
    Check(refused([](SoilModel& m) { m.material[1].density = -5.f; }) && refused([](SoilModel& m) { m.material[2].swell = 0.5f; })
          && refused([](SoilModel& m) { m.material[0].cohesion = std::numeric_limits<float>::quiet_NaN(); }) && refused([](SoilModel& m) { m.material[3].cohesionDense = 0.1f; })
          && refused([](SoilModel& m) { m.material[0].grain[0][0] = 0.9f; }), "impossible values are refused with a reason");
    SoilModel m = before;
    m.material[int(ESoil::Sand)].density = 2000.f;
    m.material[int(ESoil::Sand)].repose = 20.f;
    {
        Terrain t(TerrainConfig{65, 65, 0.25f, 1, true});
        Check(!SetSoilModel(m, &why), "not changed under a running terrain");
    }
    Check(SetSoilModel(m, &why), "changed when none is running");
    SoilLoad one;
    one.volume[int(ESoil::Sand)] = 1.f;
    {
        Terrain t(TerrainConfig{65, 65, 0.25f, 1, true});
        const double a = t.TotalMass();
        t.Deposit(Vec3(0, 0, 0.5f), 0.5f, one);
        Settle(t, 5.f);
        Check(std::fabs(one.Mass() - 2000.f / m.material[int(ESoil::Sand)].swell) < 0.5f && std::fabs(t.TotalMass() - a - one.Mass()) < 0.5, "the next terrain uses the new values");
    }
    Check(std::fabs(EvaluateSoil(ESoil::Sand, 0.f, 0.f).repose * kDeg - 20.f) < 0.1f, "and so does the strength");
    Check(SetSoilModel(before), "restored");
}
} // namespace

int main()
{
    for (int c = 0; c < kSoilConditionCount; ++c) Alone(ESoilCondition(c));
    Between();
    for (int c = 0; c < kSoilConditionCount; ++c) Job(ESoilCondition(c));
    Tools();
    Layers();
    Border();
    Settings();
    std::printf("%d failed\n", failed);
    return failed ? 1 : 0;
}