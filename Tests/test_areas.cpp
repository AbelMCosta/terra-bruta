// The digging areas of the generated world: what lies in them, how they stay after rain and sun, and what the same
// bucket pass does in each. Four parts, which -Parts 4 runs side by side.
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test areas -Dirs Terrain,Physics,Vehicle
#include "IVehicle.h"
#include "Terrain/TerrainImpl.h"
#include "Terrain/ToolSurfaces.h"

#include <cstdio>
#include <cstdlib>

using namespace terra;

namespace
{
int failed = 0;
void Check(bool ok, const char* what) { std::printf("    %s %s\n", ok ? "ok  " : "FAIL", what); failed += !ok; }

struct Want { MapPoi::Type type; const char* name; ESoil soil; float moistLo, moistHi, depthLo, depthHi, passable; };
const Want kWant[] = {
    {MapPoi::WetGround, "wet clay", ESoil::Clay, 0.68f, 0.9f, 2.f, 9.f, 0.9f},
    {MapPoi::DryGround, "dry earth", ESoil::Topsoil, 0.03f, 0.12f, 1.5f, 9.f, 0.95f},
    {MapPoi::SandGround, "sand", ESoil::Sand, 0.02f, 0.12f, 3.f, 9.f, 0.95f},
    {MapPoi::GravelPit, "gravel pit", ESoil::Gravel, 0.02f, 0.12f, 4.f, 12.f, 0.5f},
    {MapPoi::StonyGround, "stony", ESoil::Topsoil, 0.12f, 0.28f, 0.15f, 1.2f, 0.75f},
};
const Want& WantOf(MapPoi::Type t) { for (const Want& w : kWant) if (w.type == t) return w; return kWant[0]; }

struct Survey { float own = 0, moist = 0, depth = 0, passable = 0, wet = 0; };
Survey Look(const ITerrain& t, const MapPoi& p, ESoil soil)
{
    Survey s;
    int n = 0;
    for (float y = -p.radius; y <= p.radius; y += 1.f)
        for (float x = -p.radius; x <= p.radius; x += 1.f)
        {
            if (std::hypot(x, y) > 0.7f * p.radius) continue;
            const float px = p.pos.x + x, py = p.pos.y + y;
            const TerrainSample q = t.Sample(px, py);
            ++n;
            s.own += q.soil == soil;
            s.moist += q.moisture;
            s.wet += q.waterDepth > 0.01f;
            float d = 0.f;
            while (d < 12.f && t.SoilAtDepth(px, py, d) != ESoil::Bedrock) d += 0.05f;
            s.depth += d;
            // Over the length of a machine: 20 degrees is the most a truck climbs on soft ground.
            const float rise = std::hypot(t.HeightAt(px + 2.f, py) - t.HeightAt(px - 2.f, py), t.HeightAt(px, py + 2.f) - t.HeightAt(px, py - 2.f)) / 4.f;
            s.passable += rise < 0.36f;
        }
    s.own /= n; s.moist /= n; s.depth /= n; s.passable /= n; s.wet /= n;
    return s;
}

void Ground(const Terrain& t, const std::vector<MapPoi>& pois)
{
    std::printf("What lies in the areas\n");
    int count[2] = {};
    for (const MapPoi& p : pois)
    {
        if (p.type < MapPoi::WetGround) continue;
        const Want& w = WantOf(p.type);
        const Survey s = Look(t, p, w.soil);
        std::printf("  %-10s at %4.0f,%4.0f r %.0f: own soil %3.0f %%, moisture %.2f, bedrock %.2f m deep, passable %3.0f %%, puddles %2.0f %%\n", w.name, p.pos.x, p.pos.y, p.radius,
            100 * s.own, s.moist, s.depth, 100 * s.passable, 100 * s.wet);
        Check(s.own > 0.8f, "its own soil on top");
        Check(s.moist > w.moistLo && s.moist < w.moistHi, "moisture of its kind");
        Check(s.depth > w.depthLo && s.depth < w.depthHi, "depth of soil");
        Check(s.passable > w.passable, "a machine can drive in it");
        // Slope on the best straight way in from 12 m outside: at least one good entrance.
        float best = 1e9f;
        for (int a = 0; a < 24; ++a)
        {
            const float c = std::cos(a * kPi / 12), q = std::sin(a * kPi / 12);
            float worst = 0.f;
            for (float d = 0.f; d < p.radius + 12.f; d += 1.f)
                worst = std::max(worst, std::fabs(t.HeightAt(p.pos.x + c * (d + 3.f), p.pos.y + q * (d + 3.f)) - t.HeightAt(p.pos.x + c * d, p.pos.y + q * d)) / 3.f);
            best = std::min(best, worst);
        }
        std::printf("      steepest 3 m on the best way in: %.0f %%\n", 100 * best);
        Check(best < 0.36f, "a way in for machines");
        if (p.type == MapPoi::WetGround) { ++count[0]; Check(s.wet > 0.02f && s.wet < 0.45f, "has puddles, is no pond"); }
        if (p.type == MapPoi::DryGround) ++count[1];
    }
    Check(count[0] >= 2 && count[1] >= 2, "two wet and two dry places");
}

void Weather()
{
    // The same layout at half size: the water of the full map takes minutes to simulate for an hour.
    std::printf("Four minutes of heavy rain, then an hour of play\n");
    TerrainConfig half;
    half.cellsX = half.cellsY = 1025;
    Terrain t(half);
    std::vector<MapPoi> pois;
    std::vector<MapScatter> scatter;
    GetMapLayout(half, t, pois, scatter);
    const Grid& g = t.Data();
    double grass[3] = {};
    int cells = 0;
    std::vector<float> first = g.moisture;
    const double mass = t.TotalMass();
    const auto water = [&] { double v = 0; for (int i = 0; i < g.nx * g.ny; ++i) v += g.water[i] + g.moisture[i] * kSoilStorage; return v * g.cell * g.cell; };
    const double before = water() + t.WaterLost();
    for (int k = 0; k < 600; ++k) t.Step(0.1f);
    std::printf("  a minute left alone: %.4f m3 of water unaccounted\n", water() + t.WaterLost() - before);
    Check(std::fabs(water() + t.WaterLost() - before) < 2.0, "ground water is in the balance");
    t.SetRain(40.f);
    for (int k = 0; k < 2400; ++k) t.Step(0.1f);
    std::printf("  after the rain:");
    for (const MapPoi& p : pois) if (p.type >= MapPoi::WetGround) { const Want& w = WantOf(p.type); std::printf("  %s %.2f", w.name, Look(t, p, w.soil).moist); }
    std::printf("\n");
    t.SetRain(0.f);
    for (int k = 0; k < 36000; ++k) t.Step(0.1f);
    for (const MapPoi& p : pois)
    {
        if (p.type < MapPoi::WetGround) continue;
        const Want& w = WantOf(p.type);
        const Survey s = Look(t, p, w.soil);
        std::printf("  %-10s moisture %.2f, puddles %2.0f %%\n", w.name, s.moist, 100 * s.wet);
        Check(s.moist > w.moistLo - 0.02f && s.moist < w.moistHi + 0.04f, "same character an hour later");
        if (p.type == MapPoi::WetGround) Check(s.wet > 0.02f && s.wet < 0.6f, "puddles stand, no lake");
    }
    double diff = 0;
    for (int i = 0; i < g.nx * g.ny; ++i) if (g.grass[i] > 60 && g.water[i] <= 0.f) { ++cells; grass[0] += g.moisture[i] < 0.2f; grass[1] += g.moisture[i] > 0.36f; diff += std::fabs(g.moisture[i] - first[i]); }
    std::printf("  grassland: %.0f %% drier than 0.2, %.0f %% wetter than 0.36, mean change %.3f\n", 100 * grass[0] / cells, 100 * grass[1] / cells, diff / cells);
    Check(grass[0] > 0.08 * cells && grass[1] > 0.08 * cells && diff / cells < 0.06, "the rest of the map varies and comes back too");
    Check(std::fabs(t.TotalMass() - mass) < 1.0, "weather moves no soil");
}

// A new game begins with its water at rest: the wet ground beside the depot once let go a wave of 30 cm over the road.
void NewGame()
{
    std::printf("The first half minute of a new game\n");
    Terrain t((TerrainConfig()));
    const Grid& g = t.Data();
    const std::vector<float> first = g.water;
    std::vector<MapPoi> pois;
    std::vector<MapScatter> scatter;
    GetMapLayout(TerrainConfig(), t, pois, scatter);
    std::vector<float> most = first;
    for (int k = 1; k <= 1800; ++k)
    {
        t.Step(1.f / 60.f);
        if (k % 15 == 0) for (size_t i = 0; i < most.size(); ++i) most[i] = std::max(most[i], g.water[i]);
    }
    float up = 0.f, flooded = 0.f;
    for (size_t i = 0; i < most.size(); ++i)
    {
        up = std::max(up, most[i] - first[i]);
        flooded += (first[i] <= 0.f && most[i] > 0.05f) * g.cell * g.cell;
    }
    int puddles = 0;
    for (const MapPoi& p : pois) if (p.type == MapPoi::WetGround) puddles += Look(t, p, WantOf(p.type).soil).wet > 0.02f;
    std::printf("  water rises by %.2f m at most, %.0f m2 of dry ground under more than 5 cm, %d wet places with puddles\n", up, flooded, puddles);
    Check(up < 0.12f && flooded < 40.f, "no wave runs over the map");
    Check(puddles >= 2, "the wet places keep their puddles");
}

struct Dig { float fill, force, work, sink, rut, wall, stones; double mass; };
// The most even 14 m strip of an area without puddles; `firm`: where a driver would work, out of the soaked hollows.
Vec3 Strip(const ITerrain& t, const MapPoi& p, ESoil soil, float& yaw, bool firm = false)
{
    float best = 1e9f;
    Vec3 at = p.pos;
    yaw = 0.f;
    for (float y = -0.55f; y <= 0.55f; y += 0.11f)
        for (float x = -0.55f; x <= 0.55f; x += 0.11f)
            for (int a = 0; a < 8; ++a)
            {
                const float px = p.pos.x + x * p.radius, py = p.pos.y + y * p.radius, c = std::cos(a * kPi / 4), s = std::sin(a * kPi / 4);
                float lo = 1e9f, hi = -1e9f, bad = 0.f;
                for (float d = -5.f; d <= 9.f; d += 1.f)
                    for (float e = -1.5f; e <= 1.5f; e += 1.5f)
                    {
                        const TerrainSample q = t.Sample(px + c * d - s * e, py + s * d + c * e);
                        lo = std::min(lo, q.height); hi = std::max(hi, q.height);
                        bad += (q.soil != soil) * 0.05f + (q.waterDepth > 0.005f) * 0.3f + (firm ? 0.2f * std::max(0.f, q.moisture - 0.65f) : 0.f);
                    }
                if (hi - lo + bad < best) { best = hi - lo + bad; at = Vec3(px, py, t.HeightAt(px, py)); yaw = a * kPi / 4; }
            }
    return at;
}

Dig Pass(const MapPoi& p, const Want& w, bool grains)
{
    Terrain t((TerrainConfig()));
    if (grains) EnableGrains(t);
    auto physics = CreatePhysics(t);
    float yaw = 0.f;
    const Vec3 at = Strip(t, p, w.soil, yaw, true);
    auto v = CreateVehicle(EVehicle::WheelLoader, *physics, at, yaw);
    const auto run = [&](float s, const VehicleInput& in, auto&& each) { v->SetInput(in); for (int k = 0; k < int(s * 60.f); ++k) { physics->Tick(1.f / 60.f); each(); } };
    const auto none = [] {};
    const auto tool = [](float lift, float tilt, float drive) { VehicleInput in; in.throttle = drive; in.hydraulic[0] = lift; in.hydraulic[1] = tilt; return in; };
    run(1.f, VehicleInput(), none);
    Dig r = {};
    const double mass = t.TotalMass() + v->Load().Mass();
    // Level the bucket on the ground, edge a little down, push into the ground, curl and lift.
    run(1.2f, tool(-1.f, -0.75f, 0.f), none);
    double sum = 0, work = 0; int n = 0;
    float first = 0.f;
    size_t stones = 0;
    run(4.f, tool(0.f, 0.f, 0.7f), [&]
    {
        const VehicleTelemetry m = v->Telemetry();
        r.force = std::max(r.force, m.bladeForce); sum += m.bladeForce; ++n;
        // Work for the first cubic metre: later every bucket pushes a heap and the ground matters less.
        if (first < 1.f) { work += m.bladeForce * std::max(0.f, m.speed) / 60.f; first = v->Load().Total(); }
        size_t big = 0;
        for (const Clod& c : t.Clods()) big += c.radius > 0.05f && c.soil == ESoil::Gravel;
        stones = std::max(stones, big);
    });
    run(2.2f, tool(0.35f, 0.8f, 0.4f), none);
    run(1.5f, tool(0.8f, 0.f, -0.6f), none);
    r.fill = v->Load().Total();
    r.force = float(sum / n);
    r.work = float(work / std::max(first, 0.05f));
    r.stones = float(stones);
    r.mass = t.TotalMass() + v->Load().Mass() - mass;
    return r;
}

// Same tyre, 3 passes; and a wall cut straight down 1.2 m, left alone for 8 s.
void Rut(const MapPoi& p, const Want& w, Dig& r)
{
    const Terrain natural((TerrainConfig()));
    Terrain t((TerrainConfig()));
    float yaw;
    const Vec3 at = Strip(t, p, w.soil, yaw);
    const float c = std::cos(yaw), s = std::sin(yaw);
    float before = 0.f, after = 0.f;
    for (float d = 1.f; d <= 5.f; d += 0.5f) before += t.HeightAt(at.x + c * d, at.y + s * d) / 9.f;
    // Under the wheel, and what is left later: soaked clay closes behind it.
    float under = 0.f;
    int n = 0;
    for (int pass = 0; pass < 3; ++pass)
        for (float d = 0.f; d <= 6.f; d += 0.02f) { const Vec3 at2(at.x + c * d, at.y + s * d, 0.f); const float h = natural.HeightAt(at2.x, at2.y); t.Compact(at2, 0.35f, 250e3f, 1.f / 120.f); if (pass == 2 && d > 1.f) { under += h - t.HeightAt(at2.x, at2.y); ++n; } if (int(d * 50) % 4 == 0) t.Step(1.f / 30.f); }
    for (float d = 1.f; d <= 5.f; d += 0.5f) after += t.HeightAt(at.x + c * d, at.y + s * d) / 9.f;
    r.rut = before - after;
    r.sink = under / n;
    Terrain q((TerrainConfig()));
    const double mass = q.TotalMass();
    const float top = q.HeightAt(at.x, at.y);
    double taken = 0.0;
    for (float z = 0.15f; z <= 1.21f; z += 0.15f)
        for (float d = -2.f; d < 2.f; d += 0.05f)
        {
            EdgeStroke e;
            const auto edge = [&](float x, float side) { return Vec3(at.x + c * x - s * side, at.y + s * x + c * side, top - z); };
            e.prevA = edge(d, -1.5f); e.prevB = edge(d, 1.5f); e.currA = edge(d + 0.05f, -1.5f); e.currB = edge(d + 0.05f, 1.5f);
            e.facing = Vec3(c, s, 0.f);
            e.faceHeight = 1.5f; e.capacity = 50.f;
            taken += q.CutEdge(e).picked.Mass();
        }
    for (int k = 0; k < 240; ++k) q.Step(1.f / 30.f);
    // Steepest metre of the two long walls, in the middle of the trench.
    float steep = 0.f;
    for (float x = -1.f; x <= 1.f; x += 0.25f)
        for (float side = -4.f; side <= 3.f; side += 0.25f)
        {
            const auto h = [&](float e) { return q.HeightAt(at.x + c * x - s * e, at.y + s * x + c * e); };
            steep = std::max(steep, std::fabs(h(side + 0.5f) - h(side)) / 0.5f);
        }
    r.wall = std::atan(steep) * 180.f / kPi;
    r.mass = std::max(std::fabs(r.mass), std::fabs(q.TotalMass() + taken - mass));
}

void SameJob(const std::vector<MapPoi>& pois, bool grains)
{
    std::printf("The same loader pass, tyre and trench in each area%s\n", grains ? ", with grains" : "");
    Dig d[5] = {};
    for (int k = 0; k < 5; ++k)
        for (const MapPoi& p : pois)
            if (p.type == kWant[k].type)
            {
                d[k] = Pass(p, kWant[k], grains);
                Rut(p, kWant[k], d[k]);
                std::printf("  %-10s bucket %.2f m3, mean force %5.1f kN, %4.1f kJ for a m3, whole stones %3.0f, wheel %4.1f cm deep in pass 3, rut left %4.1f cm, wall after 8 s %2.0f deg, mass %+.2f kg\n", kWant[k].name,
                    d[k].fill, d[k].force * 0.001f, d[k].work * 0.001f, d[k].stones, d[k].sink * 100.f, d[k].rut * 100.f, d[k].wall, d[k].mass);
                break;
            }
    double worst = 0;
    for (const Dig& q : d) worst = std::max(worst, std::fabs(q.mass));
    Check(worst < 25.0, "soil mass conserved");
    Check(d[0].sink > 1.5f * d[1].sink && d[0].sink > 1.5f * d[4].sink, "wheels sink deeper in wet clay than in dry earth and stony ground");
    Check(d[1].work > 1.3f * d[2].work, "dry crust digs harder than sand");
    for (const Dig& q : d) Check(q.fill > 0.8f, "the loader fills its bucket");
    Check(d[2].wall < 48.f && d[3].wall < 50.f, "walls of sand and gravel run down");
    Check(d[1].wall > 60.f && d[0].wall > d[2].wall, "clay keeps a wall");
    Check(d[4].stones > 0 && d[4].stones > d[1].stones, "stony ground gives whole stones");
    Check(d[4].fill < d[2].fill, "rock limits the bucket in stony ground");
}
}

