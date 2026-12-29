// The full blade: a dozer pushes for a minute and more. Soil has to roll ahead of the blade and spill round its ends.
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test blade -Dirs Terrain,Physics,Vehicle
#include "Terrain/GrainSim.h"
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main
#include <string>
#pragma warning(disable : 4996) // fopen, getenv

namespace
{
// Limits, set before the grains were changed (28 Dec):
constexpr float kSpeedSlack = 0.5f;  // m/s that a grain may have beyond blade speed and what a fall from the heap's top gives
constexpr float kHighSlack = 0.30f;  // m above the top of heap and blade, blade speed counted as a throw
constexpr float kRiseSlack = 0.10f;  // m that the surface with all grains on it may rise in one step anywhere

const char* gCsv = nullptr;
struct Push
{
    const char* name;
    ESoil soil;
    float moisture;
    bool heap;
    bool mixed = false; // a clay heap behind sand on topsoil
    bool drop;                           // full speed first, then the blade goes down into the soil while it moves
    // results
    int spawned = 0, pairs = 0;
    float sinks = 0.f, entry = 0.f, slowest = 1e9f, under = 0.f;
    double pairMean = 0.0;
    float longest = 0.f; int late = 0;
    float crowd = 0.f, squeeze = 0.f;
    Vec3 fastV;
    double digMean = 0.0;
    int behind = 0, riseAt = 0, fastAt = 0;
    float riseX = 0.f, riseUp = 0.f, fastX = 0.f,  fastZ = 0.f;
    float excess = 0.f, high = 0.f, ahead = 0.f, rise = 0.f, steep = 0.f, speed = 0.f, slip = 0.f, load = 0.f, force = 0.f, still = 0.f;
    double loadMean = 0.0, speedMean = 0.0, solve = 0.0, game = 0.0;
    float solveMax = 0.f, gameMax = 0.f;
    long fast = 0, air = 0, frames = 0;
    int active = 0, most = 0, cap = 0, full = 0;
    double lost = 0.0;
    double soil0[kSoilCount] = {}, soil1[kSoilCount] = {};
    float way = 0.f, repose = 0.f, upright = 1.f;
};

void Masses(Terrain& t, double* out)
{
    const Grid& g = t.Data();
    const double area = double(g.cell) * g.cell;
    for (int s = 0; s < kSoilCount; ++s) out[s] = 0.0;
    for (const Column& c : g.col)
    {
        for (int k = 0; k < kBankLayers; ++k) if (c.bank[k] > 0.f) out[c.bankSoil[k]] += area * c.bank[k];
        for (size_t k = 0; k < sizeof(c.loose) / sizeof(float); ++k) if (c.loose[k] > 0.f) out[c.looseSoil[k]] += area * c.loose[k];
    }
    for (const Clod& c : t.Clods()) if (c.radius > 0.f) out[int(c.soil)] += Ball(c.radius);
    if (t.grains) for (const Grain& q : t.grains->Grains()) (void)q;
    for (int s = 0; s < kSoilCount; ++s) out[s] *= Soils().density[s];
}

void Run(Push& r, float seconds, int threads, float frame)
{
    World w(110.f, 24.f);
    Fill(w, {r.name, r.mixed ? ESoil::Topsoil : r.soil, r.moisture, 0.45f});
    Terrain& t = *static_cast<Terrain*>(w.t.get());
    if (r.mixed)
    {
        SoilLoad sand;
        sand.volume[int(ESoil::Sand)] = 0.5f;
        sand.moisture = 0.05f;
        for (float x = 30.f; x < 70.f; x += 1.5f) for (float y = 7.f; y < 18.f; y += 1.5f) w.t->Deposit(w.At(x, y), 1.2f, sand);
    }
    if (r.heap)
    {
        SoilLoad l;
        l.volume[int(r.soil)] = 1.f;
        l.moisture = r.moisture;
        for (int k = 0; k < 45; ++k) { const float a = 2.4f * k, d = 1.9f * std::sqrt(k / 45.f); const Vec3 p = w.At(26.f + d * std::cos(a), 12.f + d * std::sin(a)); w.t->Deposit(p, 0.9f, l); w.Run(0.1f); }
    }
    w.Run(2.f);
    // As in the game (UTerraGrains): the grains take one step a frame, after the machine. The terrain itself steps 30 times
    // a second; grains that it owns do two steps at once, with twice the way of the blade between them.
    // BLADE_OLD: grains owned by the terrain and the limits as they were counted until 28 Dec, to compare.
    static const bool old = std::getenv("BLADE_OLD") != nullptr;
    std::unique_ptr<GrainField> field;
    if (old) EnableGrains(*w.t, 13333, threads); // the budget of the game: 8 to 10 threads
    else field = CreateGrainField(*w.t, 13333, threads);
    GrainSim& sim = *t.grains;
    const auto calm = [&](float time) { w.Run(time, [&] { if (field) field->Step(kFrame); }); };
    r.cap = sim.Capacity();
    r.repose = Soils().Get(int(r.soil), r.moisture).tanRepose;
    Masses(t, r.soil0);
    const double before = t.TotalMass();
    // BLADE_SHIFT: starts some centimetres further on, because one lucky run proves nothing.
    const char* shift = std::getenv("BLADE_SHIFT");
    auto v = w.Make(EVehicle::Dozer, 12.f + (shift ? float(std::atof(shift)) : 0.f), 12.f);
    calm(1.f);
    float ground = 0.f;
    for (int k = 0; k < 80; ++k) ground += w.At(40.f + 0.5f * k, 12.f).z / 80.f; // beyond the heap
    VehicleInput in = Drive(1.f);
    in.autoGrade = true; // a steady hand on the blade lever
    in.gradeNormal = {0.f, 0.f, 1.f};
    in.gradePoint = w.At(12.f, 12.f);
    in.gradePoint.z = ground - 0.15f;
    const Grid& g = t.Data();
    std::vector<float> was(g.h.size()), now(g.h.size()), tip, tipWas, h1;
    std::vector<Grain> g1;
    int shownFast = 0;
    std::vector<float> tops;
    std::vector<Vec3> velBefore;  // by number of the grain
    std::vector<float> zBefore;
    const std::vector<float> made = g.h;
    Vec3 corners[4];
    float tipSpeed = 0.f;
    const auto surface = [&](std::vector<float>& s) // ground with the soil that lies on it as grains
    {
        s = g.h;
        tipWas = tip;
        tip.assign(g.h.size(), -1e9f);
        for (const Grain& q : sim.Grains())
        {
            const float fx = (q.pos.x - g.origin.x) / g.cell, fy = (q.pos.y - g.origin.y) / g.cell;
            const int x = int(fx), y = int(fy);
            if (x < 0 || y < 0 || x >= g.nx - 1 || y >= g.ny - 1) continue;
            const float a = fx - x, b = fy - y, d = Ball(q.radius) / kGrainPack / (g.cell * g.cell);
            s[size_t(y) * g.nx + x] += d * (1 - a) * (1 - b); s[size_t(y) * g.nx + x + 1] += d * a * (1 - b);
            s[size_t(y + 1) * g.nx + x] += d * (1 - a) * b; s[size_t(y + 1) * g.nx + x + 1] += d * a * b;
            // Falls away with the distance, so that it goes on smoothly when a grain passes from cell to cell.
            for (int k = 0; k < 4; ++k) { const float dx = (k % 2 - a) * g.cell, dy = (k / 2 - b) * g.cell; float& c = tip[size_t(y + k / 2) * g.nx + x + k % 2]; c = std::max(c, q.pos.z + q.radius - std::max(0.f, std::sqrt(dx * dx + dy * dy) - q.radius)); }
        }
        // Grains squeezed into each other hold more than their height shows: seen is what the highest one reaches.
        for (size_t i = 0; i < s.size(); ++i) if (tip[i] > -1e8f)
        {
            const float seen = std::max(g.h[i], tip[i]);
            r.squeeze = std::max(r.squeeze, (s[i] - g.h[i]) / std::max(0.4f, seen - g.h[i]));
            s[i] = std::min(s[i], seen);
        }
    };
    const Vec3 from = v->ModelTransform().pos;
    surface(was);
    float lastLow = 0.f;
    std::FILE* csv = nullptr;
    if (gCsv) { std::string n = std::string(gCsv) + "_" + r.name + ".csv"; std::replace(n.begin(), n.end(), ' ', '_'); csv = std::fopen(n.c_str(), "w"); if (csv) std::fprintf(csv, "frame;speed;blade;depth;sink;spawned;merged;active;asleep;pairs;solve;exchange;load;force;volume;x\n"); }
    for (int f = 0; f < int(seconds / frame); ++f)
    {
        const float s = std::fmod(f * frame, 9.f);
        // Raised a little, up to speed, then down into the soil: every nine seconds.
        if (r.drop) v->SetInput(Tool(s < 0.7f ? 1.f : s < 4.f ? 0.f : s < 6.2f ? -1.f : 0.f, 0.f, 0.f, 0.f, 1.f));
        else v->SetInput(in);
        // BLADE_SPIRAL: the frame lasts as long as the solver of the last one, at least 1/60 s, as in the game.
        static const bool spiral = std::getenv("BLADE_SPIRAL") != nullptr;
        const float dt = spiral ? std::min(0.1f, std::max(frame, (sim.Stats().solveMs + 2.f) * 0.001f)) : frame;
        r.longest = std::max(r.longest, dt); r.late += dt > 1.2f * frame;
        w.p->Tick(dt);
        if (field) field->Step(dt);
        const Vec3 at = v->ModelTransform().pos;
        const VehicleTelemetry tel = v->Telemetry();
        const float blade = std::fabs(tel.speed);
        r.upright = std::min(r.upright, v->ModelTransform().rot.Rotate({0.f, 0.f, 1.f}).z);
        // The blade itself, which swings when the machine rocks. What it has given a grain is worn off by the soil that
        // the grain lies on, and friction does that no faster than tan(repose) times gravity.
        {
            const Transform bt = v->ModelTransform();
            float fastest = 0.f;
            for (int k = 0; k < 4; ++k)
            {
                const Vec3 c = bt.ToWorld({3.f, k & 1 ? 1.6f : -1.6f, k & 2 ? 1.2f : 0.f});
                if (f) fastest = std::max(fastest, Length(c - corners[k]) / dt);
                corners[k] = c;
            }
            tipSpeed = std::max(std::max(fastest, blade), tipSpeed - (old ? 1.f : r.repose) * kGravity * dt);
        }
        ++r.frames;
        r.speedMean += blade; r.loadMean += tel.loadFraction;
        r.load = std::max(r.load, tel.loadFraction); r.force = std::max(r.force, tel.bladeForce); r.slip = std::max(r.slip, tel.slip);
        if (blade < 0.05f) r.still += frame;
        const GrainStats& st = sim.Stats();
        r.solve += st.solveMs; r.game += st.gameMs; r.solveMax = std::max(r.solveMax, st.solveMs); r.gameMax = std::max(r.gameMax, st.gameMs);
        const float low = Compose(v->ModelTransform(), v->Parts().back().local).pos.z - ground;
        const Transform lip = Compose(v->ModelTransform(), v->Parts().back().local);
        const Vec3 ahead1 = lip.ToWorld({0.6f, 0.f, 0.f});
        const float digs = t.HeightAt(ahead1.x, ahead1.y) - lip.pos.z;
        r.digMean += digs;
        if (std::getenv("BLADE_POSE") && f % 20 == 0 && f > 220 && f < 900)
        {
            const Vec3 fw = v->ModelTransform().rot.Rotate({1.f, 0.f, 0.f});
            std::printf("POSE %d v %.2f gear %d rpm %.0f pitch %.0f body z %.2f edge %.2f kN %.0f slip %.2f | ground+heap at", f, tel.speed, tel.gear, tel.rpm, std::asin(fw.z) * 57.3f, at.z - ground, low - 0.32f, tel.bladeForce * 0.001f, tel.slip);
            for (float a = -2.f; a < 6.1f; a += 0.75f) { const Vec3 p(at.x + a, at.y, 0.f); std::printf("  %.2f+%.2f", t.HeightAt(p.x, p.y) - ground, sim.HeapAt(p.x, p.y)); }
            std::printf("\n");
        }
        if (f) r.sinks = std::max(r.sinks, lastLow - low);
        lastLow = low;
        r.spawned = std::max(r.spawned, st.spawned); r.pairs = std::max(r.pairs, st.pairs); r.pairMean += st.pairs;
        if (csv) std::fprintf(csv, "%d;%.3f;%.3f;%.3f;%.4f;%d;%d;%d;%d;%d;%.3f;%.3f;%.2f;%.0f;%.2f;%.1f\n", f, blade, low, digs, r.sinks, st.spawned, st.merged, st.active, st.asleep, st.pairs, st.solveMs, st.gameMs, tel.loadFraction, tel.bladeForce, sim.Mass() / Soils().density[int(r.soil)] * Soils().swell[int(r.soil)], v->ModelTransform().pos.x - w.At(12.f, 12.f).x);
        r.active += st.active / 60;
        if (st.active > 200) { r.crowd = std::max(r.crowd, float(st.pairs) / st.active); } r.most = std::max(r.most, st.active); r.full += st.active >= r.cap - r.cap / 10;
        if (r.drop && s > 3.9f && s < 4.f) r.entry = std::max(r.entry, blade);
        if (r.drop && s > 5.f && f * frame > 4.f) r.slowest = std::min(r.slowest, blade);
        // Grains that went through: below the ground by more than their size, or inside the machine behind the face.
        const Transform tool = Compose(v->ModelTransform(), v->Parts().back().local);
        int behind = 0;
        for (const Grain& q : sim.Grains())
        {
            r.under = std::max(r.under, t.HeightAt(q.pos.x, q.pos.y) - q.pos.z - q.radius);
            const Vec3 l = tool.ToLocal(q.pos);
            behind += l.x < -0.35f && l.x > -1.2f && std::fabs(l.y) < 1.3f && l.z > 0.25f && l.z < 1.2f;
        }
        r.behind = std::max(r.behind, behind);
        // Top of the heap near the blade: calm grains and ground, blade height as the least.
        surface(now);
        const Vec3 fwd = v->ModelTransform().rot.Rotate({1.f, 0.f, 0.f});
        float top = ground + 1.1f;
        for (float a = 0.f; a < 6.f; a += 0.25f) for (float b = -2.f; b < 2.1f; b += 0.25f)
        {
            const float x = (at.x + fwd.x * a - fwd.y * b - g.origin.x) / g.cell, y = (at.y + fwd.y * a + fwd.x * b - g.origin.y) / g.cell;
            const int i = int(y + 0.5f) * g.nx + int(x + 0.5f);
            if (i >= 0 && i < int(now.size())) top = std::max(top, now[size_t(i)]);
        }
        // The crest itself, where a fall begins: the surface above is a mean over a cell. Only grains that go with the heap count.
        for (const Grain& q : sim.Grains()) if (LengthSq(q.vel) < Sq(blade + 0.3f)) top = std::max(top, q.pos.z);
        // A grain on its way down began to fall from where the crest was then: when a heap slides into a pit, its crest is
        // gone before the grains land. As far back as a fall from the crest to the deepest soil lasts.
        tops.push_back(top);
        if (!old)
        {
            float deep = top;
            for (const Grain& q : sim.Grains()) deep = std::min(deep, q.pos.z);
            const size_t back = size_t(std::sqrt(2.f * (top - deep) / kGravity) / dt) + 1;
            for (size_t k = tops.size() - std::min(tops.size(), back); k < tops.size(); ++k) top = std::max(top, tops[k]);
        }
        for (const Grain& q : sim.Grains())
        {
            const float speed = Length(q.vel);
            float allowed = tipSpeed + std::sqrt(2.f * kGravity * std::max(0.f, top - q.pos.z));
            float reach = top + tipSpeed * tipSpeed / (2.f * kGravity);
            const int i = int((q.pos.y - g.origin.y) / g.cell + 0.5f) * g.nx + int((q.pos.x - g.origin.x) / g.cell + 0.5f);
            if (!old)
            {
                // Inertia: a grain that was thrown by the blade keeps that speed, plus what gravity gives, also when the blade
                // has stopped since. Only the part of its speed that was allowed is carried on, so nothing can creep up.
                if (q.id >= velBefore.size()) { velBefore.resize(q.id + 1000); zBefore.resize(q.id + 1000, -1e9f); }
                const Vec3 had = velBefore[q.id];
                allowed = std::max(allowed, Length(had + Vec3(0.f, 0.f, -kGravity * dt)));
                reach = std::max(reach, zBefore[q.id] + Dot(had, had) / (2.f * kGravity));
                velBefore[q.id] = q.vel * std::min(1.f, allowed / std::max(speed, 1e-4f));
                zBefore[q.id] = std::min(q.pos.z, reach);
            }
            if (speed - allowed > kSpeedSlack) ++r.fast;
            if (i >= 0 && i < int(now.size()) && q.pos.z > now[size_t(i)] + 0.25f) ++r.air;
            if (speed - allowed > 1.f && std::getenv("BLADE_FAST") && shownFast++ < 25)
            {
                const Transform tl = Compose(v->ModelTransform(), v->Parts().back().local);
                const Vec3 l = tl.ToLocal(q.pos);
                const Grain* o = nullptr;
                for (const Grain& p : g1) if (p.id == q.id) o = &p;
                std::printf("FAST f %d id %u r %.3f soil %d ahead %.2f side %.2f up %.2f above ground %.2f, at blade %.2f %.2f %.2f: v %.1f %.1f %.1f before %.1f %.1f %.1f, blade %.2f pitch %.0f lost %d\n", f, q.id, q.radius, int(q.soil), q.pos.x - at.x, q.pos.y - at.y, q.pos.z - ground, q.pos.z - t.HeightAt(q.pos.x, q.pos.y), l.x, l.y, l.z,
                    q.vel.x, q.vel.y, q.vel.z, o ? o->vel.x : 99.f, o ? o->vel.y : 99.f, o ? o->vel.z : 99.f, blade, std::asin(fwd.z) * 57.3f, sim.Stats().merged);
            }
            if (speed - allowed > r.excess) { r.excess = speed - allowed; r.fastAt = f; r.fastX = (q.pos.x - at.x) * fwd.x + (q.pos.y - at.y) * fwd.y; r.fastZ = q.pos.z - ground; r.fastV = q.vel; }
            r.high = std::max(r.high, q.pos.z - reach);
            r.ahead = std::max(r.ahead, (q.pos.x - at.x) * fwd.x + (q.pos.y - at.y) * fwd.y);
        }
        // A steep front that moves on lifts the cell it enters by its own height: that is motion. A tower is soil that
        // stands higher than anything beside it stood a step before.
        for (int y = 1; y < g.ny - 1; ++y) for (int x = 1; x < g.nx - 1; ++x)
        {
            const size_t i = size_t(y) * g.nx + x;
            if (now[i] - was[i] < std::min(r.rise, kRiseSlack)) continue;
            float beside = -1e9f;
            float grain = -1e9f;
            for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) { const size_t j = i + dy * g.nx + dx; beside = std::max(beside, was[j]); grain = std::max(grain, tipWas[j]); }
            // A grain that lay higher next door and rolls down into this cell raises nothing. Ground that rises always counts.
            if (g.h[i] - beside < kRiseSlack) beside = std::max(beside, grain);
            if (now[i] - beside > kRiseSlack && std::getenv("BLADE_RISE")) std::printf("UP f %d x %.2f y %.2f: %+.2f, pitch %.0f, tip %.2f squeezed %.2f | ground %.2f -> %.2f, surface %.2f -> %.2f, merged %d spawned %d active %d speed %.2f\n", f, g.origin.x + x * g.cell - at.x, g.origin.y + y * g.cell - at.y, now[i] - beside, std::asin(fwd.z) * 57.3f, tip[i] > -1e8f ? tip[i] - ground : -9.f, tip[i] > -1e8f ? (now[i] - g.h[i]) : 0.f, h1.empty() ? 0.f : h1[i] - ground, g.h[i] - ground, was[i] - ground, now[i] - ground, st.merged, st.spawned, st.active, blade);
            if (now[i] - beside > r.rise) { r.rise = now[i] - beside; r.riseAt = f; r.riseX = g.origin.x + x * g.cell - at.x; r.riseUp = now[i] - ground; }
        }
        if (std::getenv("BLADE_TRACE"))
        {
            static int rises = 0, fasts = 0;
            static std::vector<float> h0; static std::vector<Grain> g0;
            static int m0 = 0;
            size_t worst = 0;
            for (size_t i = 0; i < now.size(); ++i) if (now[i] - was[i] > now[worst] - was[worst]) worst = i;
            if (!h0.empty() && now[worst] - was[worst] > 0.4f && rises++ < 12)
                std::printf("RISE f %d at %.2f m ahead %.2f side: surface %+.2f, ground %.2f -> %.2f, grains on it %.2f -> %.2f, active %d (%d before), merged %d, spawned %d, repose ground\n", f, g.origin.x + (worst % g.nx) * g.cell - at.x, g.origin.y + (worst / g.nx) * g.cell - at.y,
                    now[worst] - was[worst], h0[worst] - ground, g.h[worst] - ground, was[worst] - h0[worst], now[worst] - g.h[worst], st.active, m0, st.merged, st.spawned);
            for (const Grain& q : sim.Grains())
            {
                if (fasts > 14 || Length(q.vel) < blade + 5.f) continue;
                const Grain* o = nullptr;
                for (const Grain& p : g0) if (p.id == q.id) o = &p;
                float near = 1e9f; int close = 0; float deep = 0.f;
                for (const Grain& p : sim.Grains()) if (p.id != q.id) { const float d = Length(p.pos - q.pos) - p.radius - q.radius; near = std::min(near, d); close += d < 0.f; if (d < 0.f) deep -= d; }
                std::printf("FAST f %d id %u r %.3f at %.2f ahead %.2f side %.2f up: v %.1f %.1f %.1f, before %.1f %.1f %.1f moved %.2f, contacts %d, overlap %.3f m, active %d\n", f, q.id, q.radius, q.pos.x - at.x, q.pos.y - at.y, q.pos.z - ground, q.vel.x, q.vel.y, q.vel.z,
                    o ? o->vel.x : 99.f, o ? o->vel.y : 99.f, o ? o->vel.z : 99.f, o ? Length(q.pos - o->pos) : -1.f, close, deep, st.active);
                ++fasts;
            }
            double over = 0; int deepest = 0; if (f % 60 == 0) { for (const Grain& q : sim.Grains()) { int c = 0; for (const Grain& p : sim.Grains()) if (p.id > q.id) { const float d = q.radius + p.radius - Length(p.pos - q.pos); if (d > 0.3f * q.radius) { over += d; ++c; } } deepest += c; }
                std::printf("SEC %d active %d deep pairs %d, load %.2f v %.2f, blade x to first ground above edge\n", f / 60, st.active, deepest, tel.loadFraction, blade); }
            h0 = g.h; g0 = sim.Grains(); m0 = st.active;
        }
        std::swap(was, now);
        h1 = g.h;
        if (std::getenv("BLADE_FAST")) g1 = sim.Grains();
        if (at.x > w.At(100.f, 0.f).x) break;
    }
    r.way = Length(v->ModelTransform().pos - from);
    if (csv) std::fclose(csv);
    v->SetInput(VehicleInput());
    calm(12.f);
    sim.MergeAll();
    calm(4.f);
    sim.MergeAll(); // the blade still stands in the soil and has loosened some again
    for (int k = 0; k < 360; ++k) t.Step(1.f / 60.f); // what was just laid down slides to rest; the machine is not asked again
    // The steepest slope of loose soil over half a metre, once all is calm.
    // Not in the corners of the site. Rolled fill stands steeper than a dumped heap: by as much as its cohesion
    // gives, the rule of TerrainCollapse.cpp.
    for (int y = 12; y < g.ny - 12; ++y) for (int x = 12; x < g.nx - 40; ++x)
    {
        const int i = y * g.nx + x;
        if (LooseHeight(g.col[size_t(i)], g.comp[size_t(i)]) < 0.3f) continue;
        if (std::fabs(g.h[size_t(i)] - made[size_t(i)]) < 0.02f) continue; // as it was laid down
        // Not where the machine still holds the soil up.
        const Vec3 m = v->ModelTransform().pos;
        if (std::fabs(g.origin.x + x * g.cell - m.x) < 5.f && std::fabs(g.origin.y + y * g.cell - m.y) < 3.5f) continue;
        // Each of the two steps down belongs to the cell above it: a rolled lip under loose crumbs stands by its own cohesion.
        const auto Stand = [&](int c) { const float comp = g.comp[size_t(c)]; const int soil = LooseSoil(g.col[size_t(c)]); return comp * comp * std::min(2.f * Soils().Get(soil, g.moisture[size_t(c)]).cohesion / (Soils().density[soil] * kGravity), 0.6f); };
        const float comp = g.comp[size_t(i)];
        for (const int j : {i + 2, i - 2, i + 2 * g.nx, i - 2 * g.nx}) { const float a = (g.h[size_t(i)] - g.h[size_t(j)] - Stand(i) - (LooseHeight(g.col[size_t((i + j) / 2)], g.comp[size_t((i + j) / 2)]) > 0.f ? Stand((i + j) / 2) : 0.f)) / (2.f * g.cell); if (a > 1.15f * r.repose && std::getenv("BLADE_STEEP")) std::printf("STEEP %.2f mid comp %.2f loose %.2f, low comp %.2f loose %.2f at %.2f %.2f: h %.2f, next %.2f %.2f, comp %.2f moist %.2f soil %d, machine %.1f %.1f\n", a, g.comp[size_t((i + j) / 2)], LooseHeight(g.col[size_t((i + j) / 2)], g.comp[size_t((i + j) / 2)]), g.comp[size_t(j)], LooseHeight(g.col[size_t(j)], g.comp[size_t(j)]), g.origin.x + x * g.cell, g.origin.y + y * g.cell, g.h[size_t(i)], g.h[size_t((i + j) / 2)], g.h[size_t(j)], comp, g.moisture[size_t(i)], LooseSoil(g.col[size_t(i)]), m.x, m.y); r.steep = std::max(r.steep, a); }
    }
    Masses(t, r.soil1);
    r.lost = t.TotalMass() - before;
}
}

