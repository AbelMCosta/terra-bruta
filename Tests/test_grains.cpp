// Behaviour of loosened soil as grains. Prints the measured values; exits non-zero on failure.
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test grains -Dirs Terrain
#include "Terrain/GrainSim.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace terra;

static int failures = 0;
static void Check(bool ok, const char* what) { if (!ok) ++failures; std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what); }
constexpr float kFrame = 1.f / 60.f;

struct Scene
{
    std::unique_ptr<Terrain> t;
    std::unique_ptr<GrainSim> g;
    double mass0 = 0.0, poured = 0.0;
    float fastest = 0.f, tick = 0.f;
    Scene(int cells, ESoil soil, float moist, int capacity = 60000, int threads = 0, float slopeX = 0.f, float slopeY = 0.f)
    {
        TerrainConfig c; c.cellsX = c.cellsY = cells; c.flat = true;
        t = std::make_unique<Terrain>(c);
        Grid& d = t->Data();
        for (int i = 0; i < d.nx * d.ny; ++i) { d.col[i].bankSoil[0] = uint8_t(soil); d.moisture[i] = moist; d.col[i].bank[0] = 1.5f; t->Refresh(i); }
        const float h = t->HeightAt(0, 0);
        for (int i = 0; i < d.nx * d.ny; ++i) { d.col[i].rock += (i % d.nx * d.cell + d.origin.x) * slopeX + (i / d.nx * d.cell + d.origin.y) * slopeY - h; t->Refresh(i); }
        for (int k = 0; k < 30; ++k) t->Step(1.f / 30.f);
        g = std::make_unique<GrainSim>(*t, capacity, threads);
        mass0 = t->TotalMass();
    }
    void Pour(const Vec3& p, float radius, ESoil soil, float volume, float moist, const Vec3& v = Vec3())
    {
        SoilLoad l; l.volume[int(soil)] = volume; l.moisture = moist;
        g->Pour(p, radius, v, l);
        poured += l.Mass();
    }
    void Step(const std::vector<GrainTool>& tools = {})
    {
        g->Step(kFrame, tools.data(), int(tools.size()));
        for (const Grain& q : g->Grains()) fastest = std::max(fastest, Length(q.vel));
        tick += kFrame;
        if (tick > 1.f / 30.f) { t->Step(1.f / 30.f); tick -= 1.f / 30.f; }
    }
    void Run(float s, const std::vector<GrainTool>& tools = {}) { for (int k = 0; k < int(s / kFrame + 0.5f); ++k) Step(tools); }
    double MassError() { return t->TotalMass() - mass0 - poured; }
    // Top of the soil, grains included.
    std::vector<float> Tops()
    {
        Grid& d = t->Data();
        std::vector<float> h = d.h;
        for (const Grain& q : g->Grains()) { float& e = h[size_t((q.pos.y - d.origin.y) / d.cell + 0.5f) * d.nx + size_t((q.pos.x - d.origin.x) / d.cell + 0.5f)]; e = std::max(e, q.pos.z + 0.5f * q.radius); }
        return h;
    }
    // Volume of the heap on flat ground, and how much soil lies in it: 1 = the packing the grains stand for.
    double Bulk() { Grid& d = t->Data(); double v = 0.0; for (const float h : Tops()) v += std::max(0.f, h - 0.03f); return v * d.cell * d.cell; }
    float Angle(float& top, float ox = 0.f, float oy = 0.f)
    {
        Grid& d = t->Data();
        const std::vector<float> h = Tops();
        const auto at = [&](float x, float y) { const float u = (x + ox - d.origin.x) / d.cell, v = (y + oy - d.origin.y) / d.cell; const int i = int(u), j = int(v); const float a = u - i, b = v - j; const float* q = &h[size_t(j) * d.nx + i];
            return Lerp(Lerp(q[0], q[1], a), Lerp(q[d.nx], q[d.nx + 1], a), b); };
        top = 0.f;
        for (int k = 0; k < 9; ++k) top += at((k % 3 - 1) * 0.12f, (k / 3 - 1) * 0.12f) / 9.f;
        float sum = 0.f;
        for (int k = 0; k < 16; ++k)
        {
            const float c = std::cos(k * kPi / 8), s = std::sin(k * kPi / 8);
            float r8 = 0.f, r2 = 0.f;
            for (float r = 0.f; r < 5.f; r += 0.02f) { const float e = at(c * r, s * r); if (e > 0.75f * top) r8 = r; if (e > 0.25f * top) r2 = r; }
            sum += std::atan2(0.5f * top, r2 - r8) / 16.f;
        }
        return sum * 180.f / kPi;
    }
};
static GrainTool Box(const Vec3& half, const Vec3& from, const Vec3& to, const Vec3& inner, bool cuts, const Quat& r0 = Quat(), const Quat& r1 = Quat())
{
    GrainTool k; k.half = half; k.prev.pos = from; k.prev.rot = r0; k.curr.pos = to; k.curr.rot = r1; k.inner = inner; k.cuts = cuts;
    return k;
}