int main(int argc, char** argv)
{
    const int part = argc > 2 ? std::atoi(argv[1]) : -1;
    const auto runs = [part](int k) { return part < 0 || part == k; };
    std::vector<MapPoi> pois;
    if (runs(1)) Weather();
    if (runs(4)) NewGame();
    if (part != 1 && part != 4)
    {
        Terrain t((TerrainConfig()));
        std::vector<MapScatter> scatter;
        GetMapLayout(TerrainConfig(), t, pois, scatter);
        if (runs(0))
        {
        int rocks = 0, plants = 0;
        for (const MapPoi& p : pois)
            for (const MapScatter& m : scatter)
            {
                if (std::hypot(m.pos.x - p.pos.x, m.pos.y - p.pos.y) > p.radius) continue;
                rocks += p.type == MapPoi::StonyGround && m.type == MapScatter::Rock;
                plants += p.type == MapPoi::WetGround && m.type != MapScatter::Rock;
            }
        std::printf("  %d rocks on the stony ground, %d plants in the wet places\n", rocks, plants);
        Check(rocks > 40 && plants > 3, "rocks and plants of their own");
        Ground(t, pois);
        std::vector<uint8_t> save;
        t.Save(save);
        Check(!IsOldTerrainSave(save.data(), save.size()), "a fresh save is current");
        save[8] = uint8_t(save[8] - 1); // generator number, third word of the header
        Check(IsOldTerrainSave(save.data(), save.size()) && !t.Load(save.data(), save.size()), "a save of the earlier map is refused and recognised");
        }
    }
    if (runs(2)) SameJob(pois, false);
    if (runs(3)) SameJob(pois, true);
    std::printf(failed ? "%d FAILED\n" : "all passed\n", failed);
    return failed ? 1 : 0;
}