int main(int argc, char** argv)
{
    const float seconds = argc > 1 ? float(std::atof(argv[1])) : 60.f;
    const int threads = argc > 2 ? std::atoi(argv[2]) : 4, only = argc > 3 ? std::atoi(argv[3]) : -1;
    const float frame = argc > 4 ? float(std::atof(argv[4])) : kFrame;
    if (argc > 5) gCsv = argv[5];
    std::vector<Push> all;
    const struct { const char* name[4]; ESoil soil; float moisture; } soils[] = {{{"dry sand", "dry sand, heap", "dry sand, drop", "dry sand, heap, drop"}, ESoil::Sand, 0.05f},
        {{"topsoil", "topsoil, heap", "topsoil, drop", "topsoil, heap, drop"}, ESoil::Topsoil, 0.25f}, {{"moist clay", "moist clay, heap", "moist clay, drop", "moist clay, heap, drop"}, ESoil::Clay, 0.35f}};
    for (const auto& s : soils) for (int k = 0; k < 4; ++k) { Push p; p.name = s.name[k]; p.soil = s.soil; p.moisture = s.moisture; p.heap = k & 1; p.drop = k > 1; all.push_back(p); }
    { Push p; p.name = "clay over sand"; p.soil = ESoil::Clay; p.moisture = 0.35f; p.heap = p.mixed = true; p.drop = false; all.push_back(p); }
    if (only >= 0) { all[0] = all[size_t(only)]; all.resize(1); }
    std::vector<std::thread> crew;
    for (Push& r : all) crew.emplace_back([&] { Run(r, seconds, threads, frame); });
    for (std::thread& c : crew) c.join();
    for (const Push& r : all)
    {
        const double n = double(std::max(r.frames, 1L));
        std::printf("%s: %.0f s, %.1f m, %.2f m/s, blade load %.0f %% (max %.0f), force max %.0f kN, slip max %.2f, standing %.1f s\n", r.name, n * frame, r.way, r.speedMean / n, 100.0 * r.loadMean / n, 100.f * r.load, r.force * 0.001f, r.slip, r.still);
        std::printf("    grains: beyond the allowed speed by %.2f m/s, %.2f per frame too fast, %.0f per frame in the air, %.2f m too high, %.1f m ahead of the machine; at most %d of %d, near the limit %.0f %% of the time\n", r.excess, r.fast / n, r.air / n, r.high, r.ahead, r.most, r.cap, 100.0 * r.full / n);
        std::printf("    ground: surface rises %.2f m at most in a step, steepest %.2f (repose %.2f); mass %+.2f kg\n   ", r.rise, r.steep, r.repose, r.lost);
        for (int s = 0; s < kSoilCount; ++s) if (std::fabs(r.soil1[s] - r.soil0[s]) > 0.5) std::printf(" soil %d %+.0f kg", s, r.soil1[s] - r.soil0[s]);
        std::printf("\n    time per frame: solver %.2f ms (max %.2f), exchange %.2f ms (max %.2f)\n", r.solve / n, r.solveMax, r.game / n, r.gameMax);
        std::printf("    fastest in frame %d, %.1f m ahead, %.2f m up, %.1f %.1f %.1f m/s; highest rise in frame %d, %.1f m ahead, to %.2f m\n", r.fastAt, r.fastX, r.fastZ, r.fastV.x, r.fastV.y, r.fastV.z, r.riseAt, r.riseX, r.riseUp);
        std::printf("    blade %.2f m deep on average\n", r.digMean / n);
        std::printf("    longest frame %.1f ms, %d of %ld late\n", r.longest * 1000.f, r.late, r.frames);
        std::printf("    squeezed %.1f times\n", r.squeeze);
        std::printf("    per step: contacts per grain at most %.1f, %d grains made at most, %d contacts at most (mean %.0f), blade sinks %.3f m at most; deepest grain %.3f m below the ground, %d behind the face\n", r.crowd, r.spawned, r.pairs, r.pairMean / n, r.sinks, r.under, r.behind);
        if (r.drop) std::printf("    speed at entry %.2f m/s, slowest after it %.2f m/s\n", r.entry, r.slowest);
        Check(r.excess < kSpeedSlack, "no grain is faster than blade and fall explain");
        Check(r.high < kHighSlack, "no grain is thrown above the heap");
        Check(r.rise < kRiseSlack, "the surface never jumps up");
        // Not where the driver himself holds the lever down: that digs a pit.
        std::printf("    leant by up to %.0f deg\n", std::acos(Clamp(r.upright, -1.f, 1.f)) * 57.3f);
        if (!r.drop) Check(r.upright > 0.7f, "auto-grade does not climb the heap and tip the machine over");
        else Check(r.upright > 0.3f, "with the blade held down it digs a pit but does not turn over");
        Check(r.steep < 1.15f * r.repose, "no slope steeper than the soil can lie");
        double turned = 0.0;
        for (int s = 0; s < kSoilCount; ++s) turned = std::max(turned, std::fabs(r.soil1[s] - r.soil0[s]));
        Check(turned < 5.0 && std::fabs(r.lost) < 5.0, "every soil keeps its mass");
    }
    std::printf("%d failed\n", gFailed);
    return gFailed ? 1 : 0;
}