static void TestRepose()
{
    std::printf("Angle of repose, 1.5 m3 poured from 1.2 m\n");
    struct Case { const char* name; ESoil soil; float moist; float angle[2]; } cases[] = {
        {"dry sand", ESoil::Sand, 0.05f, {}}, {"moist topsoil", ESoil::Topsoil, 0.28f, {}}, {"gravel", ESoil::Gravel, 0.1f, {}}, {"moist clay", ESoil::Clay, 0.3f, {}}, {"wet mud", ESoil::Mud, 0.95f, {}}};
    for (Case& c : cases)
    {
        const float table = GetSoilProps(c.soil, c.moist).reposeAngle * 180.f / kPi;
        for (int merge = 0; merge < 2; ++merge)
        {
            Scene s(65, c.soil, c.moist);
            s.g->merging = merge != 0;
            for (int k = 0; k < 180; ++k) { s.Pour(Vec3(0, 0, 1.6f), 0.2f, c.soil, 1.5f / 180.f, c.moist, Vec3(0, 0, -1.f)); s.Step(); }
            s.Run(3.f);
            const int awake = s.g->Stats().active - s.g->Stats().asleep, left = s.g->Stats().active;
            if (merge) s.Run(9.f);
            float top;
            c.angle[merge] = s.Angle(top);
            const double bulk = s.Bulk();
            std::printf("  %-13s %-11s: %.1f deg, height %.2f m, bulk %.2f of 1.5 m3, table %.1f; after 3 s %d of %d grains awake; at the end %d grains, mass error %.4f kg\n",
                c.name, merge ? "merged" : "only grains", c.angle[merge], top, bulk, table, awake, left, s.g->Stats().active, s.MassError());
            Check(std::fabs(s.MassError()) < 0.05, "mass conserved");
        }
        // What stays in the game is the merged heap; grains that may never merge stand a little steeper.
        Check(std::fabs(c.angle[0] - table) < 8.f && std::fabs(c.angle[1] - table) < 5.f, "near the table: merged within 5 deg, only grains within 8");
    }
}

static void TestColumn()
{
    // Dry sand released from a cylinder of radius 0.5 m, height 1 m. Measured by Lube et al. (2004):
    // runout beyond the radius = 1.24 a R for a = H/R < 1.7, 1.6 R sqrt(a) above.
    Scene s(65, ESoil::Sand, 0.05f);
    s.g->merging = false;
    std::vector<GrainTool> wall;
    for (int k = 0; k < 16; ++k)
    {
        const float a = k * kPi / 8;
        const Quat r = Quat::FromAxisAngle(Vec3(0, 0, 1), a);
        const Vec3 p(std::cos(a) * 0.55f, std::sin(a) * 0.55f, 0.9f);
        wall.push_back(Box(Vec3(0.04f, 0.13f, 0.95f), p, p, Vec3(-1, 0, 0), false, r, r));
    }
    for (int k = 0; k < 60; ++k) { s.Pour(Vec3(0, 0, 1.4f), 0.3f, ESoil::Sand, 0.785f / 60.f, 0.05f); s.Step(wall); }
    s.Run(1.5f, wall);
    float h0 = 0.f;
    { std::vector<float> z; for (const Grain& q : s.g->Grains()) z.push_back(q.pos.z + 0.5f * q.radius); std::sort(z.begin(), z.end()); h0 = z[size_t(z.size() * 0.97f)]; }
    float t90 = 0.f;
    std::vector<float> r;
    const auto runout = [&] { r.clear(); for (const Grain& q : s.g->Grains()) r.push_back(std::sqrt(q.pos.x * q.pos.x + q.pos.y * q.pos.y)); std::sort(r.begin(), r.end()); return r[size_t(r.size() * 0.97f)]; };
    std::vector<float> curve;
    for (int k = 0; k < 180; ++k) { s.Step(); curve.push_back(runout()); }
    for (size_t k = 0; k < curve.size() && t90 == 0.f; ++k) if (curve[k] > 0.5f + 0.9f * (curve.back() - 0.5f)) t90 = (k + 1) * kFrame;
    float h1 = 0.f;
    for (const Grain& q : s.g->Grains()) if (std::fabs(q.pos.x) < 0.1f && std::fabs(q.pos.y) < 0.1f) h1 = std::max(h1, q.pos.z);
    const float a = h0 / 0.5f, expected = 0.5f + (a < 1.7f ? 1.24f * a * 0.5f : 1.6f * 0.5f * std::sqrt(a));
    std::printf("Collapsing sand column %.2f m high: front (97%% of the grains) at %.2f m, experiments %.2f m, 90%% of it after %.2f s; height left %.2f m; fastest grain %.1f m/s\n",
        h0, curve.back(), expected, t90, h1, s.fastest);
    Check(curve.back() > 0.55f * expected && curve.back() < 1.3f * expected && h1 < 0.7f * h0, "collapses and runs out, at least 0.55 of the experiments");
    Check(s.fastest < 6.f, "no explosion");
}

