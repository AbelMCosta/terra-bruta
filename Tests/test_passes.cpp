// How many passes a machine needs to pack a road, judged as the haul road mission does it (TerraMissions.cpp):
// five points across 5 m with compaction 0.6 or more, no more than 0.25 m between them, slope of 12 % at most.
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test passes -Dirs Terrain,Physics,Vehicle
#include "Terrain/TerrainImpl.h"
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main
#include <string>
#include <thread>

namespace
{
constexpr float kPacked = 0.6f, kCross = 0.25f, kSteep = 0.12f, kShare = 0.95f; // the rules of the mission
constexpr int kStations = 28, kMost = 30;

struct M { const char* name; EVehicle type; float load; bool vibrates; float beside; }; // beside: m from the middle to the outer lines
struct S { const char* name; ESoil soil; float moist; };
enum Site { kFlat, kGraded, kSlope };
const char* const kSite[] = {"as dumped", "graded by the dozer", "10 % slope"};
const M kDozer = {"dozer tracks", EVehicle::Dozer, 0.f, false, 1.4f}, kEmpty = {"truck empty", EVehicle::ArticulatedTruck, 0.f, false, 1.4f},
        kTruck = {"truck, 17 m3", EVehicle::ArticulatedTruck, 17.f, false, 1.4f}, kLoader = {"loader empty", EVehicle::WheelLoader, 0.f, false, 1.4f},
        kRoller = {"roller vibrating", EVehicle::Compactor, 0.f, true, 1.9f}, kStill = {"roller, no vibration", EVehicle::Compactor, 0.f, false, 1.9f};
const S kS[] = {{"topsoil", ESoil::Topsoil, 0.25f}, {"sand", ESoil::Sand, 0.10f}, {"clay", ESoil::Clay, 0.25f}, {"gravel", ESoil::Gravel, 0.10f}, {"wet topsoil", ESoil::Topsoil, 0.5f}};

struct Case
{
    M m;
    S s;
    Site site;
    float lane[4] = {};         // compaction of the best lane after 1, 3, 6 and 10 passes on one line
    float good[kMost + 1] = {}; // share of the road that passes, after each pass on three lines in turn
    float cross[kMost + 1] = {};
    float steep = 0.f;
    int need = -1;
};

// One drive over the strip at 8 km/h, held on its line.
void Pass(World& w, const M& m, float y, bool grade = false)
{
    auto v = w.Make(m.type, 7.f, y);
    if (m.load > 0.f) { SoilLoad l; l.moisture = 0.2f; l.volume[0] = m.load; AddLoad(*v, l); }
    w.Run(0.5f);
    const float x1 = w.At(46.f, y).x, y0 = w.At(0.f, y).y, bed = w.At(4.f, 12.f).z;
    int steps = 0;
    for (float time = 0.f; time < 60.f && v->ModelTransform().pos.x < x1; time += 0.1f)
        w.Run(0.1f, [&]
        {
            const Transform q = v->ModelTransform();
            VehicleInput in = Drive(Clamp((2.2f - v->Telemetry().speed) * 1.5f, 0.f, 1.f));
            in.steer = Clamp(-0.6f * (0.25f * (q.pos.y - y0) + 2.f * q.rot.Rotate({1.f, 0.f, 0.f}).y), -1.f, 1.f);
            if (grade) { in.autoGrade = true; in.gradeNormal = {0.f, 0.f, 1.f}; in.gradePoint = {q.pos.x, y0, bed + 0.35f}; }
            else if ((m.type == EVehicle::Dozer || m.type == EVehicle::WheelLoader) && ++steps < 90) in.hydraulic[0] = 1.f; // tool up
            in.toolAction = m.vibrates;
            v->SetInput(in);
        });
}

void Lay(World& w, const Case& c)
{
    if (c.site == kSlope)
    {
        // The flat site is tilted before anything stands on it: the lowest layer grows towards the far end.
        Grid& g = const_cast<Grid&>(static_cast<Terrain*>(w.t.get())->Data());
        for (size_t i = 0; i < g.col.size(); ++i)
        {
            int low = kBankLayers - 1;
            while (low > 0 && g.col[i].bank[low] <= 0.f) --low;
            const float up = 0.1f * g.cell * float(i % size_t(g.nx));
            g.col[i].bank[low] += up;
            g.h[i] += up;
        }
    }
    SoilLoad l; // about half a metre
    l.moisture = c.s.moist;
    l.volume[int(c.s.soil)] = 2.f;
    for (float x = 14.f; x < 42.f; x += 2.f) for (float y = 2.f; y < 22.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
    w.Run(2.f);
    // Twice over: one cut through half a metre of clay leaves lumps beside the blade, with the old engine as with the stronger one.
    if (c.site == kGraded) for (int round = 0; round < 2; ++round) for (float y : {12.f, 9.5f, 14.5f}) Pass(w, kDozer, y, true);
}

float Lane(World& w, float y)
{
    float c = 0.f;
    for (int i = 0; i < 40; ++i) { const Vec3 p = w.At(20.f + 0.35f * float(i), y); c += w.t->Sample(p.x, p.y).compaction / 40.f; }
    return c;
}

void Run(Case& c)
{
    {
        World w(56.f, 24.f);
        Lay(w, c);
        for (int k = 1, n = 0; k <= 10; ++k)
        {
            Pass(w, c.m, 12.f);
            if (k != 1 && k != 3 && k != 6 && k != 10) continue;
            for (int j = -12; j <= 12; ++j) c.lane[n] = std::max(c.lane[n], Lane(w, 12.f + 0.25f * float(j)));
            ++n;
        }
    }
    World w(56.f, 24.f);
    Lay(w, c);
    const float line[3] = {0.f, -c.m.beside, c.m.beside};
    for (int k = 1; k <= kMost; ++k)
    {
        Pass(w, c.m, 12.f + line[k % 3]);
        int good = 0;
        c.steep = 0.f;
        for (int i = 0; i < kStations; ++i)
        {
            const float x = 20.f + 0.5f * float(i);
            float lo = 1e9f, hi = -1e9f;
            bool ok = true;
            for (float q = -2.5f; q <= 2.51f; q += 1.25f)
            {
                const Vec3 p = w.At(x, 12.f + q);
                lo = std::min(lo, p.z); hi = std::max(hi, p.z);
                ok = ok && w.t->Sample(p.x, p.y).compaction >= kPacked;
            }
            const float slope = std::fabs(w.At(x + 2.f, 12.f).z - w.At(x - 2.f, 12.f).z) / 4.f;
            c.steep = std::max(c.steep, slope);
            c.cross[k] = std::max(c.cross[k], hi - lo);
            good += ok && hi - lo <= kCross && slope <= kSteep;
        }
        c.good[k] = float(good) / kStations;
        if (c.need < 0 && c.good[k] > kShare) c.need = k;
    }
}
} // namespace

int main()
{
    std::vector<Case> all;
    for (const M& m : {kRoller, kStill, kTruck, kEmpty, kLoader, kDozer}) for (const S& s : kS) { Case c; c.m = m; c.s = s; c.site = kFlat; all.push_back(c); }
    for (Site site : {kGraded, kSlope}) for (const M& m : {kRoller, kTruck}) for (const S& s : kS) { Case c; c.m = m; c.s = s; c.site = site; all.push_back(c); }
    std::vector<std::thread> crew;
    const size_t threads = std::max(2u, std::thread::hardware_concurrency() * 3 / 4);
    for (size_t k = 0; k < threads; ++k) crew.emplace_back([&all, k, threads] { for (size_t i = k; i < all.size(); i += threads) Run(all[i]); });
    for (std::thread& t : crew) t.join();

    std::printf("best lane after 1, 3, 6, 10 passes | road: passes until over 95 %% is good; %% good after 3, 6, 8, 30; most across after 8, 30; steepest\n");
    for (const Case& c : all)
    {
        std::printf("%-21s %-12s %-20s %.2f %.2f %.2f %.2f | %3d; %3.0f %3.0f %3.0f %3.0f %%; %.2f %.2f m; %.0f %%\n", c.m.name, c.s.name, kSite[c.site], c.lane[0], c.lane[1], c.lane[2], c.lane[3],
            c.need, 100.f * c.good[3], 100.f * c.good[6], 100.f * c.good[8], 100.f * c.good[30], c.cross[8], c.cross[30], 100.f * c.steep);
        const std::string at = std::string(c.m.name) + ", " + c.s.name + ", " + kSite[c.site];
        const bool wet = c.s.moist > 0.4f;
        if (c.m.vibrates && !wet)
        {
            Check(c.need > 0 && c.need <= 8, (at + ": the road is good within 8 passes").c_str());
            float least = 1.f;
            for (int k = 8; k <= kMost; ++k) least = std::min(least, c.good[k]);
            Check(least > kShare, (at + ": more passes never spoil it").c_str());
        }
        if (c.m.load > 0.f && !wet) Check(c.need > 0 && c.need <= 6, (at + ": a loaded truck packs the road in 6 passes").c_str());
        if (c.m.type == EVehicle::Dozer) Check(c.lane[3] > 0.5f && c.lane[3] < 0.75f, (at + ": wide tracks press lightly").c_str());
    }
    for (size_t i = 0; i < 5; ++i) for (size_t m = 1; m < 6; ++m)
        Check(all[i].lane[3] > all[i + 5 * m].lane[3] - 0.02f, (std::string(all[i].s.name) + ": nothing packs deeper than the vibrating roller, not " + all[i + 5 * m].m.name).c_str());
    std::printf("%d failed\n", gFailed);
    return gFailed ? 1 : 0;
}
