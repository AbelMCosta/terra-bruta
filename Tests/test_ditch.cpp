// The bog of the real map: can machines work at its edge, and does a ditch to the stream empty it?
#define main VehicleTests
#include "test_vehicle.cpp"
#include "Terrain/TerrainImpl.h"
#undef main
namespace
{
struct Map
{
    std::unique_ptr<ITerrain> t;
    std::unique_ptr<IPhysics> p;
    MapPoi bog;
    Map()
    {
        const TerrainConfig c;
        t = CreateTerrain(c);
        p = CreatePhysics(*t);
        std::vector<MapPoi> pois; std::vector<MapScatter> sc;
        GetMapLayout(c, *t, pois, sc);
        for (const MapPoi& q : pois) if (q.type == MapPoi::Bog) bog = q;
    }
    Vec3 At(float a, float r) const { const float x = bog.pos.x + r * std::cos(a), y = bog.pos.y + r * std::sin(a); return {x, y, t->HeightAt(x, y)}; }
};
void Profile()
{
    Map m;
    std::printf("bog at %.1f %.1f radius %.1f\n", m.bog.pos.x, m.bog.pos.y, m.bog.radius);
    for (int k = 0; k < 24; ++k)
    {
        const float a = k * kPi / 12.f;
        std::printf("%4d:", k * 15);
        for (float r = 0.f; r <= 72.f; r += 4.f) { const Vec3 q = m.At(a, r); const TerrainSample s = m.t->Sample(q.x, q.y); std::printf(" %.1f%s%s", q.z, s.waterDepth > 0.02f ? "~" : "", s.soil == ESoil::Mud ? "m" : ""); }
        std::printf("\n");
    }
}
void Approach()
{
    for (EVehicle type : {EVehicle::Dozer, EVehicle::WheelLoader, EVehicle::Excavator})
        for (int k = 0; k < 24; k += 6)
        {
            Map m;
            const float a = k * kPi / 12.f, r0 = m.bog.radius + 14.f;
            auto v = CreateVehicle(type, *m.p, m.At(a, r0), a + kPi);
            const auto run = [&](float s, float th) { for (int i = 0; i < int(s * 60.f); ++i) { v->SetInput(Drive(th)); m.p->Tick(kFrame); } };
            const auto dist = [&] { const Vec3 p = v->ModelTransform().pos; return std::hypot(p.x - m.bog.pos.x, p.y - m.bog.pos.y); };
            run(1.f, 0.f);
            float in = dist();
            for (int i = 0; i < 160 && dist() > m.bog.radius - 6.f; ++i) { run(0.25f, 0.6f); in = std::min(in, dist()); }
            const Vec3 p = v->ModelTransform().pos;
            const TerrainSample s = m.t->Sample(p.x, p.y);
            run(25.f, -1.f);
            std::printf("  %-9s from %3d: in to %.1f (soil %d, moist %.2f), after reversing 25 s at %.1f\n", kNames[int(type)], k * 15, in - m.bog.radius, int(s.soil), s.moisture, dist() - m.bog.radius);
            std::fflush(stdout);
        }
}
void Push()
{
    for (float comp : {0.15f, 0.45f, 0.7f})
        for (float deep : {0.08f, 0.15f, 0.25f})
            for (float dir : {1.f, -1.f})
            {
                World w(60.f, 24.f, comp);
                auto v = w.Make(EVehicle::Dozer, dir > 0.f ? 14.f : 44.f, 12.f);
                w.Run(1.f);
                const float top = w.At(30.f, 12.f).z;
                VehicleInput in = Drive(dir); in.autoGrade = true; in.gradePoint = Vec3(0.f, 0.f, top - deep);
                const float x0 = v->ModelTransform().pos.x;
                float most = 0.f, mean = 0.f; int n = 0;
                const auto volume = [&] { float s = 0.f; for (float x = 4.f; x < 56.f; x += 0.25f) for (float y = 4.f; y < 20.f; y += 0.25f) s += std::max(0.f, w.At(x, y).z - top) * 0.0625f; return s; };
                w.Run(9.f, [&] { v->SetInput(in); const auto q = v->Telemetry(); most = std::max(most, q.bladeForce); mean += q.bladeForce; ++n; });
                const auto q = v->Telemetry();
                std::printf("  comp %.2f cut %.2f %s: %.1f m in 9 s, blade %.0f kN mean %.0f most, slip %.2f, load %.2f t, heap %.1f m3\n", comp, deep, dir > 0 ? "forward" : "reverse", std::fabs(v->ModelTransform().pos.x - x0), mean / n * 1e-3f, most * 1e-3f, q.slip, q.loadMass * 1e-3f, volume());
                std::fflush(stdout);
            }
}
// Wheeled machines on wet earth: 14 s forward and 14 s back, on bare soil and under a few centimetres of water.
void Wet()
{
    const ESoil soils[] = {ESoil::Topsoil, ESoil::Clay, ESoil::Mud};
    const char* names[] = {"topsoil", "clay", "mud"};
    for (EVehicle type : {EVehicle::WheelLoader, EVehicle::ArticulatedTruck})
        for (int k = 0; k < 3; ++k)
            for (int wet = 0; wet < 3; ++wet)
            {
                World w(90.f, 24.f);
                SoilLoad l; l.moisture = wet ? 1.f : 0.75f; l.volume[int(soils[k])] = 2.4f; // 0.6 m
                for (float x = 16.f; x < 86.f; x += 2.f) for (float y = 2.f; y < 22.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
                if (wet == 2) for (float x = 16.f; x < 86.f; x += 4.f) for (float y = 4.f; y < 22.f; y += 4.f) w.t->AddWater(w.At(x, y), 2.5f, 1.f);
                w.Run(2.f);
                auto v = w.Make(type, 26.f, 12.f);
                w.Run(1.f);
                const float x0 = v->ModelTransform().pos.x;
                float slip[2] = {}, way[2] = {}; const float z0 = v->ModelTransform().pos.z; float deep = 0.f;
                for (int d = 0; d < 2; ++d)
                {
                    const float from = v->ModelTransform().pos.x; int n = 0;
                    w.Run(14.f, [&] { const float x = v->ModelTransform().pos.x - x0; v->SetInput(Drive(d ? (x > 1.f ? -0.7f : 0.f) : (x < 45.f ? 0.7f : 0.f))); slip[d] += v->Telemetry().slip; ++n; });
                    slip[d] /= n; way[d] = std::fabs(v->ModelTransform().pos.x - from); deep = std::max(deep, z0 - v->ModelTransform().pos.z);
                }
                std::printf("  %-6s %-7s %-11s: forward %.0f m slip %.2f, back %.0f m slip %.2f, sunk %.2f\n", kNames[int(type)], names[k], wet == 2 ? "under water" : wet ? "soaked" : "moist 0.75", way[0], slip[0], way[1], slip[1], deep);
                std::fflush(stdout);
                if (type == EVehicle::WheelLoader) Check(way[0] > 10.f && way[1] > 9.f, "the loader is not trapped");
            }
}
// Blade held by hand as a player does: down for a while, then only driving; also into a heap of loose soil.
void Hand()
{
    for (float moist : {0.3f, 0.65f, 0.85f})
        for (float down : {0.4f, 0.9f, 1.6f})
            for (float dir : {1.f, -1.f})
            {
                World w(70.f, 24.f, 0.45f);
                SoilLoad l; l.moisture = moist; l.volume[int(ESoil::Clay)] = 1.6f;
                for (float x = 6.f; x < 66.f; x += 2.f) for (float y = 2.f; y < 22.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
                w.Run(2.f);
                auto v = w.Make(EVehicle::Dozer, dir > 0.f ? 14.f : 54.f, 12.f);
                w.Run(1.f);
                const float x0 = v->ModelTransform().pos.x;
                float slip = 0.f, spin = 0.f, force = 0.f, time = 0.f; int n = 0;
                w.Run(12.f, [&] { v->SetInput(Tool(time < down ? -1.f : 0.f, 0.f, 0.f, 0.f, dir)); time += kFrame; const auto q = v->Telemetry(); slip += q.slip; spin += q.slip > 0.4f; force += q.bladeForce; ++n; });
                std::printf("  clay moist %.2f, lever %.1f s, %s: %.1f m in 12 s, slip %.2f, spinning %.0f %% of the time, blade %.0f kN, load %.1f t\n", moist, down, dir > 0 ? "forward" : "reverse",
                    std::fabs(v->ModelTransform().pos.x - x0), slip / n, 100.f * spin / n, force / n * 1e-3f, v->Telemetry().loadMass * 1e-3f);
                std::fflush(stdout);
            }
}// A dozer opens a ditch from the bog to the stream, pass after pass from the middle outwards; how much water stays.
void Ditch()
{
    Map m;
    const float a = 112.f * kPi / 180.f, c = std::cos(a), s = std::sin(a);
    const float level = m.t->HeightAt(m.bog.pos.x, m.bog.pos.y), out = m.bog.radius + 12.f;
    const auto water = [&] { double v = 0.0; const float r = m.bog.radius; for (float y = -r; y <= r; y += 1.f) for (float x = -r; x <= r; x += 1.f) if (x * x + y * y <= r * r) v += m.t->Sample(m.bog.pos.x + x, m.bog.pos.y + y).waterDepth; return v; };
    for (int i = 0; i < 300; ++i) m.p->Tick(kFrame);
    const double first = water();
    auto v = CreateVehicle(EVehicle::Dozer, *m.p, m.At(a, 8.f), a);
    const auto along = [&] { const Vec3 p = v->ModelTransform().pos; return (p.x - m.bog.pos.x) * c + (p.y - m.bog.pos.y) * s; };
    const auto steer = [&](float dir)
    {
        const Vec3 p = v->ModelTransform().pos, f = v->ModelTransform().rot.Rotate({1.f, 0.f, 0.f});
        const float off = -(p.x - m.bog.pos.x) * s + (p.y - m.bog.pos.y) * c, turn = std::atan2(f.y * c - f.x * s, f.x * c + f.y * s);
        return Clamp(-(turn + 0.15f * dir * off) * 3.f, -0.5f, 0.5f);
    };
    float clock = 0.f, sign = 1.f;
    const float yaw0 = std::atan2(v->ModelTransform().rot.Rotate({1.f, 0.f, 0.f}).y, v->ModelTransform().rot.Rotate({1.f, 0.f, 0.f}).x);
    for (int i = 0; i < 60; ++i) { v->SetInput(Drive(0.4f, 0.5f)); m.p->Tick(kFrame); }
    { const Vec3 f = v->ModelTransform().rot.Rotate({1.f, 0.f, 0.f}); sign = std::remainder(std::atan2(f.y, f.x) - yaw0, 2.f * kPi) > 0.f ? 1.f : -1.f; }
    for (int pass = 0; pass < 14; ++pass)
    {
        float t = 0.f, slip = 0.f;
        while (along() < out - 4.5f && t < 60.f)
        {
            VehicleInput in = Drive(1.f, sign * steer(1.f));
            in.autoGrade = true;
            const float fall = 0.03f;
            in.gradeNormal = Normalize(Vec3(fall * c, fall * s, 1.f));
            in.gradePoint = Vec3(m.bog.pos.x, m.bog.pos.y, level - 0.05f - std::max(0.f, 0.6f - 0.15f * pass) * -1.f);
            v->SetInput(in); m.p->Tick(kFrame); t += kFrame; slip = std::max(slip, v->Telemetry().slip);
        }
        const float far = along();
        float back = 0.f;
        while (along() > 6.f && back < 60.f) { VehicleInput in = Drive(-1.f, sign * steer(-1.f)); in.hydraulic[0] = back < 2.f ? 1.f : 0.f; v->SetInput(in); m.p->Tick(kFrame); back += kFrame; }
        clock += t + back;
        std::printf("  pass %2d: out to %.1f in %.0f s, back at %.1f in %.0f s, tilt %.0f, water %.0f %%, floor", pass + 1, far, t, along(), back, Tilt(*v), 100.0 * water() / first);
        for (float r = 8.f; r <= 36.f; r += 4.f) std::printf(" %.2f", m.At(a, r).z - level);
        std::printf("\n"); std::fflush(stdout);
    }
    v->SetInput(VehicleInput());
    for (int k = 0; k < 6; ++k) { for (int i = 0; i < 1200; ++i) m.p->Tick(kFrame); clock += 20.f; std::printf("  waited %d s: water %.0f %% of %.0f m3\n", 20 * (k + 1), 100.0 * water() / first, first); std::fflush(stdout); }
    Check(water() < 0.35 * first, "the ditch empties the bog");
}// A pump in the bog: the water has to sink everywhere together, without steps standing in it.
void Pumped()
{
    Map m;
    Terrain& t = static_cast<Terrain&>(*m.t);
    const Grid& g = t.Data();
    for (int i = 0; i < 300; ++i) m.p->Tick(kFrame);
    const Vec3 in = m.At(0.f, 12.f), out = m.At(2.f, 45.f); // the outlet runs off to the stream
    const float r = m.bog.radius;
    const int x0 = int((m.bog.pos.x - r - g.origin.x) / g.cell), x1 = int((m.bog.pos.x + r - g.origin.x) / g.cell), y0 = int((m.bog.pos.y - r - g.origin.y) / g.cell), y1 = int((m.bog.pos.y + r - g.origin.y) / g.cell);
    float worst = 0.f;
    double full = 0.0;
    for (int s = 0; s <= 300; ++s)
    {
        if (s % 20 == 0)
        {
            int steps = 0, border = 0; float most = 0.f, lo = 1e9f, hi = -1e9f; double vol = 0.0; Vec3 at;
            for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x)
            {
                const int i = y * g.nx + x;
                vol += g.water[i] * g.cell * g.cell;
                if (g.water[i] < 0.02f) continue;
                lo = std::min(lo, g.h[i] + g.water[i]); hi = std::max(hi, g.h[i] + g.water[i]);
                for (int j : {i + 1, i + g.nx})
                {
                    if (g.water[j] < 0.02f) continue;
                    const float d = std::fabs(g.h[i] + g.water[i] - g.h[j] - g.water[j]);
                    if (d > 0.02f) { ++steps; border += j == i + 1 ? (x + 1) % kBlock == 0 : (y + 1) % kBlock == 0; }
                    if (d > most) { most = d; at = Vec3(float(x), float(y), 0.f); }
                }
            }
            if (s == 0) full = vol;
            if (s == 300)
            {
                // Pools left behind at a higher level than the rest.
                const float low = g.h[size_t((y0 + y1) / 2) * g.nx + (x0 + x1) / 2] + g.water[size_t((y0 + y1) / 2) * g.nx + (x0 + x1) / 2];
                double high = 0.0;
                for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) { const int i = y * g.nx + x; if (g.water[i] > 0.01f && g.h[i] + g.water[i] > low + 0.05f) high += g.water[i] * g.cell * g.cell; }
                std::printf("  %.2f m3 stand more than 5 cm higher than the rest at %.2f\n", high, low);
                Check(high < 1.0, "no pools stay behind at another level");
                Check(vol < 0.2 * full, "the pump empties the bog");
            }
            if (s > 20) worst = std::max(worst, most);
            if (false) for (int y = y0; y <= y1; y += 6) { std::printf("    "); for (int x = x0; x <= x1; x += 4) { const int i = y * g.nx + x; if (g.water[i] < 0.005f) std::printf("  .."); else std::printf(" %3.0f", 100.f * (g.h[i] + g.water[i] - 18.f)); } std::printf("\n"); }
            std::printf("  %3d s: %.0f m3, level %.2f..%.2f, awake %d, steps over 2 cm %d (%d at block borders), highest %.3f at %.0f %.0f\n", s, vol, lo, hi, t.AwakeWaterBlocks(), steps, border, most, at.x, at.y);
            std::fflush(stdout);
        }
        for (int q = 0; q < 4; ++q)
        {
            double held = 0.0;
            for (float y = -2.5f; y <= 2.5f; y += g.cell) for (float x = -2.5f; x <= 2.5f; x += g.cell) if (x * x + y * y <= 6.25f) held += t.Sample(in.x + x, in.y + y).waterDepth * g.cell * g.cell;
            if (held > 0.001) { const float take = std::min(0.375f * Clamp(float(held) / 2.36f, 0.15f, 1.f), float(held)); t.AddWater(in, 2.5f, -take); t.AddWater(out, 3.f, take); }
            for (int i = 0; i < 15; ++i) t.Step(kFrame);
        }
    }
    Check(worst < 0.1f, "no walls of water");
}}
// What is left in the bucket after dumping lies still in it, however the bucket is tilted.
void Crust()
{
    for (EVehicle type : {EVehicle::WheelLoader, EVehicle::Excavator})
        for (ESoil soil : {ESoil::Sand, ESoil::Clay})
        {
            World w(60.f, 40.f);
            auto v = w.Make(type, 30.f, 20.f);
            w.Run(0.5f, [&] { v->SetInput(type == EVehicle::WheelLoader ? Tool(1.f, 0.5f) : Tool(0.f, 0.f, -1.f)); });
            SoilLoad l; l.moisture = 0.4f; l.volume[int(soil)] = 0.03f * (type == EVehicle::WheelLoader ? 3.f : 1.1f);
            AddLoad(*v, l);
            float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f}; int seen = 0, n = 0;
            for (int k = 0; k < 24; ++k)
            {
                const float dir = k % 2 ? 1.f : -1.f; // rocks the bucket to and fro
                w.Run(0.2f, [&] { v->SetInput(type == EVehicle::WheelLoader ? Tool(0.f, dir) : Tool(0.f, 0.f, dir)); });
                const LoadProfile p = GetLoadProfile(*v);
                ++n;
                if (p.count < 3) continue;
                ++seen;
                float x = 0.f, z = 0.f;
                for (int i = 0; i < p.count; ++i) { x += p.x[i] / p.count; z += p.z[i] / p.count; }
                lo[0] = std::min(lo[0], x); hi[0] = std::max(hi[0], x); lo[1] = std::min(lo[1], z); hi[1] = std::max(hi[1], z);
            }
            std::printf("  %-9s %s: drawn %d of %d times, moves %.3f m along and %.3f m up, %.3f m3 left\n", kNames[int(type)], soil == ESoil::Sand ? "sand" : "clay", seen, n, seen ? hi[0] - lo[0] : 0.f, seen ? hi[1] - lo[1] : 0.f, v->Load().Total());
            Check(!seen || (hi[0] - lo[0] < 0.08f && hi[1] - lo[1] < 0.08f), "the remnant lies still in the bucket");
        }
}
// A full bucket tipped right out, then curled back: what is left in it and what is drawn?
void Empty()
{
    const char* names[] = {"topsoil", "sand", "clay", "gravel", "mud"};
    for (EVehicle type : {EVehicle::WheelLoader, EVehicle::Excavator})
        for (int s = 0; s < 5; ++s)
            for (float wet : {0.1f, 0.4f, 0.9f})
            {
                World w(60.f, 40.f);
                auto v = w.Make(type, 30.f, 20.f);
                const bool loader = type == EVehicle::WheelLoader;
                w.Run(3.f, [&] { v->SetInput(loader ? Tool(1.f, 0.f) : Tool(1.f, 0.f, 0.f)); });
                SoilLoad l; l.moisture = wet; l.volume[s] = loader ? 2.5f : 0.9f;
                AddLoad(*v, l);
                float least[2];
                for (int k = 0; k < 2; ++k)
                {
                    const float dir = k ? 1.f : -1.f;
                    w.Run(5.f, [&] { v->SetInput(loader ? Tool(0.f, dir) : Tool(0.f, 0.f, dir)); });
                    least[k] = v->Load().Total();
                }
                std::printf("  %-9s %-7s moist %.1f: left %.3f then %.3f m3, drawn points %d\n", kNames[int(type)], names[s], wet, least[0], least[1], GetLoadProfile(*v).count);
            }
}
void Trace()
{
    World w(70.f, 24.f, 0.45f);
    SoilLoad l; l.moisture = 0.3f; l.volume[int(ESoil::Clay)] = 1.6f;
    for (float x = 6.f; x < 66.f; x += 2.f) for (float y = 2.f; y < 22.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
    w.Run(2.f);
    auto v = w.Make(EVehicle::Dozer, 14.f, 12.f);
    w.Run(1.f);
    const float top = w.At(40.f, 12.f).z;
    for (int k = 0; k < 28; ++k)
    {
        w.Run(0.5f, [&] { v->SetInput(Tool(k < 3 ? -1.f : 0.f, 0.f, 0.f, 0.f, 1.f)); });
        const auto q = v->Telemetry(); float edge = 0.f;
        for (const PartPose& p : v->Parts()) if (p.part == EPart::Blade) edge = v->ModelTransform().ToWorld(p.local.pos).z - top;
        const Vec3 p = v->ModelTransform().pos;
        std::printf("  %4.1f s x %.1f speed %.2f load %.1f t force %.0f kN blade part %.2f machine %.2f pitch %.2f ahead", 0.5f * (k + 1), p.x - w.At(0.f, 0.f).x, q.speed, q.loadMass * 1e-3f, q.bladeForce * 1e-3f, edge, p.z - top, q.pitch);
        std::printf(" [rpm %.0f gear %d slip %.2f engine %.2f]", q.rpm, q.gear, q.slip, q.engineLoad);
        for (float d = 2.f; d < 6.f; d += 0.5f) std::printf(" %.2f", w.t->HeightAt(p.x + d, p.y) - top);
        std::printf("\n");
    }
}
int main(int argc, char** argv)
{
    const char* what = argc > 1 ? argv[1] : "";
    if (std::strstr("profile", what)) Profile();
    if (std::strstr("approach", what)) Approach();
    if (std::strstr("push", what)) Push();
    if (std::strstr("crust", what)) Crust();
    if (std::strstr("empty", what)) Empty();
    if (argc > 1 && std::strstr("trace", what)) Trace();
    if (std::strstr("wet", what)) Wet();
    if (std::strstr("water", what)) Pumped();
    if (std::strstr("ditch", what)) Ditch();
    if (std::strstr("hand", what)) Hand();
    return gFailed ? 1 : 0;
}