static void TestBlade()
{
    for (const ESoil soil : {ESoil::Sand, ESoil::Topsoil})
    {
        const float moist = soil == ESoil::Sand ? 0.05f : 0.28f;
        std::printf("Blade 3.5 m wide pushes 10 m at 1.2 m/s, 0.2 m deep, %s\n", soil == ESoil::Sand ? "dry sand" : "moist topsoil");
        Scene s(129, soil, moist);
        float x = -6.f, most = 0.f, solve = 0.f, game = 0.f, force = 0.f;
        int frames = 0, active = 0;
        const Vec3 half(0.05f, 1.75f, 0.6f);
        for (; x < 4.f; ++frames)
        {
            const float nx = x + 1.2f * kFrame;
            s.Step({Box(half, Vec3(x, 0, 0.4f), Vec3(nx, 0, 0.4f), Vec3(1, 0, 0), true)});
            x = nx;
            solve += s.g->Stats().solveMs; game += s.g->Stats().gameMs; most = std::max(most, s.g->Stats().solveMs);
            active = std::max(active, s.g->Stats().active);
            force -= s.g->ToolForces()[0].x;
        }
        double ahead = 0.0, behind = 0.0, beside = 0.0;
        const auto place = [&](double v, float gx, float gy) { (std::fabs(gy) > (gx > x ? 1.8f : 1.2f) ? beside : gx > x ? ahead : behind) += v; };
        for (const Grain& q : s.g->Grains()) place(4.0 / 3.0 * kPi * q.radius * q.radius * q.radius / kGrainPack, q.pos.x, q.pos.y);
        Grid& d = s.t->Data();
        for (int i = 0; i < d.nx * d.ny; ++i) if (d.col[i].loose[0] > 0.f) place(LooseHeight(d.col[i], 0.f) * d.cell * d.cell, d.origin.x + (i % d.nx) * d.cell, d.origin.y + (i / d.nx) * d.cell);
        float floor = 0.f, high = 0.f;
        for (int k = 0; k < 20; ++k) floor += s.t->HeightAt(x - 1.f - 0.2f * k, 0.f) / 20.f;
        for (const Grain& q : s.g->Grains()) if (q.pos.x > x) high = std::max(high, q.pos.z);
        std::printf("  loose soil ahead %.2f m3 (top %.2f m), windrows %.2f, left behind %.2f; floor %.3f m; push %.0f kN; mass error %.4f kg\n", ahead, high, beside, behind, floor, force / frames / 1000.f, s.MassError());
        std::printf("  up to %d grains, solve %.2f ms mean, %.2f worst, game thread %.2f ms per 1/60 s; fastest grain %.1f m/s\n", active, solve / frames, most, game / frames, s.fastest);
        Check(ahead > 1.f, "a heap grows ahead of the blade");
        Check(behind < 0.12 * (ahead + beside), "little soil behind the blade");
        Check(beside > 0.3f, "soil runs round the ends");
        Check(std::fabs(floor + 0.2f) < 0.04f, "floor at the depth of the blade");
        Check(std::fabs(s.MassError()) < 1.0, "mass conserved");
        Check(s.fastest < 8.f, "no explosion");
        s.Run(20.f);
        std::printf("  20 s later: %d grains left, mass error %.4f kg\n", s.g->Stats().active, s.MassError());
        Check(s.g->Stats().active < 0.05f * active, "the heap becomes terrain again");
    }
}

// Hilly ground: a heap at rest stays, a blade works uphill, downhill and across.
static void TestHill()
{
    for (const float deg : {15.f, 25.f, 40.f})
    {
        const float s0 = std::tan(deg * kPi / 180.f);
        Scene s(129, ESoil::Sand, 0.05f, 60000, 0, s0);
        for (int k = 0; k < 120; ++k) { s.Pour(Vec3(4, 0, 4.f * s0 + 0.8f), 0.3f, ESoil::Sand, 1.f / 120.f, 0.05f); s.Step(); }
        // The front (5 % of the volume lies lower), wherever the soil is by now: still grains or loose terrain.
        const auto low = [&]
        {
            std::vector<std::pair<float, float>> x;
            float all = 0.f, sum = 0.f;
            for (const Grain& q : s.g->Grains()) x.push_back({q.pos.x, 4.f / 3.f * kPi * q.radius * q.radius * q.radius / kGrainPack});
            const Grid& d = s.t->Data();
            for (int i = 0; i < d.nx * d.ny; ++i)
                if (const float h = LooseHeight(d.col[i], d.comp[i]); h > 0.f) x.push_back({d.origin.x + (i % d.nx) * d.cell, h * d.cell * d.cell});
            std::sort(x.begin(), x.end());
            for (const auto& p : x) all += p.second;
            for (const auto& p : x) if ((sum += p.second) >= 0.05f * all) return p.first;
            return 0.f;
        };
        s.Run(1.f);
        const float x1 = low();
        s.Run(2.f);
        const float x2 = low();
        s.Run(12.f);
        std::printf("Sand on a %.0f degree slope: front %.2f m downhill after 1 s, %.2f after 3 s, %d grains left after 15 s, mass error %.4f kg\n", deg, 4.f - x1, 4.f - x2, s.g->Stats().active, s.MassError());
        Check(std::fabs(s.MassError()) < 0.1, "mass conserved");
        if (deg < 30.f) Check(x1 - x2 < 0.5f && s.g->Stats().active < 200, "gentler than repose: it stays and becomes terrain");
        else Check(x1 - x2 > 0.5f || x1 == 0.f, "steeper than repose: it runs down");
    }
    struct Way { const char* name; float sx, sy; } ways[] = {{"uphill", 0.3f, 0.f}, {"downhill", -0.3f, 0.f}, {"across", 0.f, 0.3f}};
    for (const Way& w : ways)
    {
        Scene s(129, ESoil::Topsoil, 0.28f, 60000, 0, w.sx, w.sy);
        const Quat r = Quat::FromAxisAngle(Vec3(0, 1, 0), -std::atan(w.sx)) * Quat::FromAxisAngle(Vec3(1, 0, 0), std::atan(w.sy));
        float x = -4.f, solve = 0.f;
        int n = 0;
        const auto at = [&](float p) { return Vec3(p, 0, p * w.sx) + r.Rotate(Vec3(0, 0, 0.45f)); };
        for (; x < 4.f; x += 1.2f * kFrame, ++n) { s.Step({Box(Vec3(0.05f, 1.75f, 0.6f), at(x), at(x + 1.2f * kFrame), Vec3(1, 0, 0), true, r, r)}); solve += s.g->Stats().solveMs; }
        float left = 0.f, right = 0.f, ahead = 0.f;
        for (const Grain& q : s.g->Grains()) (q.pos.y > 1.8f ? right : q.pos.y < -1.8f ? left : ahead) += 4.f / 3.f * kPi * q.radius * q.radius * q.radius / kGrainPack;
        { Grid& d = s.t->Data(); for (int i = 0; i < d.nx * d.ny; ++i) if (d.col[i].loose[0] > 0.f) { const float gy = d.origin.y + (i / d.nx) * d.cell; (gy > 1.8f ? right : gy < -1.8f ? left : ahead) += LooseHeight(d.col[i], 0.f) * d.cell * d.cell; } }
        s.Run(20.f);
        std::printf("Blade %s on a 17 degree slope, 8 m: %.2f m3 in front, %.2f and %.2f beside; solve %.2f ms, fastest %.1f m/s; 20 s later %d grains, mass error %.4f kg\n", w.name, ahead, left, right, solve / n, s.fastest, s.g->Stats().active, s.MassError());
        Check(ahead > 0.5f && s.fastest < 8.f && s.g->Stats().active < 300 && std::fabs(s.MassError()) < 1.0, "pushes, settles, conserves mass");
        if (w.sy > 0.f) Check(left > 1.5f * right, "more runs off the lower end");
    }
}

// Floor, back, two sides; origin at the lip, opening towards +X; pitch > 0 curls up.
static std::vector<GrainTool> Bucket(const Vec3& p0, float a0, const Vec3& p1, float a1)
{
    const Transform b0{p0, Quat::FromAxisAngle(Vec3(0, 1, 0), a0)}, b1{p1, Quat::FromAxisAngle(Vec3(0, 1, 0), a1)};
    std::vector<GrainTool> k;
    const auto add = [&](const Vec3& half, const Vec3& at, const Vec3& inner) { GrainTool g; g.half = half; g.inner = inner; g.cuts = true; g.prev = {b0.ToWorld(at), b0.rot}; g.curr = {b1.ToWorld(at), b1.rot}; k.push_back(g); };
    add(Vec3(0.6f, 0.9f, 0.03f), Vec3(-0.6f, 0, 0), Vec3(0, 0, 1));
    add(Vec3(0.03f, 0.9f, 0.45f), Vec3(-1.2f, 0, 0.45f), Vec3(1, 0, 0));
    add(Vec3(0.6f, 0.03f, 0.45f), Vec3(-0.6f, 0.9f, 0.45f), Vec3(0, -1, 0));
    add(Vec3(0.6f, 0.03f, 0.45f), Vec3(-0.6f, -0.9f, 0.45f), Vec3(0, 1, 0));
    return k;
}

static void TestBucket()
{
    for (const ESoil soil : {ESoil::Sand, ESoil::Clay})
    {
        const float moist = soil == ESoil::Sand ? 0.05f : 0.3f;
        Scene s(65, soil, moist);
        Vec3 p(-2.f, 0, 0.3f);
        float a = 0.f;
        const auto move = [&](const Vec3& to, float angle, float seconds)
        {
            const Vec3 p0 = p; const float a0 = a;
            const int n = int(seconds / kFrame);
            for (int k = 1; k <= n; ++k) { const Vec3 q = p0 + (to - p0) * (float(k) / n); const float b = Lerp(a0, angle, float(k) / n); s.Step(Bucket(p, a, q, b)); p = q; a = b; }
        };
        const auto inside = [&] { const Transform b{p, Quat::FromAxisAngle(Vec3(0, 1, 0), a)}; double v = 0.0; for (const Grain& q : s.g->Grains()) { const Vec3 l = b.ToLocal(q.pos); if (l.x < 0.1f && l.x > -1.2f && std::fabs(l.y) < 0.9f && l.z > 0.f && l.z < 1.5f) v += 4.0 / 3.0 * kPi * q.radius * q.radius * q.radius / kGrainPack; } return v; };
        move(Vec3(-1.f, 0, -0.35f), 0.f, 1.2f);
        move(Vec3(0.6f, 0, -0.35f), 0.f, 1.6f);
        move(Vec3(0.8f, 0, 0.5f), -0.5f, 1.2f);
        move(Vec3(0.8f, 0, 1.4f), -0.6f, 1.2f);
        const double filled = inside();
        move(Vec3(0.8f, 0, 1.4f), -0.6f, 1.f);
        const double carried = inside();
        Vec3 load; for (const Vec3& f : s.g->ToolForces()) load += f;
        double kg = 0.0; { const Transform b{p, Quat::FromAxisAngle(Vec3(0, 1, 0), a)}; for (const Grain& q : s.g->Grains()) { const Vec3 l = b.ToLocal(q.pos); if (l.x < 0.1f && l.x > -1.2f && std::fabs(l.y) < 0.9f && l.z > 0.f && l.z < 1.5f) kg += 4.0 / 3.0 * kPi * q.radius * q.radius * q.radius / kGrainPack * Soils().density[int(soil)] / Soils().swell[int(soil)]; } }
        move(Vec3(0.8f, 0, 1.4f), 1.1f, 1.5f);
        move(Vec3(0.8f, 0, 1.4f), 1.1f, 1.5f);
        const double stuck = inside();
        std::printf("Bucket of 1.94 m3 struck, %s: scooped %.2f m3, %.2f after 1 s of holding, %.2f left after tipping; load on it %.0f N (weight %.0f); fastest grain %.1f m/s, mass error %.4f kg\n",
            soil == ESoil::Sand ? "dry sand" : "moist clay", filled, carried, stuck, -load.z, kg * kGravity, s.fastest, s.MassError());
        Check(filled > 0.9 && filled < 2.5, "the bucket fills");
        Check(carried > 0.93 * filled, "and holds its load");
        Check(std::fabs(-load.z - kg * kGravity) < 0.2 * kg * kGravity, "the tool feels the weight");
        Check(stuck < 0.15 * filled, "tipping empties it");
        Check(std::fabs(s.MassError()) < 0.5 && s.fastest < 9.f, "mass conserved, no explosion");
    }
}

// A full bucket tipped at once from truck height: the heap must stand near the angle of repose too.
static void TestDump()
{
    for (const ESoil soil : {ESoil::Sand, ESoil::Gravel, ESoil::Topsoil})
    {
        const float moist = soil == ESoil::Sand ? 0.05f : soil == ESoil::Gravel ? 0.1f : 0.28f, table = GetSoilProps(soil, moist).reposeAngle * 180.f / kPi;
        Scene s(65, soil, moist);
        const Vec3 p(0, 0, 1.9f);
        s.g->merging = false;
        for (int k = 0; k < 60; ++k) { s.Pour(Vec3(-0.6f, 0, 2.6f), 0.35f, soil, 1.5f / 60.f, moist); s.Step(Bucket(p, -0.3f, p, -0.3f)); }
        s.Run(1.f, Bucket(p, -0.3f, p, -0.3f));
        for (int k = 0; k < 108; ++k) { const float a0 = -0.3f + 1.5f * k / 108.f, a1 = -0.3f + 1.5f * (k + 1) / 108.f; s.Step(Bucket(p, a0, p, a1)); }
        for (int merge = 0; merge < 2; ++merge)
        {
            s.g->merging = merge != 0;
            s.Run(merge ? 12.f : 3.f, Bucket(p, 1.2f, p, 1.2f));
            double x = 0.0, y = 0.0, w = 0.0;
            Grid& d = s.t->Data();
            const std::vector<float> h = s.Tops();
            for (int i = 0; i < d.nx * d.ny; ++i) if (h[i] < 1.7f && h[i] > 0.03f) { x += h[i] * (i % d.nx * d.cell + d.origin.x); y += h[i] * (i / d.nx * d.cell + d.origin.y); w += h[i]; }
            float top;
            const float angle = s.Angle(top, float(x / w), float(y / w));
            std::printf("Bucket of 1.5 m3 tipped at once from 1.9 m, %s, %s: %.1f deg, height %.2f m, table %.1f; %d grains, mass error %.4f kg\n",
                soil == ESoil::Sand ? "dry sand" : soil == ESoil::Gravel ? "gravel" : "moist topsoil", merge ? "merged" : "only grains", angle, top, table, s.g->Stats().active, s.MassError());
            Check(std::fabs(angle - table) < 7.f, "the dumped heap stands near the table");
        }
    }
}

static void TestFast()
{
    std::printf("Rough handling\n");
    Scene s(65, ESoil::Topsoil, 0.28f);
    s.g->merging = false;
    for (int k = 0; k < 60; ++k) { s.Pour(Vec3(0, 0, 1.f), 0.4f, ESoil::Topsoil, 2.f / 60.f, 0.28f); s.Step(); }
    s.Run(1.f);
    s.fastest = 0.f;
    int through = 0;
    for (int pass = 0; pass < 6; ++pass)
        for (float x = -3.f; x < 3.f;)
        {
            const float n = x + 12.f * kFrame;
            const Vec3 half(0.04f, 1.f, 0.5f);
            s.Step({Box(half, Vec3(x, 0, 0.45f), Vec3(n, 0, 0.45f), Vec3(1, 0, 0), true)});
            for (const Grain& q : s.g->Grains()) through += std::fabs(q.pos.y) < 0.9f && q.pos.z < 0.9f && q.pos.z > 0.f && q.pos.x > x - 0.5f && q.pos.x < x - 0.05f;
            x = n;
        }
    float highest = 0.f;
    for (const Grain& q : s.g->Grains()) highest = std::max(highest, q.pos.z);
    std::printf("  plate at 12 m/s, 6 passes: fastest grain %.1f m/s, %d grain-frames right behind the plate, mass error %.4f kg\n", s.fastest, through, s.MassError());
    Check(s.fastest < 20.1f, "speeds stay near the tool's");
    // Crushed between the ground and a plate, then let go.
    s.fastest = 0.f;
    for (float z = 1.2f; z > 0.1f; z -= 0.02f) s.Step({Box(Vec3(1.5f, 1.5f, 0.05f), Vec3(0, 0, z + 0.02f), Vec3(0, 0, z), Vec3(), false)});
    s.fastest = 0.f;
    s.Run(1.f);
    std::printf("  released from a press: fastest grain %.1f m/s\n", s.fastest);
    Check(s.fastest < 6.f, "no explosion after crushing");
    Check(std::fabs(s.MassError()) < 0.1, "mass conserved");
}

static uint64_t Digest(int threads)
{
    Scene s(65, ESoil::Topsoil, 0.28f, 60000, threads);
    float x = -2.f;
    for (int k = 0; k < 120; ++k) { const float n = x + 0.02f; s.Step({Box(Vec3(0.05f, 1.f, 0.5f), Vec3(x, 0, 0.3f), Vec3(n, 0, 0.3f), Vec3(1, 0, 0), true)}); x = n; }
    uint64_t h = 1469598103934665603ull;
    for (const Grain& q : s.g->Grains()) for (const float v : {q.pos.x, q.pos.y, q.pos.z}) { uint32_t b; std::memcpy(&b, &v, 4); h = (h ^ b) * 1099511628211ull; }
    return h;
}

static void TestTiming()
{
    std::printf("Timing per 1/60 s, every grain awake (a blade goes back and forth through the heap)\n");
    for (const int threads : {0, 4, 2, 1})
        for (const int count : {10000, 30000, 60000})
        {
            if (threads && count != 30000) continue;
            Scene s(129, ESoil::Topsoil, 0.28f, count, threads);
            s.g->merging = false;
            while (s.g->Stats().active < count * 0.98f) { for (int k = 0; k < 4; ++k) s.Pour(Vec3((k % 2) * 2.4f - 1.2f, (k / 2) * 2.4f - 1.2f, 1.5f), 0.9f, ESoil::Topsoil, 0.12f, 0.28f); s.Step(); if (s.tick > 1e3f) break; }
            s.Run(1.f);
            std::vector<float> solve, game;
            float x = -2.f, v = 1.2f;
            for (int k = 0; k < 240; ++k)
            {
                const float n = x + v * kFrame;
                s.Step({Box(Vec3(0.05f, 2.5f, 0.8f), Vec3(x, 0, 0.75f), Vec3(n, 0, 0.75f), Vec3(1, 0, 0), false)});
                x = n; if (std::fabs(x) > 2.f) v = -v;
                solve.push_back(s.g->Stats().solveMs); game.push_back(s.g->Stats().gameMs);
            }
            std::sort(solve.begin(), solve.end()); std::sort(game.begin(), game.end());
            std::printf("  %s threads, %5d grains (%d asleep), %6d pairs: solve %.2f ms median, %.2f p95, %.2f best; game thread %.2f ms\n", threads ? std::to_string(threads).c_str() : "auto",
                s.g->Stats().active, s.g->Stats().asleep, s.g->Stats().pairs / 2, solve[120], solve[228], solve[0], game[120]);
        }
}

// Deposit takes exactly what GrainRoom promised, the rest goes into the columns, and nothing is lost.
static void TestRoom()
{
    TerrainConfig c; c.cellsX = c.cellsY = 65; c.flat = true;
    Terrain t(c);
    Check(GrainRoom(t) == 0.f, "no room without grains");
    EnableGrains(t, 2000);
    const double mass0 = t.TotalMass();
    SoilLoad l; l.volume[int(ESoil::Sand)] = 0.1f; l.moisture = 0.05f;
    const float all = GrainRoom(t);
    t.Deposit(Vec3(0, 0, t.HeightAt(0, 0) + 1.5f), 0.3f, l);
    Check(all > 0.1f && std::fabs(all - GrainRoom(t) - 0.1f) < 1e-4f, "a waiting stream uses up its room");
    l.volume[int(ESoil::Sand)] = 5.f;
    t.Deposit(Vec3(3.f, 0, t.HeightAt(0, 0) + 1.5f), 0.3f, l);
    const float columns = t.HeightAt(3.f, 0.f) - t.HeightAt(-3.f, 0.f);
    Check(GrainRoom(t) < 1e-4f && columns > 0.5f, "what does not fit goes into the columns");
    l.volume[int(ESoil::Sand)] = 5.1f;
    Check(std::fabs(t.TotalMass() - mass0 - l.Mass()) < 0.05, "mass conserved at the limit");
}

// Soil that leaves with a speed lands where that speed carries it; without grains it is Deposit.
static void TestPour()
{
    double at[3] = {};
    for (int k = 0; k < 3; ++k) // off, on at rest, on with 2 m/s
    {
        TerrainConfig c; c.cellsX = c.cellsY = 97; c.flat = true;
        Terrain t(c);
        if (k) EnableGrains(t);
        const double mass0 = t.TotalMass();
        const float z0 = t.HeightAt(0, 0);
        SoilLoad l; l.volume[int(ESoil::Topsoil)] = 0.01f; l.moisture = 0.28f;
        for (int n = 0; n < 60; ++n) { PourSoil(t, Vec3(0, 0, z0 + 1.2f), 0.4f, k == 1 ? Vec3() : Vec3(2.f, 0, -0.5f), l); t.Step(1.f / 60.f); }
        for (int n = 0; n < 240; ++n) t.Step(1.f / 60.f);
        if (t.grains) t.grains->MergeAll();
        Grid& d = t.Data();
        double v = 0; for (int i = 0; i < d.nx * d.ny; ++i) { const double h = std::max(0.f, d.h[i] - z0); v += h; at[k] += h * (d.origin.x + i % d.nx * d.cell); }
        at[k] /= v;
        Check(std::fabs(t.TotalMass() - mass0 - 60.0 * l.Mass()) < 0.1, "poured mass conserved");
    }
    std::printf("Poured from 1.2 m: middle of the heap at %.2f m without grains, %.2f m with grains at rest, %.2f m at 2 m/s\n", at[0], at[1], at[2]);
    Check(std::fabs(at[0]) < 0.1 && std::fabs(at[1]) < 0.1 && at[2] > 0.5 && at[2] < 1.5, "a moving stream lands further on");
}

// The calls a machine makes, with grains off and on: same cut, same load, same loads on the tool.
static void TestMachine()
{
    struct Run { float cut = 0.f, surcharge = 0.f, pushed = 0.f, picked = 0.f, left = 0.f, heap = 0.f; double error = 0.0; int most = 0; };
    const auto go = [](ESoil soil, float moist, float capacity, bool on)
    {
        TerrainConfig c; c.cellsX = c.cellsY = 97; c.flat = true;
        Terrain t(c);
        Grid& d = t.Data();
        for (int i = 0; i < d.nx * d.ny; ++i) { d.col[i].bankSoil[0] = uint8_t(soil); d.moisture[i] = moist; d.col[i].bank[0] = 1.5f; t.Refresh(i); }
        if (on) EnableGrains(t);
        const double mass0 = t.TotalMass();
        const float z0 = t.HeightAt(0, 0), dt = 1.f / 120.f;
        Run r;
        SoilLoad load;
        float x = -4.f, zLast = z0 + 0.1f;
        int n = 0;
        for (int k = 0; k < 720; ++k)
        {
            // 6 m at 1 m/s, 15 cm deep.
            const float x1 = x + dt, z = z0 - 0.15f * std::min(1.f, (x1 + 4.f) / 0.6f);
            EdgeStroke st;
            st.prevA = Vec3(x, -1.5f, zLast); st.prevB = Vec3(x, 1.5f, zLast);
            st.currA = Vec3(x1, -1.5f, z); st.currB = Vec3(x1, 1.5f, z);
            st.facing = Vec3(1, 0, 0); st.faceHeight = 1.f; st.capacity = std::max(0.f, capacity - load.Total());
            Transform pose; pose.pos = Vec3(x1 - 0.05f, 0.f, z + 0.5f);
            const ToolPart plate{Vec3(0.05f, 1.5f, 0.5f), pose, Vec3(1, 0, 0)};
            if (st.capacity <= 0.f || capacity <= 0.f) MoveTool(t, &r, &plate, 1);
            const EdgeResult e = t.CutEdge(st);
            for (int s = 0; s < kSoilCount; ++s) load.volume[s] += e.picked.volume[s];
            if (e.picked.Total() > 0.f) load.moisture = e.picked.moisture;
            if (k > 360) { r.cut += e.cutDepth; r.surcharge += e.surcharge; r.pushed += e.pushedVolume; ++n; }
            x = x1; zLast = z;
            if (k % 2) t.Step(1.f / 60.f);
            if (t.grains) r.most = std::max(r.most, t.grains->Stats().active);
        }
        r.cut /= n; r.surcharge /= n; r.pushed /= n;
        r.picked = load.Total();
        // Tipped out beside, 0.1 m3 at a time.
        const float share = r.picked > 0.f ? std::min(1.f, 0.02f / r.picked) : 0.f;
        for (float done = 0.f; done < 1.f && share > 0.f; done += share)
        {
            SoilLoad part; part.moisture = load.moisture;
            for (int s = 0; s < kSoilCount; ++s) { part.volume[s] = std::min(load.volume[s], load.volume[s] * share / std::max(share, 1.f - done)); load.volume[s] -= part.volume[s]; }
            t.Deposit(Vec3(0.f, 5.5f, z0 + 1.8f), 0.4f, part);
            t.Step(1.f / 60.f);
        }
        r.left = load.Total();
        r.error = t.TotalMass() + load.Mass() - mass0;
        for (int k = 0; k < 360; ++k) t.Step(1.f / 60.f);
        for (int i = 0; i < d.nx * d.ny; ++i) { const float y = d.origin.y + i / d.nx * d.cell; if (y > 3.5f && y < 7.5f) r.heap = std::max(r.heap, d.h[i] - z0 + (t.grains ? t.grains->HeapAt(d.origin.x + i % d.nx * d.cell, y) : 0.f)); }
        std::vector<uint8_t> save;
        t.Save(save);
        r.error = std::max(std::fabs(r.error), std::fabs(t.TotalMass() + load.Mass() - mass0));
        return r;
    };
    struct Case { const char* name; ESoil soil; float moist, capacity; };
    for (const Case& k : {Case{"dozer blade, moist topsoil", ESoil::Topsoil, 0.28f, 0.f}, Case{"dozer blade, dry sand", ESoil::Sand, 0.05f, 0.f},
                          Case{"bucket of 2 m3, moist topsoil", ESoil::Topsoil, 0.28f, 2.f}, Case{"bucket of 2 m3, gravel", ESoil::Gravel, 0.1f, 2.f}})
    {
        const Run a = go(k.soil, k.moist, k.capacity, false), b = go(k.soil, k.moist, k.capacity, true);
        std::printf("Machine calls, %s, grains off / on: cut %.3f / %.3f m, surcharge %.3f / %.3f m, in front %.2f / %.2f m3, load %.2f / %.2f m3, dumped heap %.2f / %.2f m; up to %d grains; mass error %.4f / %.4f kg\n",
            k.name, a.cut, b.cut, a.surcharge, b.surcharge, a.pushed, b.pushed, a.picked, b.picked, a.heap, b.heap, b.most, a.error, b.error);
        Check(b.most > 500, "the soil moves as grains");
        Check(std::fabs(b.cut - a.cut) < 0.02f && std::fabs(b.picked - a.picked) < 0.1f, "same cut and same load");
        Check(std::fabs(b.surcharge - a.surcharge) < 0.3f * a.surcharge + 0.03f, "the heap loads the tool alike");
        Check(k.capacity <= 0.f || b.heap > 0.6f * a.heap, "the dumped heap stands, it does not run flat");
        Check(b.error < 1.0, "mass conserved between ground, grains and load");
    }
}

// The autosave comes in the middle of the work: it may write the grains as ground, but must leave them alone.
static void TestSave()
{
    std::printf("Saving while a blade pushes and soil is poured into a puddle\n");
    struct Work
    {
        Terrain t;
        float x = -4.f, last;
        const float z0;
        static TerrainConfig Flat() { TerrainConfig c; c.cellsX = c.cellsY = 97; c.flat = true; return c; }
        Work() : t(Flat()), last(0.f), z0(t.HeightAt(0, 0))
        {
            Grid& d = t.Data();
            for (int i = 0; i < d.nx * d.ny; ++i) { d.col[i].bankSoil[0] = uint8_t(i % d.nx > 48 ? ESoil::Sand : ESoil::Topsoil); d.moisture[i] = 0.2f; t.Refresh(i); }
            last = z0 + 0.1f;
            t.AddWater(Vec3(0.f, 5.5f, z0), 2.f, 1.5f);
            EnableGrains(t, 12000, 4);
        }
        void Run(int substeps)
        {
            SoilLoad l; l.volume[int(ESoil::Clay)] = 0.012f; l.volume[int(ESoil::Gravel)] = 0.004f; l.moisture = 0.4f;
            for (int k = 0; k < substeps; ++k)
            {
                const float to = x + 1.f / 120.f, z = z0 - 0.2f * std::min(1.f, (to + 4.f) / 0.6f);
                EdgeStroke st;
                st.prevA = Vec3(x, -1.5f, last); st.prevB = Vec3(x, 1.5f, last);
                st.currA = Vec3(to, -1.5f, z); st.currB = Vec3(to, 1.5f, z);
                st.facing = Vec3(1, 0, 0); st.faceHeight = 1.f;
                Transform pose; pose.pos = Vec3(to - 0.05f, 0.f, z + 0.5f);
                const ToolPart plate{Vec3(0.05f, 1.5f, 0.5f), pose, Vec3(1, 0, 0)};
                MoveTool(t, this, &plate, 1);
                t.CutEdge(st);
                x = to; last = z;
                if (k % 2 == 0) t.Step(1.f / 60.f);
                else PourSoil(t, Vec3(0.f, 5.5f, z0 + 1.6f), 0.4f, Vec3(), l); // still on its way when the save comes
            }
        }
        bool Same(Work& o)
        {
            Grid &a = t.Data(), &b = o.t.Data();
            const auto eq = [](const auto& p, const auto& q) { return p.size() == q.size() && (p.empty() || std::memcmp(p.data(), q.data(), p.size() * sizeof(p[0])) == 0); };
            const std::vector<Grain> &g = t.grains->Grains(), &h = o.t.grains->Grains();
            bool same = eq(a.col, b.col) && eq(a.h, b.h) && eq(a.comp, b.comp) && eq(a.moisture, b.moisture) && eq(a.water, b.water) && eq(a.grass, b.grass) && eq(a.touched, b.touched)
                && t.WaterLost() == o.t.WaterLost() && g.size() == h.size();
            for (size_t i = 0; same && i < g.size(); ++i) same = g[i].id == h[i].id && Length(g[i].pos - h[i].pos) == 0.f && Length(g[i].vel - h[i].vel) == 0.f;
            return same;
        }
    };
    Work saved, still, merged;
    for (Work* w : {&saved, &still, &merged}) w->Run(480);
    Check(saved.Same(still), "two worlds with the same work are the same");
    const size_t loose = saved.t.grains->Grains().size();
    const double mass = saved.t.TotalMass();
    std::vector<int> dirty;
    for (Work* w : {&saved, &still}) w->t.ConsumeDirtyChunks(dirty);
    std::vector<uint8_t> file, again, old;
    saved.t.Save(file);
    saved.t.Save(again);
    saved.t.ConsumeDirtyChunks(dirty);
    std::printf("  %zu grains before, %zu after, %.1f KB\n", loose, saved.t.grains->Grains().size(), file.size() / 1024.0);
    Check(loose > 1000 && saved.t.grains->Grains().size() == loose, "the grains stay loose");
    Check(saved.Same(still) && dirty.empty(), "nothing in the world moves, nothing is drawn again");
    Check(file == again, "saved twice, the same file");
    merged.t.grains->MergeAll();
    merged.t.Save(old);
    Check(file == old, "the file holds all soil as ground at rest");
    for (Work* w : {&saved, &still}) w->Run(240);
    Check(saved.Same(still), "the work goes on as if there had been no save");
    Terrain back(Work::Flat());
    Check(back.Load(file.data(), file.size()), "the file loads");
    std::printf("  mass %.4f kg off after loading\n", back.TotalMass() - mass);
    Check(std::fabs(back.TotalMass() - mass) < 1.0, "no soil is made or lost");
}

static void TestParked()
{
    std::printf("A heap comes to rest round a machine that stands in it\n");
    TerrainConfig c; c.cellsX = c.cellsY = 65; c.flat = true;
    Terrain t(c);
    EnableGrains(t, 12000, 4);
    const double before = t.TotalMass();
    const float z0 = t.HeightAt(0, 0), gap = 0.1f;
    Transform pose; pose.pos = Vec3(0.f, 0.f, z0 + gap + 0.45f);
    const ToolPart body{Vec3(1.7f, 1.2f, 0.45f), pose, Vec3(), true};
    SoilLoad l; l.volume[int(ESoil::Sand)] = 0.04f; l.moisture = 0.05f;
    const auto inside = [&] { float h = -1e9f; for (float x = -1.7f; x < 1.75f; x += 0.1f) for (float y = -1.2f; y < 1.25f; y += 0.1f) h = std::max(h, t.HeightAt(x, y) - z0); return h; };
    float most = 0.f;
    size_t loose = 0;
    for (int k = 0; k < 900; ++k)
    {
        MoveTool(t, &body, &body, 1);
        if (k < 120) PourSoil(t, Vec3(0.f, 0.f, z0 + 2.f), 0.6f, Vec3(), l);
        t.Step(kFrame);
        loose = std::max(loose, t.grains->Grains().size());
        most = std::max(most, inside());
    }
    const size_t kept = t.grains->Grains().size();
    for (int k = 0; k < 900; ++k) t.Step(kFrame);
    std::printf("  %zu grains at most, %zu while it stands there, %zu once it is gone; ground %.2f m up under it, %.2f m after; mass %+.4f kg\n", loose, kept, t.grains->Grains().size(), most, inside(), t.TotalMass() - before - 120.0 * l.Mass());
    Check(loose > 1000 && most < gap + 0.08f, "the ground does not rise into the machine"); // 0.08 m: as a clod under a track
    Check(kept < loose, "soil beside it becomes ground");
    Check(t.grains->Grains().empty() && inside() > 0.5f, "once it is gone the heap becomes ground");
    Check(std::fabs(t.TotalMass() - before - 120.0 * l.Mass()) < 1.0, "no soil is made or lost");
}

int main(int argc, char** argv)
{
    void (*const tests[])() = {TestRepose, TestColumn, TestBlade, TestHill, TestBucket, TestFast,
        [] { const uint64_t a = Digest(1), b = Digest(3), c = Digest(8); Check(a == b && b == c, "same grains with 1, 3 and 8 threads"); }, TestTiming, TestDump, TestMachine, TestRoom, TestPour, TestSave, TestParked};
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;
    for (int i = 0; i < int(sizeof(tests) / sizeof(tests[0])); ++i) if (only < 0 || only == i) { tests[i](); std::fflush(stdout); }
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
