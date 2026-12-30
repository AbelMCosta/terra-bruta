// Vehicle behaviour on the real terrain and physics cores. Prints what it measures.
//   test.exe          all tests
//   test.exe name     only the tests whose name contains `name`
#include "IVehicle.h"
#include "Vehicle/VehicleSim.h"
#include "Terrain/TerrainGrains.h"
#include "Terrain/ToolSurfaces.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>

using namespace terra;

namespace
{
int gFailed = 0;
void Check(bool ok, const char* what)
{
    std::printf("    %s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++gFailed;
}
constexpr float kFrame = 1.f / 60.f;
constexpr float kDeg = 180.f / kPi;
const char* kNames[] = {"dozer", "loader", "excavator", "truck", "compactor", "bike", "trailer"};

struct World
{
    std::unique_ptr<ITerrain> t;
    std::unique_ptr<IPhysics> p;
    // compaction 0.9: a rolled road, for tests of the machine rather than of the ground
    World(float lengthX, float lengthY, float compaction = 0.45f)
    {
        TerrainConfig c;
        c.cellsX = int(lengthX * 4.f) + 1;
        c.cellsY = int(lengthY * 4.f) + 1;
        c.flat = true;
        c.flatCompaction = compaction;
        t = CreateTerrain(c);
        p = CreatePhysics(*t);
    }
    Vec3 At(float x, float y) const // metres from the low corner
    {
        const Vec3 o = t->Origin();
        return {o.x + x, o.y + y, t->HeightAt(o.x + x, o.y + y)};
    }
    std::unique_ptr<IVehicle> Make(EVehicle type, float x, float y, float yaw = 0.f) { return CreateVehicle(type, *p, At(x, y), yaw); }
    void Run(float seconds, const std::function<void()>& each = nullptr)
    {
        for (int i = 0; i < int(seconds / kFrame + 0.5f); ++i)
        {
            if (each) each();
            p->Tick(kFrame);
        }
    }
};

float Tilt(const IVehicle& v) { return std::acos(Clamp(v.ModelTransform().rot.Rotate({0.f, 0.f, 1.f}).z, -1.f, 1.f)) * kDeg; }
VehicleInput Drive(float throttle, float steer = 0.f, float brake = 0.f)
{
    VehicleInput i;
    i.throttle = throttle;
    i.steer = steer;
    i.brake = brake;
    return i;
}
VehicleInput Tool(float a, float b = 0.f, float c = 0.f, float d = 0.f, float throttle = 0.f)
{
    VehicleInput i;
    i.throttle = throttle;
    i.hydraulic[0] = a; i.hydraulic[1] = b; i.hydraulic[2] = c; i.hydraulic[3] = d;
    return i;
}

void Settle()
{
    for (int k = 0; k < int(EVehicle::Count); ++k)
    {
        World w(48.f, 32.f);
        auto v = w.Make(EVehicle(k), 24.f, 16.f, 0.4f);
        w.Run(3.f);
        const Vec3 a = v->ModelTransform().pos;
        const auto t0 = std::chrono::steady_clock::now();
        w.Run(10.f);
        const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 600.0;
        const Vec3 b = v->ModelTransform().pos;
        std::printf("  %-9s drift %.3f m, sink %.3f m, tilt %.2f deg, parked %.0f us/frame\n", kNames[k],
            Length(Vec3(b.x - a.x, b.y - a.y, 0.f)), a.z - b.z, Tilt(*v), us);
        Check(Length(Vec3(b.x - a.x, b.y - a.y, 0.f)) < 0.03f && Tilt(*v) < 4.f, "settles upright without drift");
    }
}

void Slope()
{
    // Parked across and along a 12 degree slope.
    for (int k = 0; k < int(EVehicle::Count); ++k)
    {
        World w(48.f, 32.f);
        const float base = w.t->HeightAt(w.At(24.f, 16.f).x, w.At(24.f, 16.f).y);
        for (int y = 0; y < w.t->CellsY(); ++y)
            for (int x = 0; x < w.t->CellsX(); ++x) w.t->SetHeight(x, y, base + (x - w.t->CellsX() / 2) * 0.25f * 0.21f);
        auto v = w.Make(EVehicle(k), 24.f, 16.f, 0.5f);
        w.Run(2.f);
        const Vec3 a = v->ModelTransform().pos;
        w.Run(6.f);
        const float d = Length(v->ModelTransform().pos - a);
        std::printf("  %-9s moved %.3f m in 6 s on 12 deg\n", kNames[k], d);
        Check(d < 0.08f, "parking hold on a slope");
    }
}

void Speed()
{
    struct Want { float top, lo, hi, accel; } want[] = {
        {0, 2.4f, 3.4f, 4.f}, {0, 8.5f, 11.8f, 14.f}, {0, 1.2f, 1.8f, 4.f}, {0, 12.f, 17.f, 30.f}, {0, 2.6f, 4.0f, 6.f}, {0, 26.f, 40.f, 6.5f}};
    for (int k = 0; k < 6; ++k)
    {
        const float length = k == 5 ? 900.f : (k == 3 || k == 1 ? 480.f : 90.f);
        World w(length, 20.f, 0.9f);
        auto v = w.Make(EVehicle(k), 12.f, 10.f);
        w.Run(1.f);
        v->SetInput(Drive(1.f));
        float reach = 0.f, best = 0.f, time = 0.f;
        const float goal = 0.8f * want[k].lo;
        w.Run(k == 5 ? 24.f : (k == 3 ? 34.f : (k == 1 ? 26.f : 14.f)), [&]
        {
            time += kFrame;
            const float s = v->Telemetry().speed;
            best = std::max(best, s);
            if (reach == 0.f && s > goal) reach = time;
        });
        const VehicleTelemetry t = v->Telemetry();
        std::printf("  %-9s top %.1f km/h, %.1f km/h after %.1f s, gear %d, %.0f rpm, slip %.2f, tilt %.1f, fuel %.4f\n",
            kNames[k], best * 3.6f, goal * 3.6f, reach, t.gear, t.rpm, t.slip, Tilt(*v), t.fuel);
        Check(best > want[k].lo && best < want[k].hi && reach > 0.f && reach < want[k].accel, "top speed and acceleration");
        const float before = v->Telemetry().speed;
        const Vec3 a = v->ModelTransform().pos;
        float stop = 0.f;
        w.Run(8.f, [&] { v->SetInput(Drive(0.f, 0.f, 1.f)); if (v->Telemetry().speed > 0.15f) stop += kFrame; });
        std::printf("            braking from %.1f km/h: %.1f s, %.1f m\n", before * 3.6f, stop, Length(v->ModelTransform().pos - a));
        Check(std::fabs(v->Telemetry().speed) < 0.1f && Tilt(*v) < 6.f, "brakes to a stop");
        v->SetInput(Drive(-1.f));
        w.Run(4.f);
        std::printf("            reverse %.1f km/h\n", v->Telemetry().speed * 3.6f);
        Check(v->Telemetry().speed < -0.5f, "reverses");
    }
}

void Steering()
{
    for (int k = 0; k < 6; ++k)
    {
        World w(110.f, 110.f);
        auto v = w.Make(EVehicle(k), 40.f, 40.f);
        w.Run(1.f);
        float yaw = 0.f, last = 0.f, lean = 0.f;
        const Vec3 a = v->ModelTransform().pos;
        const float seconds = k == 0 || k == 2 ? 8.f : 9.f;
        w.Run(seconds, [&]
        {
            v->SetInput(Drive(k == 0 || k == 2 ? 0.f : 0.4f, 1.f));
            const Vec3 f = v->ModelTransform().rot.Rotate({1.f, 0.f, 0.f});
            const float y = std::atan2(f.y, f.x);
            float d = y - last;
            if (d > kPi) d -= 2.f * kPi;
            if (d < -kPi) d += 2.f * kPi;
            yaw += d;
            last = y;
            lean = std::max(lean, Tilt(*v));
        });
        const float moved = Length(v->ModelTransform().pos - a);
        std::printf("  %-9s turned %.0f deg right in %.0f s, centre moved %.1f m, tilt %.1f (max %.1f), %.1f km/h\n", kNames[k], yaw * kDeg, seconds, moved, Tilt(*v), lean, v->Telemetry().speed * 3.6f);
        Check(yaw > 0.7f && Tilt(*v) < 45.f, "turns right");
        if (k == 0 || k == 2) Check(moved < 2.f, "counter-rotates on the spot");
    }
}

void Dozer()
{
    World w(70.f, 32.f);
    auto v = w.Make(EVehicle::Dozer, 12.f, 16.f);
    w.Run(1.f);
    const double mass0 = w.t->TotalMass();
    const float ground = w.At(30.f, 16.f).z;
    v->SetInput(Drive(1.f));
    w.Run(4.f);
    const float freeSpeed = v->Telemetry().speed;
    v->SetInput(Tool(-0.55f, 0.f, 0.f, 0.f, 1.f));
    w.Run(1.6f);
    float heap = 0.f, force = 0.f, slow = 10.f, slip = 0.f, blade = 0.f;
    int n = 0;
    v->SetInput(Tool(0.f, 0.f, 0.f, 0.f, 1.f));
    w.Run(9.f, [&]
    {
        const VehicleTelemetry t = v->Telemetry();
        heap = std::max(heap, t.loadFraction);
        force = std::max(force, t.bladeForce);
        slow = std::min(slow, t.speed);
        slip = std::max(slip, t.slip);
        blade += t.speed;
        ++n;
    });
    const Vec3 at = v->ModelTransform().pos;
    float cut = 0.f;
    for (float x = at.x - 6.f; x < at.x + 1.f; x += 0.5f) cut = std::max(cut, ground - w.t->HeightAt(x, at.y));
    std::printf("  free %.1f km/h, cutting mean %.1f min %.1f km/h, blade load %.0f %%, force %.0f kN, slip %.2f, cut %.2f m, tilt %.1f\n",
        freeSpeed * 3.6f, blade / n * 3.6f, slow * 3.6f, heap * 100.f, force * 0.001f, slip, cut, Tilt(*v));
    Check(cut > 0.08f && heap > 0.35f, "cuts and builds a blade load");
    Check(blade / n < 0.75f * freeSpeed || slip > 0.4f, "slows or slips under load");
    std::printf("  terrain mass change %.3f kg\n", w.t->TotalMass() - mass0);
    Check(std::fabs(w.t->TotalMass() - mass0) < 1e-6 * mass0 + 5.0, "mass conserved");
}

void AutoGrade()
{
    World w(70.f, 32.f);
    // Bumpy ground, target plane with a 3 % slope through it.
    for (int y = 0; y < w.t->CellsY(); ++y)
        for (int x = 0; x < w.t->CellsX(); ++x)
        {
            const Vec3 p = w.At(x * 0.25f, y * 0.25f);
            w.t->SetHeight(x, y, p.z + 0.10f * std::sin(x * 0.25f * 0.9f) + 0.04f * std::sin(y * 0.25f * 0.7f));
        }
    auto v = w.Make(EVehicle::Dozer, 10.f, 16.f);
    w.Run(1.f);
    VehicleInput in = Drive(0.55f);
    in.autoGrade = true;
    in.gradeNormal = Normalize(Vec3(-0.01f, 0.f, 1.f));
    in.gradePoint = w.At(12.f, 16.f);
    in.gradePoint.z = 0.f;
    for (int i = 0; i < 100; ++i) in.gradePoint.z += w.At(10.f + i * 0.4f, 16.f).z * 0.01f;
    in.gradePoint.z -= 0.10f + 0.2f;
    in.gradePoint.z += 0.17f;
    v->SetInput(in);
    w.Run(24.f);
    const Vec3 end = v->ModelTransform().pos;
    float err = 0.f, worst = 0.f;
    int n = 0;
    for (float x = w.At(19.f, 0.f).x; x < end.x + 1.5f; x += 0.25f)
        for (float y = -0.4f; y <= 0.41f; y += 0.4f)
        {
            const float plane = in.gradePoint.z + 0.01f * (x - in.gradePoint.x);
            const float e = std::fabs(w.t->HeightAt(x, end.y + y) - plane);
            err += e;
            worst = std::max(worst, e);
            ++n;
        }
    std::printf("  %.1f m graded, mean error %.3f m, worst %.3f m\n", end.x - w.At(19.f, 0.f).x, err / std::max(1, n), worst);
    Check(n > 60 && err / n < 0.04f && worst < 0.12f, "auto-grade follows the plane");
}

// Up a 20 % grade with a cut too thick for the machine: the blade gives way to the load, however far the grade has risen
// between the tracks and the edge.
void GradeUp()
{
    World w(60.f, 24.f);
    constexpr float kRise = 0.2f;
    for (int y = 0; y < w.t->CellsY(); ++y)
        for (int x = 0; x < w.t->CellsX(); ++x) w.t->SetHeight(x, y, 40.f + kRise * x * 0.25f);
    const auto field = CreateGrainField(*w.t, 13333, 2);
    auto v = w.Make(EVehicle::Dozer, 12.f, 12.f);
    const auto step = [&] { field->Step(kFrame); };
    w.Run(1.5f, step);
    VehicleInput in = Drive(1.f);
    in.autoGrade = true;
    in.gradeNormal = Normalize(Vec3(-kRise, 0.f, 1.f));
    in.gradePoint = w.At(12.f, 12.f);
    in.gradePoint.z -= 0.3f;
    v->SetInput(in);
    const float from = v->ModelTransform().pos.x;
    w.Run(25.f, step);
    const float way = v->ModelTransform().pos.x - from;
    std::printf("  %.1f m up the grade in 25 s, tilt %.0f deg\n", way, Tilt(*v));
    Check(way > 4.9f, "auto-grade gives way to the load uphill too"); // 4.1 to 4.5 m when it was held down
}

void Loader()
{
    World w(60.f, 32.f);
    // A stockpile of loose gravel.
    SoilLoad heap;
    heap.volume[int(ESoil::Gravel)] = 6.f;
    for (int i = 0; i < 8; ++i) { w.t->Deposit(w.At(32.f + 0.4f * (i % 4), 16.f + 1.2f * (i / 4 - 0.5f)), 2.f, heap); w.Run(0.2f); }
    w.Run(1.f);
    auto v = w.Make(EVehicle::WheelLoader, 18.f, 16.f);
    w.Run(1.f);
    const double before = w.t->TotalMass() + v->Load().Mass();
    v->SetInput(Tool(-1.f, -0.65f)); // arms down, bucket flat
    w.Run(0.9f);
    v->SetInput(Tool(0.f, 0.f, 0.f, 0.f, 0.7f));
    w.Run(7.f);
    std::printf("  crowding: load %.2f m3, force %.0f kN, speed %.2f\n", v->Load().Total(), v->Telemetry().bladeForce * 0.001f, v->Telemetry().speed);
    v->SetInput(Tool(0.25f, 0.8f, 0.f, 0.f, 0.6f));
    w.Run(2.5f);
    v->SetInput(Tool(0.6f, 0.f));
    w.Run(1.f);
    v->SetInput(Tool(0.f, 0.f, 0.f, 0.f, -0.7f));
    w.Run(3.f);
    v->SetInput(VehicleInput());
    w.Run(1.f);
    const float load = v->Load().Total(), mass = v->Telemetry().loadMass;
    std::printf("  lifted %.2f m3, %.0f kg, tilt %.1f deg\n", load, mass, Tilt(*v));
    Check(load > 1.5f && load < 3.3f, "fills the bucket from a pile");
    const double held = w.t->TotalMass() + mass;
    std::printf("  terrain + load change %.2f kg\n", held - before);
    Check(std::fabs(held - before) < 20.0, "picked mass conserved");
    v->SetInput(Tool(1.f));
    w.Run(3.f);
    const double empty = w.t->TotalMass();
    v->SetInput(Tool(0.f, -1.f));
    w.Run(4.f);
    std::printf("  dumped %.0f of %.0f kg, left %.3f m3\n", w.t->TotalMass() - empty, mass, v->Load().Total());
    Check(v->Load().Total() < 0.02f && std::fabs(w.t->TotalMass() - empty - mass) < 20.0, "dumps the same mass");
}

void Excavator()
{
    World w(50.f, 40.f);
    auto v = w.Make(EVehicle::Excavator, 18.f, 20.f);
    w.Run(1.f);
    const double before = w.t->TotalMass();
    const float ground = w.At(24.f, 20.f).z;
    float volume = 0.f, stall = 0.f;
    for (int pass = 0; pass < 4; ++pass)
    {
        // Reach out, lower, crowd and curl, lift, swing, dump, swing back.
        v->SetInput(Tool(0.f, -1.f, -1.f)); w.Run(2.4f);
        w.Run(4.f, [&]
        {
            const Transform tool = Compose(v->ModelTransform(), v->Parts().back().local);
            const Vec3 tip = tool.ToWorld({1.45f, 0.f, 0.f});
            v->SetInput(Tool(tip.z > ground - 0.3f * float(pass + 1) ? -1.f : 0.f));
        });
        const auto watch = [&] { stall = std::max(stall, v->Telemetry().hydraulicPressure); };
        w.Run(3.5f, [&]
        {
            // Crowd in, easing the boom up when the soil gets too strong, as an operator does.
            watch();
            const float up = v->Telemetry().bladeForce > 100000.f ? 0.6f : 0.f;
            v->SetInput(Tool(up, 0.8f, 0.35f));
        });
        v->SetInput(Tool(0.7f, 0.f, 1.f)); w.Run(3.2f, watch);
        v->SetInput(Tool(1.f)); w.Run(3.f);
        volume += v->Load().Total();
        std::printf("  pass %d: %.2f m3 in the bucket\n", pass, v->Load().Total());
        v->SetInput(Tool(0.f, 0.f, 0.f, 1.f)); w.Run(1.8f);
        v->SetInput(Tool(0.f, -0.5f, -1.f)); w.Run(2.4f);
        v->SetInput(Tool(0.f, 0.f, 0.f, -1.f)); w.Run(1.8f);
        v->SetInput(VehicleInput()); w.Run(0.8f);
    }
    float deep = 0.f;
    for (float x = 20.f; x < 30.f; x += 0.25f) deep = std::max(deep, ground - w.At(x, 20.f).z);
    std::printf("  trench %.2f m deep, %.2f m3 dug, peak pressure %.0f %%, tilt %.1f deg\n", deep, volume, stall * 100.f, Tilt(*v));
    Check(deep > 0.6f && volume > 1.8f, "digs a trench");
    Check(Tilt(*v) < 6.f, "stays on its tracks");
    std::printf("  mass change %.2f kg\n", w.t->TotalMass() + v->Load().Mass() - before);
    Check(std::fabs(w.t->TotalMass() + v->Load().Mass() - before) < 20.0, "mass conserved");
}

// ---- bucket levelling help ----
void LevelHelp()
{
    struct Result { float turned = 0.f, kept = 0.f, rise = 0.f; };
    const auto dir = [](const IVehicle& v) { return v.Parts().back().local.rot.Rotate({1.f, 0.f, 0.f}); };
    const auto between = [](const Vec3& a, const Vec3& b) { return std::acos(Clamp(Dot(a, b), -1.f, 1.f)) * kDeg; };
    const auto ready = [&](World& w, IVehicle& v) // boom low, stick down, bucket level and full
    {
        w.Run(1.f);
        w.Run(6.f, [&]
        {
            float boom = 0.f;
            for (const PartPose& p : v.Parts())
                if (p.part == EPart::Boom) boom = std::asin(Clamp(p.local.rot.Rotate({1.f, 0.f, 0.f}).z, -1.f, 1.f));
            const Vec3 f = dir(v);
            const float off = f.x < 0.f ? f.z : (f.z > 0.f ? 1.f : -1.f); // open side up when the lip points back at the machine
            v.SetInput(Tool(Clamp(5.f * (0.3f - boom), -1.f, 1.f), 0.f, Clamp(-4.f * off, -1.f, 1.f)));
        });
        v.SetInput(VehicleInput());
        w.Run(0.5f);
        SoilLoad l;
        l.volume[int(ESoil::Topsoil)] = 1.0f;
        l.moisture = 0.2f;
        AddLoad(v, l);
        w.Run(0.3f);
    };
    // The player only holds the boom lever, and never touches the bucket.
    const auto raise = [&](bool on)
    {
        World w(50.f, 40.f, 0.9f);
        auto v = w.Make(EVehicle::Excavator, 18.f, 20.f);
        ready(w, *v);
        BucketHelp help;
        help.on = on;
        const float full = v->Load().Total();
        const Vec3 start = dir(*v);
        const float low = v->Parts().back().local.pos.z;
        Result r;
        w.Run(2.2f, [&]
        {
            VehicleInput in = Tool(1.f);
            help.Apply(*v, in);
            v->SetInput(in);
            r.turned = std::max(r.turned, between(start, dir(*v)));
        });
        r.kept = v->Load().Total() / std::max(full, 0.01f);
        r.rise = v->Parts().back().local.pos.z - low;
        return r;
    };
    const Result with = raise(true), without = raise(false);
    std::printf("  boom up, no bucket lever: help on  bucket turned %.1f deg, kept %.0f %%, raised %.1f m\n", with.turned, 100.f * with.kept, with.rise);
    std::printf("                            help off bucket turned %.1f deg, kept %.0f %%, raised %.1f m\n", without.turned, 100.f * without.kept, without.rise);
    Check(BucketHelp().on, "levelling help is on by default");
    Check(with.rise > 2.f && with.turned < 4.f && with.kept > 0.9f, "the help keeps the bucket level and full");
    Check(without.turned > 25.f && without.kept < with.kept - 0.15f, "switched off, the bucket turns with the boom and spills");

    World w(50.f, 40.f, 0.9f);
    auto v = w.Make(EVehicle::Excavator, 18.f, 20.f);
    ready(w, *v);
    BucketHelp help;
    const auto run = [&](const VehicleInput& player, float seconds, float& passed)
    {
        w.Run(seconds, [&]
        {
            VehicleInput in = player;
            help.Apply(*v, in);
            passed = std::max(passed, std::fabs(in.hydraulic[2] - player.hydraulic[2]));
            v->SetInput(in);
        });
    };
    float changed = 0.f, unused = 0.f;
    run(Tool(1.f), 0.6f, unused);
    const Vec3 a = dir(*v);
    run(Tool(1.f, 0.f, -0.5f), 0.7f, changed); // the player opens the bucket meanwhile
    run(Tool(1.f), 0.2f, unused);              // the bucket comes to rest
    const Vec3 b = dir(*v);
    run(Tool(1.f), 0.7f, unused);
    const Vec3 c = dir(*v);
    float idle = 0.f;
    run(Tool(0.f, 0.6f), 0.3f, idle);
    run(Tool(-0.6f), 0.3f, idle);
    std::printf("  player opens the bucket: turned %.1f deg, then kept within %.1f deg\n", between(a, b), between(b, c));
    Check(changed == 0.f && between(a, b) > 15.f, "gives way at once to the player's bucket lever");
    Check(between(b, c) < 4.f, "then keeps the angle the player chose");
    Check(idle == 0.f, "does nothing unless the boom is being raised");
}

// ---- digging in different ground ----

struct Ground { const char* name; ESoil soil; float moisture; float pack; float strip = -1.f; }; // strip >= 0: natural ground, that much removed first
const Ground kGrounds[] = {{"dry sand", ESoil::Sand, 0.03f, 0.35f}, {"moist topsoil", ESoil::Topsoil, 0.30f, 0.5f, 0.f},
                           {"wet clay", ESoil::Clay, 0.60f, 0.5f}, {"gravel", ESoil::Gravel, 0.10f, 0.45f},
                           {"firm clay", ESoil::Clay, 0.28f, 0.5f, 0.5f}};

// 1.6 m of the material over the whole site, packed to about `pack`.
void Fill(World& w, const Ground& g)
{
    if (g.strip >= 0.f)
    {
        if (g.strip <= 0.f) return;
        // Scrape the cover off with one wide edge.
        const float ex = (w.t->CellsX() - 1) * 0.25f, ey = (w.t->CellsY() - 1) * 0.25f, z = w.At(1.f, 1.f).z - g.strip;
        EdgeStroke s;
        s.facing = {1.f, 0.f, 0.f};
        s.faceHeight = 2.f;
        s.capacity = 1.0e6f;
        for (float x = 0.f; x < ex; x += 0.2f)
        {
            const Vec3 o = w.t->Origin();
            s.prevA = {o.x + x - 0.2f, o.y - 0.1f, z}; s.prevB = {o.x + x - 0.2f, o.y + ey + 0.1f, z};
            s.currA = {o.x + x, o.y - 0.1f, z}; s.currB = {o.x + x, o.y + ey + 0.1f, z};
            w.t->CutEdge(s);
        }
        w.Run(0.3f);
        return;
    }
    SoilLoad l;
    l.volume[int(g.soil)] = 2.f;
    l.moisture = g.moisture;
    const float lx = (w.t->CellsX() - 1) * 0.25f, ly = (w.t->CellsY() - 1) * 0.25f;
    for (int layer = 0; layer < 4; ++layer)
        for (float x = 1.f; x < lx; x += 2.f)
            for (float y = 1.f; y < ly; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
    for (int pass = 0; pass < 12; ++pass)
        for (float x = 0.5f; x < lx; x += 0.6f)
            for (float y = 0.5f; y < ly; y += 0.6f)
                if (w.t->Sample(w.At(x, y).x, w.At(x, y).y).compaction < g.pack) w.t->Compact(w.At(x, y), 0.36f, 120000.f, 0.1f);
    w.Run(0.3f);
}

struct Dig { float peak = 0.f, load = 0.f, cycle = 0.f, dump = 0.f, left = 0.f, minRpm = 1e9f, drag = 0.f; };

// One excavator cycle with a simple operator: dig, lift, swing 90 degrees, dump, return.
Dig ExcavatorCycle(World& w, IVehicle& v, float depth)
{
    Dig d;
    const Vec3 start = v.ModelTransform().pos;
    const float ground = start.z;
    const auto tool = [&] { return Compose(v.ModelTransform(), v.Parts().back().local); };
    const auto tip = [&] { return tool().ToWorld({1.45f, 0.f, 0.f}).z - ground; };
    const auto open = [&] { return tool().rot.Rotate({0.f, 0.f, -1.f}).z; };
    const auto lip = [&] { return tool().rot.Rotate({1.f, 0.f, 0.f}).z; };
    const auto level = [&] { return open() > 0.f ? Clamp(4.f * (0.05f - lip()), -1.f, 1.f) : 1.f; };
    const auto yaw = [&]
    {
        for (const PartPose& p : v.Parts())
            if (p.part == EPart::Cab) { const Vec3 f = p.local.rot.Rotate({1.f, 0.f, 0.f}); return std::atan2(f.y, f.x); }
        return 0.f;
    };
    float lastYaw = 0.f, turn = 0.f; // where the house would stop if the lever were released now
    const auto stop = [&] { return yaw() + turn * std::fabs(turn) / 1.4f; };
    const auto phase = [&](float limit, const std::function<bool(VehicleInput&)>& go)
    {
        float t = 0.f;
        while (t < limit)
        {
            VehicleInput in;
            if (!go(in)) break;
            v.SetInput(in);
            w.p->Tick(kFrame);
            t += kFrame;
            turn = (yaw() - lastYaw) / kFrame;
            lastYaw = yaw();
            d.peak = std::max(d.peak, v.Telemetry().bladeForce);
            d.minRpm = std::min(d.minRpm, v.Telemetry().rpm);
            d.drag = std::max(d.drag, Length(v.ModelTransform().pos - start));
        }
        d.cycle += t;
        return t;
    };
    const auto put = [](VehicleInput& in, float a, float b, float c, float s) { in.hydraulic[0] = a; in.hydraulic[1] = b; in.hydraulic[2] = c; in.hydraulic[3] = s; };
    phase(6.f, [&](VehicleInput& in) { put(in, tip() > -depth ? -1.f : 0.f, 0.f, 0.f, 0.f); return tip() > -depth; });
    // Drag and curl together, then close the bucket while it is still in the ground.
    phase(8.f, [&](VehicleInput& in)
    {
        const bool full = v.Load().Total() > 0.95f;
        const float lift = v.Telemetry().hydraulicPressure > 0.9f ? 0.5f : (tip() < -depth - 0.1f ? 0.35f : (tip() > -depth + 0.1f && !full ? -0.3f : 0.f));
        put(in, lift, full ? 0.f : 0.8f, full || open() < -0.2f ? 1.f : 0.3f, 0.f);
        return open() < 0.f || lip() < -0.1f;
    });
    phase(5.f, [&](VehicleInput& in) { put(in, 0.8f, 0.f, level(), 0.f); return tip() < 0.8f || open() < 0.8f; });
    phase(5.f, [&](VehicleInput& in) { put(in, tip() < 2.2f ? 0.6f : 0.f, 0.f, level(), stop() < 1.5f ? 1.f : 0.f); return yaw() < 1.4f; });
    d.load = v.Load().Total();
    d.dump = phase(6.f, [&](VehicleInput& in) { put(in, 0.f, -0.5f, open() > -0.95f ? -1.f : 0.f, 0.f); return v.Load().Total() > 0.12f * d.load + 0.005f; });
    phase(6.f, [&](VehicleInput& in) { put(in, 0.f, -0.8f, 0.f, stop() > 0.05f ? -1.f : 0.f); return yaw() > 0.12f; });
    phase(1.f, [&](VehicleInput&) { return true; });
    d.cycle -= 1.f;
    d.left = v.Load().Total(); // clings to the steel after the return swing
    return d;
}

// ---- the back of a bucket on the ground ----
// Deepest point of its outside below the ground as it was, and how much of that is under soil that was not pushed away.
struct Belly { float deep = -9.f, hidden = -9.f, core = -9.f; }; // core: hidden on the centre line
using Heights = std::vector<float>;
Heights HeightsOf(const World& w)
{
    Heights h;
    const Vec3 o = w.t->Origin();
    for (int y = 0; y < w.t->CellsY(); ++y) for (int x = 0; x < w.t->CellsX(); ++x) h.push_back(w.t->HeightAt(o.x + 0.25f * float(x), o.y + 0.25f * float(y)));
    return h;
}
float HeightIn(const Heights& h, const World& w, float x, float y)
{
    const Vec3 o = w.t->Origin();
    return h[size_t(Clamp((y - o.y) * 4.f + 0.5f, 0.f, float(w.t->CellsY() - 1))) * size_t(w.t->CellsX()) + size_t(Clamp((x - o.x) * 4.f + 0.5f, 0.f, float(w.t->CellsX() - 1)))];
}
Belly BackOf(const World& w, const IVehicle& v, const Heights& was)
{
    const bool loader = v.Type() == EVehicle::WheelLoader;
    const Vec3 digger[] = {{0.92f, 0.f, 0.50f}, {0.75f, 0.f, 0.535f}, {0.58f, 0.f, 0.57f}, {0.41f, 0.f, 0.535f}, {0.25f, 0.f, 0.50f}, {0.03f, 0.f, 0.28f}};
    const Vec3 shovel[] = {{0.85f, 0.f, -0.263f}, {0.60f, 0.f, -0.27f}, {0.30f, 0.f, -0.28f}, {0.16f, 0.f, -0.23f}, {0.02f, 0.f, -0.18f}, {-0.05f, 0.f, -0.065f}};
    const Transform tool = Compose(v.ModelTransform(), v.Parts().back().local);
    Belly b;
    for (int i = 0; i < 6; ++i)
        for (float y = -1.f; y < 1.5f; y += 1.f)
        {
            Vec3 p = loader ? shovel[i] : digger[i];
            p.y = y * (loader ? 1.2f : 0.5f);
            p = tool.ToWorld(p);
            b.deep = std::max(b.deep, HeightIn(was, w, p.x, p.y) - p.z);
            b.hidden = std::max(b.hidden, w.t->HeightAt(p.x, p.y) - p.z);
            if (y == 0.f) b.core = std::max(b.core, w.t->HeightAt(p.x, p.y) - p.z);
        }
    return b;
}

void BucketBack()
{
    struct Press { float shake = 0.f, settle = 0.f, deep = 0.f, hidden = 0.f, core = 0.f, rise = 0.f, jitter = 0.f, path = 0.f, creep = 0.f, print = 0.f; double mass = 0.0; };
    const auto lower = [&](EVehicle type, const Ground& g, float start = 0.f)
    {
        World w(40.f, 28.f);
        Fill(w, g);
        // The arms of a loader stop at the ground it stands on: its bucket gets a step of 0.4 m.
        if (type == EVehicle::WheelLoader)
            for (int y = 40; y < 73; ++y) for (int x = 67; x < 90; ++x) { const Vec3 o = w.t->Origin(); w.t->SetHeight(x, y, w.t->HeightAt(o.x + 0.25f * float(x), o.y + 0.25f * float(y)) + 0.4f); }
        auto v = w.Make(type, 14.f + 0.11f * start, 14.f - 0.07f * start);
        w.Run(1.f + 0.13f * start, [&] { v->SetInput(Tool(1.f)); });
        const double before = w.t->TotalMass() + v->Load().Mass();
        const Heights was = HeightsOf(w);
        const float nose = v->ModelTransform().ToWorld({2.f, 0.f, 0.f}).z;
        Press r;
        float held = 0.f; // a loader pushes in full only when the lever is let go on the ground and moved again
        w.Run(5.f, [&]
        {
            held += kFrame;
            const bool pause = type == EVehicle::WheelLoader && held > 2.6f && held < 2.8f;
            v->SetInput(Tool(pause ? 0.f : -1.f, type == EVehicle::WheelLoader ? 1.f : 0.f)); // curled up, only the back meets the ground
            const Belly b = BackOf(w, *v, was);
            r.hidden = std::max(r.hidden, b.hidden);
            r.core = std::max(r.core, b.core);
            r.deep = std::max(r.deep, b.deep);
            r.rise = std::max(r.rise, v->ModelTransform().ToWorld({2.f, 0.f, 0.f}).z - nose);
        });
        v->SetInput(VehicleInput());
        w.Run(2.f);
        const Vec3 rest = v->ModelTransform().pos;
        Vec3 last = rest;
        std::vector<Vec3> track;
        w.Run(3.f, [&]
        {
            const Vec3 p = v->ModelTransform().pos;
            track.push_back(p);
            r.jitter = std::max(r.jitter, Length(p - last) / kFrame);
            r.path += Length(p - last);
            last = p;
        });
        r.creep = Length(last - rest);
        // Steady settling is the motion over half a second, shaking is what remains.
        for (size_t i = 15; i + 16 < track.size(); ++i)
        {
            const Vec3 slow = (track[i + 15] - track[i - 15]) * (1.f / (30.f * kFrame));
            r.settle = std::max(r.settle, Length(slow));
            r.shake = std::max(r.shake, Length((track[i + 1] - track[i]) * (1.f / kFrame) - slow));
        }
        for (float x = 16.f; x < 24.f; x += 0.25f) for (float y = 12.f; y < 16.f; y += 0.25f) { const Vec3 p = w.At(x, y); r.print = std::max(r.print, HeightIn(was, w, p.x, p.y) - p.z); }
        r.mass = w.t->TotalMass() + v->Load().Mass() - before;
        std::printf("  %-9s %-9s steel down %.2f m, hidden at most %.2f m (middle %.2f), print %.2f m, nose up %.2f m, at rest: fastest %.3f m/s, path %.3f m, off by %.3f m, settles %.3f, shakes %.3f m/s, mass %+.1f kg, load %.0f kg\n",
                    kNames[int(type)], g.name, r.deep, r.hidden, r.core, r.print, r.rise, r.jitter, r.path, r.creep, r.settle, r.shake, r.mass, v->Load().Mass());
        return r;
    };
    for (EVehicle type : {EVehicle::Excavator, EVehicle::WheelLoader})
    {
        const Press firm = lower(type, kGrounds[4]), sand = lower(type, kGrounds[0]), clay = lower(type, kGrounds[2]), mud = lower(type, {"mud", ESoil::Mud, 0.9f, 0.1f});
        // The loader leans on its bucket with less weight: 12 cm against 18 to 20 in wet clay, right at 0.6.
        Check(firm.deep < (type == EVehicle::WheelLoader ? 0.7f : 0.6f) * std::min(sand.deep, clay.deep) && (type == EVehicle::WheelLoader || mud.deep > std::max(sand.deep, clay.deep)), "firm clay carries the bucket best, loose sand and wet clay give way, mud most of all"); // the loader itself sinks in mud
        Check(firm.deep < 0.15f && firm.rise > 0.10f, "on firm ground the machine lifts itself instead of burying the bucket");
        const Press all[] = {firm, sand, clay, mud};
        for (const Press& r : all)
        {
            if (&r != &all[3]) Check(r.hidden < 0.15f, "no steel under unbroken ground"); // liquid mud closes over it
            Check(std::fabs(r.mass) < 5.0, "pressing conserves mass");
            if (&r != &all[3]) Check(r.jitter < 0.1f && r.path < 0.06f && r.creep < 0.03f, "rests quietly on the bucket");
            else Check(r.settle < 0.6f && r.shake < 0.1f, "settles in liquid mud without shaking");
        }
        for (float start : {1.f, 2.f, 3.f, 4.f, 5.f})
        {
            const Press r = lower(type, {"mud", ESoil::Mud, 0.9f, 0.1f}, start);
            Check(r.settle < 0.6f && r.shake < 0.1f, "settles in liquid mud without shaking, from other starts");
        }
    }

    // Loaded or placed with the bucket already in the ground: nothing jumps, and it still comes out.
    for (EVehicle type : {EVehicle::Excavator, EVehicle::WheelLoader})
    {
        World w(40.f, 28.f);
        auto v = w.Make(type, 14.f, 14.f);
        w.Run(1.f);
        const Heights was = HeightsOf(w);
        w.Run(4.f, [&] { v->SetInput(Tool(-1.f)); });
        v->SetInput(VehicleInput());
        w.Run(1.f);
        std::vector<uint8_t> data;
        v->Save(data);
        const Vec3 at = v->ModelTransform().pos;
        v->Teleport({w.At(30.f, 14.f), Quat()});
        w.Run(0.5f);
        const bool ok = v->Restore(data.data(), data.size());
        float fast = 0.f;
        Vec3 last = v->ModelTransform().pos;
        w.Run(2.f, [&] { const Vec3 p = v->ModelTransform().pos; fast = std::max(fast, Length(p - last) / kFrame); last = p; });
        const float moved = Length(last - at);
        w.Run(4.f, [&] { v->SetInput(Tool(1.f)); });
        const float free = -BackOf(w, *v, was).deep;
        std::printf("  %-9s reloaded in contact: fastest %.2f m/s, moved %.3f m; then lifted clear by %.2f m\n", kNames[int(type)], fast, moved, free);
        Check(ok && fast < 0.35f && moved < 0.06f, "loading a save in contact does not throw the machine");
        Check(free > 0.5f, "the bucket comes out again");
    }

    // Patting a heap flat with the back of the bucket.
    {
        World w(40.f, 28.f);
        auto v = w.Make(EVehicle::Excavator, 14.f, 14.f);
        w.Run(1.f);
        const Transform tool = Compose(v->ModelTransform(), v->Parts().back().local);
        const Vec3 under = tool.ToWorld({0.6f, 0.f, 0.5f});
        SoilLoad l;
        l.volume[int(ESoil::Topsoil)] = 0.8f;
        l.moisture = 0.2f;
        const float ground = w.t->HeightAt(under.x, under.y);
        // The bucket comes down on an arc: heap the soil where it lands.
        World probe(40.f, 28.f);
        auto u = probe.Make(EVehicle::Excavator, 14.f, 14.f);
        probe.Run(1.f);
        probe.Run(1.6f, [&] { u->SetInput(Tool(-1.f)); });
        const Vec3 land = Compose(u->ModelTransform(), u->Parts().back().local).ToWorld({0.6f, 0.f, 0.5f});
        w.t->Deposit({land.x, land.y, ground}, 0.9f, l);
        w.Run(5.f); // grains come to rest and turn into ground
        const auto top = [&] { float z = -9.f; for (float x = -0.5f; x < 0.6f; x += 0.25f) for (float y = -0.5f; y < 0.6f; y += 0.25f) z = std::max(z, w.t->HeightAt(land.x + x, land.y + y) - ground); return z; };
        const float before = top(), loose = w.t->Sample(land.x, land.y).compaction;
        const double mass = w.t->TotalMass();
        for (int k = 0; k < 4; ++k)
        {
            w.Run(1.8f, [&] { v->SetInput(Tool(-0.8f)); });
            w.Run(0.7f, [&] { v->SetInput(Tool(0.8f)); });
        }
        const float after = top(), packed = w.t->Sample(land.x, land.y).compaction;
        std::printf("  patting: heap %.2f m -> %.2f m, compaction %.2f -> %.2f, mass %+.1f kg\n", before, after, loose, packed, w.t->TotalMass() + v->Load().Mass() - mass);
        Check((before < 0.2f || after < 0.70f * before) && packed > loose + 0.15f, // as grains the heap has already run flat
              "the back of the bucket pats a heap flat and firm");
    }

    // Flat bucket on the ground: the loader still drives both ways with it, and its print stays shallow.
    {
        World w(70.f, 28.f);
        auto v = w.Make(EVehicle::WheelLoader, 25.f, 14.f);
        w.Run(1.f);
        const Heights was = HeightsOf(w);
        const auto flat = [&](float throttle)
        {
            const Transform tool = Compose(v->ModelTransform(), v->Parts().back().local);
            const float lip = tool.rot.Rotate({1.f, 0.f, 0.f}).z, low = -BackOf(w, *v, was).deep;
            v->SetInput(Tool(Clamp(-4.f * (low - 0.02f), -1.f, 1.f), Clamp(-4.f * lip, -1.f, 1.f), 0.f, 0.f, throttle));
        };
        w.Run(3.f, [&] { flat(0.f); });
        const Vec3 a = v->ModelTransform().pos;
        w.Run(5.f, [&] { flat(0.6f); });
        const Vec3 b = v->ModelTransform().pos;
        w.Run(1.5f, [&] { flat(0.f); });
        const Vec3 c = v->ModelTransform().pos;
        w.Run(6.f, [&] { flat(-0.6f); });
        const Vec3 d = v->ModelTransform().pos;
        float rut = 0.f;
        for (float x = 24.f; x < 45.f; x += 0.25f) rut = std::max(rut, w.At(2.f, 2.f).z - w.At(x, 14.f).z);
        std::printf("  flat bucket: %.1f m forward, %.1f m back, deepest trace %.2f m\n", b.x - a.x, c.x - d.x, rut);
        Check(b.x - a.x > 4.f && c.x - d.x > 4.f, "a flat bucket on the ground does not hold the loader");
        Check(rut < 0.25f, "and does not plough it");
    }
}
// Loader arms on the ground: holding "lower" does not lift the wheels, letting go floats, a second push does lift.
void LoaderArms()
{
    for (int i : {4, 1})
    {
        World w(60.f, 28.f);
        Fill(w, kGrounds[i]);
        auto v = w.Make(EVehicle::WheelLoader, 14.f, 14.f);
        const veh::Machine& m = static_cast<const veh::Machine&>(*v);
        const auto axle = [&](float time, const VehicleInput& in) { float sum = 0.f; int n = 0; w.Run(time, [&] { v->SetInput(in); sum += m.FrontAxle(); ++n; }); return sum / float(n); };
        const auto bucket = [&] { return Compose(v->ModelTransform(), v->Parts().back().local).pos.z; };
        w.Run(1.5f);
        const float free = axle(1.f, VehicleInput());
        axle(2.f, Tool(-1.f, -0.2f));
        const float held = axle(3.f, Tool(-1.f));
        axle(0.5f, VehicleInput());
        const float floating = axle(1.f, VehicleInput());
        // Drives over a drop of the ground: the floating bucket goes down with it.
        const float full = axle(1.f, Tool(-1.f));
        axle(0.3f, Tool(0.6f));
        const float low = bucket();
        axle(1.f, VehicleInput());
        const float stays = std::fabs(bucket() - low);
        std::printf("  %-13s front axle %.0f kN free, lever held %.0f %%, floating %.0f %%, second push %.0f %%; raised and let go: moves %.3f m\n", kGrounds[i].name, free * 0.001f, held / free * 100.f, floating / free * 100.f, full / free * 100.f, stays);
        Check(held > 0.75f * free && floating > 0.70f * free, "lowering onto the ground leaves the weight on the front wheels");
        Check(full < 0.35f * free, "a second push of the lever presses in full");
        Check(stays < 0.05f, "raising ends the float");
    }
    // A step down under the floating bucket.
    World w(60.f, 28.f);
    auto v = w.Make(EVehicle::WheelLoader, 14.f, 14.f);
    const Vec3 o = w.t->Origin();
    const float base = w.At(20.f, 14.f).z;
    for (int y = 30; y < 83; ++y) for (int x = 66; x < 82; ++x) w.t->SetHeight(x, y, w.t->HeightAt(o.x + 0.25f * float(x), o.y + 0.25f * float(y)) + 0.35f);
    w.Run(1.f, [&] { v->SetInput(Tool(1.f)); });
    const auto lowest = [&] { const Transform t = Compose(v->ModelTransform(), v->Parts().back().local); return std::min(t.ToWorld({1.25f, 0.f, -0.25f}).z, t.ToWorld({0.3f, 0.f, -0.28f}).z) - base; };
    float lip = 0.f;
    const auto level = [&](float lift) { lip = Compose(v->ModelTransform(), v->Parts().back().local).rot.Rotate({1.f, 0.f, 0.f}).z; return Tool(lift, Clamp(-4.f * lip, -1.f, 1.f)); };
    w.Run(4.f, [&] { v->SetInput(level(-1.f)); });
    w.Run(0.5f, [&] { v->SetInput(VehicleInput()); });
    const float on = lowest();
    std::vector<uint8_t> data;
    v->Save(data);
    v->Teleport({w.At(40.f, 14.f), Quat()});
    w.Run(0.3f);
    Check(v->Restore(data.data(), data.size()), "restores with the arms floating");
    for (int y = 30; y < 83; ++y) for (int x = 66; x < 90; ++x) w.t->SetHeight(x, y, base);
    w.Run(2.f, [&] { v->SetInput(VehicleInput()); });
    const float after = lowest();
    std::printf("  floating on a step: bucket %.2f m above the plain, after the step is gone %.2f m\n", on, after);
    Check(on > 0.2f && after < 0.12f, "a floating bucket follows the ground, also after loading a save");
}

void Digging()
{
    std::printf("  excavator, 22 t, 1.1 m3 rated (real class: breakout 120-155 kN, 90 degree cycle 14-20 s)\n");
    Dig e[5];
    for (int i : {0, 1, 2, 4})
    {
        World w(40.f, 36.f);
        Fill(w, kGrounds[i]);
        auto v = w.Make(EVehicle::Excavator, 16.f, 18.f);
        v->SetInput(Tool(-0.2f, -1.f, -1.f));
        w.Run(2.4f);
        const TerrainSample q = w.t->Sample(w.At(22.f, 18.f).x, w.At(22.f, 18.f).y);
        const SoilProps sp = GetSoilProps(q.soil, q.moisture);
        std::printf("    %-13s ground: soil %d, moisture %.2f, compaction %.2f, cohesion %.1f kPa, friction %.0f deg\n", kGrounds[i].name, int(q.soil), q.moisture, q.compaction, sp.cohesion * 0.001f, sp.frictionAngle * kDeg);
        const double before = w.t->TotalMass();
        e[i] = ExcavatorCycle(w, *v, 0.35f);
        const Dig second = ExcavatorCycle(w, *v, 0.6f);
        std::printf("    %-13s peak force %3.0f then %3.0f kN, cycle %4.1f s, fill %3.0f %% then %3.0f %%, dump %.2f s, still inside then %.3f m3, lowest %4.0f rpm, dragged %.2f m, mass %+.1f kg\n",
            kGrounds[i].name, e[i].peak * 0.001f, second.peak * 0.001f, e[i].cycle, e[i].load / 1.1f * 100.f, second.load / 1.1f * 100.f, e[i].dump, e[i].left,
            std::min(e[i].minRpm, second.minRpm), std::max(e[i].drag, second.drag), w.t->TotalMass() + v->Load().Mass() - before);
        Check(e[i].cycle > 9.f && e[i].cycle < 26.f && e[i].load > 0.55f, "works in this ground");
    }
    Check(e[0].peak < e[1].peak && e[1].peak < e[4].peak && e[2].peak < e[4].peak, "resistance rises from sand to topsoil to firm clay");
    Check(e[4].peak > 80000.f && e[4].peak < 260000.f, "breakout force of the class");
    Check(e[2].dump > 1.25f * e[0].dump && e[2].left > e[0].left, "wet clay empties slower and sticks");

    std::printf("  loader, 19 t, 3.0 m3 rated (real fill factors: sand 95-100, moist loam 100-110, gravel 85-95, wet clay 80-110 %%)\n");
    float dump[4] = {};
    for (int i = 0; i < 4; ++i)
    {
        World w(50.f, 32.f);
        SoilLoad heap;
        heap.volume[int(kGrounds[i].soil)] = 8.f;
        heap.moisture = kGrounds[i].moisture;
        for (int k = 0; k < 8; ++k) { w.t->Deposit(w.At(32.f + 0.4f * (k % 4), 16.f + 1.2f * (k / 4 - 0.5f)), 2.f, heap); w.Run(0.15f); }
        w.Run(0.5f);
        auto v = w.Make(EVehicle::WheelLoader, 20.f, 16.f);
        w.Run(0.5f);
        v->SetInput(Tool(-1.f, -0.65f)); w.Run(0.9f);
        float peak = 0.f, low = 1e9f;
        const auto watch = [&] { peak = std::max(peak, v->Telemetry().bladeForce); low = std::min(low, v->Telemetry().rpm); };
        v->SetInput(Tool(0.f, 0.f, 0.f, 0.f, 0.8f)); w.Run(5.f, watch);
        v->SetInput(Tool(0.4f, 0.8f, 0.f, 0.f, 0.6f)); w.Run(2.5f, watch);
        v->SetInput(Tool(0.8f, 0.f, 0.f, 0.f, -0.7f)); w.Run(4.f);
        v->SetInput(VehicleInput()); w.Run(1.f);
        const float load = v->Load().Total();
        dump[i] = 0.f;
        v->SetInput(Tool(0.f, -1.f));
        w.Run(7.f, [&] { if (v->Load().Total() > 0.12f * load) dump[i] += kFrame; });
        std::printf("    %-13s fill %3.0f %%, peak force %3.0f kN, dump %.2f s, stuck after 7 s %.2f m3\n", kGrounds[i].name, load / 3.f * 100.f, peak * 0.001f, dump[i], v->Load().Total());
        Check(load / 3.f > 0.7f && load / 3.f < 1.2f, "fill factor of the class");
    }
    Check(dump[2] > 1.25f * dump[0], "wet clay leaves the bucket slower than dry sand");

    std::printf("  dozer, 20 t, 4.6 m3 rated (real class: 200-240 kN drawbar in first gear, 2-3 km/h with a full blade)\n");
    float speed[4], pushed[4];
    const float cuts[4] = {0.04f, 0.10f, 0.18f, 0.28f};
    for (int i = 0; i < 4; ++i)
    {
        World w(60.f, 28.f);
        auto v = w.Make(EVehicle::Dozer, 10.f, 14.f);
        w.Run(0.5f);
        VehicleInput in = Drive(1.f);
        in.autoGrade = true;
        in.gradePoint = w.At(12.f, 14.f);
        in.gradePoint.z -= cuts[i];
        v->SetInput(in);
        float sum = 0.f, force = 0.f, load = 0.f, slip = 0.f, low = 1e9f;
        int n = 0;
        const float x0 = v->ModelTransform().pos.x;
        float t = 0.f;
        w.Run(12.f, [&]
        {
            t += kFrame;
            const VehicleTelemetry q = v->Telemetry();
            if (t < 8.f || q.loadFraction < 0.01f) return; // the blade has filled
            sum += q.speed; force += q.bladeForce; slip += q.slip; ++n;
            load = std::max(load, q.loadMass);
            low = std::min(low, q.rpm);
        });
        speed[i] = sum / std::max(1, n);
        pushed[i] = load;
        std::printf("    cut %.2f m: %.1f km/h, blade load %.1f t, mean force %3.0f kN, slip %.2f, lowest %.0f rpm, %.1f m\n", cuts[i], speed[i] * 3.6f, load * 0.001f,
            force / std::max(1, n) * 0.001f, slip / std::max(1, n), low, v->ModelTransform().pos.x - x0);
    }
    Check(speed[0] > speed[1] && speed[1] > speed[3], "deeper cuts are slower");
    Check(pushed[1] > pushed[0], "deeper cuts carry more");
}

// Full throttle, then full brake from speed on slightly rough, sloping ground: a keyboard rider must stay up.
void BikeBrake()
{
    for (int k = 0; k < 4; ++k)
    {
        World w(150.f, 40.f);
        const float side = k == 2 ? 0.08f : 0.f, bump = k == 0 ? 0.f : 0.03f;
        for (int y = 0; y < w.t->CellsY(); ++y)
            for (int x = 0; x < w.t->CellsX(); ++x)
            {
                const Vec3 p = w.At(x * 0.25f, y * 0.25f);
                w.t->SetHeight(x, y, p.z + side * y * 0.25f + bump * std::sin(x * 0.25f * 2.1f + y * 0.4f) * std::cos(y * 0.25f * 1.7f));
            }
        auto v = w.Make(EVehicle::DirtBike, 8.f, 20.f);
        w.Run(1.f);
        const auto tilt = [&] { return std::fabs(std::asin(Clamp(v->ModelTransform().rot.Rotate({0.f, 1.f, 0.f}).z, -1.f, 1.f))) * kDeg; };
        float lean = 0.f, lean2 = 0.f, t = 0.f, stop = -1.f;
        v->SetInput(Drive(1.f));
        w.Run(3.4f, [&] { lean = std::max(lean, tilt()); });
        const float speed = v->Telemetry().speed;
        VehicleInput in;
        in.brake = 1.f;
        in.steer = k == 3 ? 0.4f : 0.f;
        v->SetInput(in);
        w.Run(4.f, [&] { t += kFrame; lean2 = std::max(lean2, tilt()); if (stop < 0.f && std::fabs(v->Telemetry().speed) < 0.5f) stop = t; });
        std::printf("  %-14s %.0f km/h, lean %.0f then %.0f deg braking, stopped after %.1f s\n", k == 0 ? "flat" : (k == 1 ? "bumpy" : (k == 2 ? "8 % side slope" : "while turning")), speed * 3.6f, lean, lean2, stop);
        Check(lean < 30.f && lean2 < 50.f && stop > 0.f, "stays up and stops");
    }
}

void Truck()
{
    float speed[2], depth[2];
    for (int mud = 0; mud < 2; ++mud)
    {
        World w(110.f, 24.f);
        SoilLoad layer;
        layer.volume[int(mud ? ESoil::Mud : ESoil::Gravel)] = 0.6f;
        layer.moisture = mud ? 0.6f : 0.1f;
        for (float x = 3.f; x < 106.f; x += 1.f)
            for (float y = 8.f; y <= 16.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.4f, layer);
        w.Run(1.f);
        if (!mud)
            for (int pass = 0; pass < 6; ++pass)
                for (float x = 3.f; x < 106.f; x += 0.5f)
                    for (float y = 8.f; y <= 16.f; y += 0.5f) w.t->Compact(w.At(x, y), 0.36f, 250000.f, 0.2f);
        auto v = w.Make(EVehicle::ArticulatedTruck, 12.f, 12.f);
        w.Run(1.f);
        std::vector<float> h0;
        const float y0 = w.At(0.f, 12.f - 1.125f).y;
        const float x0 = w.At(14.f, 0.f).x;
        for (int i = 0; i < 14; ++i) h0.push_back(w.t->HeightAt(x0 + i * 0.25f, y0));
        v->SetInput(Drive(1.f));
        float best = 0.f, slip = 0.f;
        w.Run(9.f, [&] { best = std::max(best, v->Telemetry().speed); slip = std::max(slip, v->Telemetry().slip); });
        float rut = 0.f;
        for (int i = 0; i < 14; ++i) rut += (h0[size_t(i)] - w.t->HeightAt(x0 + i * 0.25f, y0)) / 14.f;
        speed[mud] = best;
        depth[mud] = rut;
        std::printf("  %-6s best %.1f km/h in 9 s, max slip %.2f, mean rut %.3f m\n", mud ? "mud" : "gravel", best * 3.6f, slip, rut);
    }
    Check(speed[1] < 0.85f * speed[0], "slower on mud than on compacted gravel");
    Check(depth[1] > 0.03f && depth[1] > 2.f * depth[0], "leaves ruts in mud");
}

// What the weight of each machine does to the ground, from a firm meadow to a deep bog.
void Weight()
{
    struct Ground { const char* name; float depth, moist; } grounds[] = {{"meadow", 0.f, 0.f}, {"soft mud 0.3 m", 0.3f, 0.7f}, {"bog 1.0 m", 1.f, 1.f}};
    float rut[3][6] = {}, way[3][6] = {}, low[3][6] = {};
    for (int g = 0; g < 3; ++g)
    {
        std::printf("  %s\n", grounds[g].name);
        for (int k = 0; k < 6; ++k)
        {
            World w(90.f, 24.f);
            if (grounds[g].depth > 0.f)
            {
                SoilLoad layer;
                layer.volume[int(ESoil::Mud)] = grounds[g].depth * 2.f; // one load per 2 m2
                layer.moisture = grounds[g].moist;
                for (float x = 3.f; x < 87.f; x += 1.f)
                    for (float y = 3.f; y <= 21.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.4f, layer);
                w.Run(2.f);
            }
            auto v = w.Make(EVehicle(k), 14.f, 12.f);
            const int nx = w.t->CellsX(), ny = w.t->CellsY();
            const Vec3 o = w.t->Origin();
            std::vector<float> h0(size_t(nx * ny));
            for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) h0[size_t(y * nx + x)] = w.t->HeightAt(o.x + x * 0.25f, o.y + y * 0.25f);
            w.Run(2.f);
            const Vec3 a = v->ModelTransform().pos;
            v->SetInput(Drive(1.f));
            float slip = 0.f, best = 0.f;
            w.Run(12.f, [&] { slip = std::max(slip, v->Telemetry().slip); best = std::max(best, v->Telemetry().speed); });
            const Vec3 b = v->ModelTransform().pos;
            low[g][k] = h0[size_t(int((b.y - o.y) * 4.f + 0.5f) * nx + int(Clamp((b.x - o.x) * 4.f + 0.5f, 0.f, float(nx - 1))))] - b.z;
            way[g][k] = Length(Vec3(b.x - a.x, b.y - a.y, 0.f));
            // Mean of the deepest tenth of the ground it went over: the bottom of the ruts.
            std::vector<float> drop;
            for (int y = ny / 2 - 12; y <= ny / 2 + 12; ++y)
                for (int x = 0; x < nx; ++x)
                {
                    const float wx = o.x + x * 0.25f;
                    if (wx < a.x - 2.5f || wx > std::max(b.x, a.x + 1.f)) continue;
                    drop.push_back(h0[size_t(y * nx + x)] - w.t->HeightAt(wx, o.y + y * 0.25f));
                }
            std::sort(drop.rbegin(), drop.rend());
            const size_t n = std::max<size_t>(1, drop.size() / 10);
            for (size_t i = 0; i < n; ++i) rut[g][k] += drop[i] / float(n);
            std::printf("    %-9s rut %5.1f cm, %5.1f m in 12 s, best %4.1f km/h, last %4.1f km/h, max slip %.2f, body %5.1f cm lower\n", kNames[k],
                rut[g][k] * 100.f, way[g][k], best * 3.6f, v->Telemetry().speed * 3.6f, slip, low[g][k] * 100.f);
        }
    }
    // The same truck empty and with a full bed of gravel, half throttle over the same ground.
    float sink[2][2] = {}, far[2][2] = {};
    for (int g = 0; g < 2; ++g)
        for (int full = 0; full < 2; ++full)
        {
            World w(90.f, 24.f);
            if (g == 1)
            {
                SoilLoad layer;
                layer.volume[int(ESoil::Mud)] = 0.6f;
                layer.moisture = 0.7f;
                for (float x = 3.f; x < 87.f; x += 1.f)
                    for (float y = 3.f; y <= 21.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.4f, layer);
                w.Run(2.f);
            }
            auto v = w.Make(EVehicle::ArticulatedTruck, 14.f, 12.f);
            auto helper = w.Make(EVehicle::WheelLoader, 80.f, 12.f);
            w.Run(0.5f);
            if (full)
            {
                SoilLoad gravel;
                gravel.volume[int(ESoil::Gravel)] = 40.f;
                static_cast<veh::Machine*>(helper.get())->Receive(gravel, v->ModelTransform().pos + Vec3(-2.2f, 0.f, 3.f));
            }
            helper.reset();
            const int nx = w.t->CellsX();
            const Vec3 o = w.t->Origin(), a = v->ModelTransform().pos;
            std::vector<float> h0;
            for (int y = 24; y <= 72; ++y) for (int x = 0; x < nx; ++x) h0.push_back(w.t->HeightAt(o.x + x * 0.25f, o.y + y * 0.25f));
            w.Run(2.f);
            v->SetInput(Drive(0.5f));
            w.Run(10.f);
            const Vec3 b = v->ModelTransform().pos;
            std::vector<float> drop;
            for (int y = 24; y <= 72; ++y)
                for (int x = 0; x < nx; ++x)
                {
                    const float wx = o.x + x * 0.25f;
                    if (wx < a.x - 4.f || wx > b.x) continue;
                    drop.push_back(h0[size_t((y - 24) * nx + x)] - w.t->HeightAt(wx, o.y + y * 0.25f));
                }
            std::sort(drop.rbegin(), drop.rend());
            const size_t n = std::max<size_t>(1, drop.size() / 10);
            for (size_t i = 0; i < n; ++i) sink[g][full] += drop[i] / float(n);
            far[g][full] = b.x - a.x;
            std::printf("  truck %-6s %-15s load %4.1f t, rut %4.1f cm, %5.1f m in 10 s\n", full ? "loaded" : "empty", grounds[g].name, v->Telemetry().loadMass * 0.001f, sink[g][full] * 100.f, far[g][full]);
        }
    Check(sink[0][1] > 1.4f * sink[0][0], "a loaded truck marks the meadow clearly deeper than an empty one");
    Check(sink[1][1] > 1.25f * sink[1][0], "a loaded truck sinks clearly deeper in mud");
    const int truck = int(EVehicle::ArticulatedTruck), bike = int(EVehicle::DirtBike), dozer = int(EVehicle::Dozer);
    Check(rut[0][truck] > 0.015f && rut[0][truck] > 1.5f * rut[0][bike], "a heavy machine marks even a meadow, more than a bike");
    Check(rut[1][truck] > 2.f * rut[0][truck], "mud gives way more than a meadow");
    Check(way[2][truck] < 0.35f * way[0][truck], "a heavy wheeled machine bogs down in a deep bog");
    Check(way[2][dozer] / way[0][dozer] > way[2][truck] / way[0][truck], "tracks cope better than wheels");
}

void Haul()
{
    // Loader dumps into the truck, truck tips behind itself.
    World w(60.f, 40.f);
    auto truck = w.Make(EVehicle::ArticulatedTruck, 30.f, 20.f);
    SoilLoad pile;
    pile.volume[int(ESoil::Gravel)] = 8.f;
    for (int i = 0; i < 5; ++i) { w.t->Deposit(w.At(28.f, 31.f), 2.f, pile); w.Run(0.3f); }
    w.Run(1.f);
    auto loader = w.Make(EVehicle::WheelLoader, 27.8f, 14.f, kPi * 0.5f);
    // Not driving here: scoop state is faked by placing the bucket load through a dig in the pile.
    loader->Teleport({w.At(28.f, 22.8f + 3.f) + Vec3(0.f, 0.f, 0.f), Quat::FromAxisAngle({0.f, 0.f, 1.f}, kPi * 0.5f)});
    truck->Teleport({w.At(30.f, 8.f), Quat()});
    w.Run(0.5f);
    loader->SetInput(Tool(-1.f, -0.65f)); w.Run(0.9f);
    loader->SetInput(Tool(0.f, 0.f, 0.f, 0.f, 0.7f)); w.Run(5.f);
    loader->SetInput(Tool(0.25f, 0.8f, 0.f, 0.f, 0.6f)); w.Run(2.5f);
    loader->SetInput(Tool(1.f)); w.Run(5.f);
    const float carried = loader->Load().Total();
    // Bring the loaded machine next to the truck: bucket over the bed.
    const Vec3 bed = truck->ModelTransform().pos + Vec3(-2.2f, 0.f, 0.f);
    loader->Teleport({Vec3(bed.x, bed.y + 4.3f, bed.z), Quat::FromAxisAngle({0.f, 0.f, 1.f}, -kPi * 0.5f)});
    loader->SetInput(VehicleInput()); w.Run(1.f);
    const double ground = w.t->TotalMass();
    loader->SetInput(Tool(0.f, -1.f)); w.Run(4.f);
    std::printf("  bucket %.2f m3, truck received %.2f m3, spilled %.0f kg\n", carried, truck->Load().Total(), w.t->TotalMass() - ground);
    Check(carried > 1.f && truck->Load().Total() > 0.9f * carried, "bucket fills the truck bed");
    loader->Teleport({w.At(50.f, 32.f), Quat()});
    const float mass = truck->Telemetry().loadMass;
    const double before = w.t->TotalMass();
    truck->SetInput(Tool(1.f)); w.Run(12.f);
    truck->SetInput(Tool(1.f, 0.f, 0.f, 0.f, 0.3f)); w.Run(6.f);
    std::printf("  tipped %.0f of %.0f kg, left %.3f m3, tilt %.1f\n", w.t->TotalMass() - before, mass, truck->Load().Total(), Tilt(*truck));
    Check(truck->Load().Total() < 0.05f && std::fabs(w.t->TotalMass() - before - mass) < 30.0, "truck tips the same mass");
}

void Roller()
{
    World w(50.f, 24.f);
    SoilLoad layer;
    layer.volume[int(ESoil::Gravel)] = 0.5f;
    for (float x = 12.f; x < 44.f; x += 1.f)
        for (float y = 9.f; y <= 15.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.4f, layer);
    w.Run(0.5f);
    auto v = w.Make(EVehicle::Compactor, 10.f, 12.f);
    w.Run(1.f);
    const auto comp = [&] // mean over the width of the drum
    {
        float c = 0.f;
        for (int i = 0; i < 20; ++i)
            for (int j = -3; j <= 3; ++j) { const Vec3 p = w.At(16.f + 0.5f * i, 12.f + 0.25f * j); c += w.t->Sample(p.x, p.y).compaction / 140.f; }
        return c;
    };
    const float c0 = comp();
    for (int pass = 0; pass < 4; ++pass)
    {
        VehicleInput in = Drive(pass % 2 ? -0.7f : 0.7f);
        in.toolAction = true;
        v->SetInput(in);
        w.Run(9.f);
    }
    std::printf("  compaction %.2f -> %.2f after 4 passes, tilt %.1f\n", c0, comp(), Tilt(*v));
    Check(comp() > 0.75f && comp() > c0 + 0.3f, "compacts gravel");
}

void Bike()
{
    World w(260.f, 40.f, 0.9f);
    // A ramp: 9 m long, 1.8 m high, then a drop and a downhill landing.
    const float base = w.At(1.f, 1.f).z;
    for (int y = 0; y < w.t->CellsY(); ++y)
        for (int x = 0; x < w.t->CellsX(); ++x)
        {
            const float m = x * 0.25f - 90.f;
            float h = 0.f;
            if (m > 0.f && m <= 9.f) h = 1.8f * (m / 9.f) * (m / 9.f);
            else if (m > 14.f && m < 32.f) h = 1.8f * (32.f - m) / 18.f;
            if (h > 0.f) w.t->SetHeight(x, y, base + h);
        }
    for (float x = 88.f; x < 125.f; x += 0.5f)
        for (float y = 14.f; y < 26.f; y += 0.5f) for (int i = 0; i < 4; ++i) w.t->Compact(w.At(x, y), 0.36f, 300000.f, 0.2f);
    auto v = w.Make(EVehicle::DirtBike, 20.f, 20.f);
    w.Run(1.f);
    const Vec3 start = v->ModelTransform().pos;
    float air = 0.f, longest = 0.f, tilt = 0.f, high = 0.f, steer = 0.f;
    w.Run(14.f, [&]
    {
        const Transform m = v->ModelTransform();
        const float s = v->Telemetry().speed;
        steer = Clamp(-(m.pos.y - start.y) * 0.15f - m.rot.Rotate({1.f, 0.f, 0.f}).y * 1.5f, -1.f, 1.f);
        v->SetInput(Drive(m.pos.x - start.x > 110.f ? 0.f : (s < 15.f ? 0.8f : 0.1f), steer, m.pos.x - start.x > 115.f ? 0.5f : 0.f));
        const float gap = m.pos.z - w.t->HeightAt(m.pos.x, m.pos.y);
        air = gap > 0.25f ? air + kFrame : 0.f;
        longest = std::max(longest, air);
        high = std::max(high, gap);
        tilt = std::max(tilt, Tilt(*v));
    });
    std::printf("  jump: %.2f s in the air, %.2f m high, max tilt %.0f deg, final tilt %.1f, speed %.1f\n", longest, high, tilt, Tilt(*v), v->Telemetry().speed);
    Check(longest > 0.35f, "leaves the ground");
    Check(tilt < 60.f && Tilt(*v) < 10.f, "lands and stays upright");
    // Wheelie: full throttle leaning back from standstill.
    v->Teleport({w.At(150.f, 20.f), Quat()});
    v->SetInput(VehicleInput());
    w.Run(1.f);
    VehicleInput in = Drive(1.f);
    in.hydraulic[0] = -1.f;
    v->SetInput(in);
    float pitch = 0.f;
    w.Run(3.f, [&] { pitch = std::max(pitch, v->Telemetry().pitch * kDeg); });
    std::printf("  wheelie %.0f deg, tilt now %.0f\n", pitch, Tilt(*v));
    Check(pitch > 8.f && Tilt(*v) < 70.f, "wheelies without looping");
}

// A full bed must be empty soon after the body is up, whatever the soil.
void TipFull()
{
    struct Mix { const char* name; ESoil soil; float moist; } mixes[] = {{"gravel", ESoil::Gravel, 0.1f}, {"topsoil", ESoil::Topsoil, 0.25f}, {"clay", ESoil::Clay, 0.25f}, {"mud", ESoil::Mud, 0.8f}};
    for (const Mix& mix : mixes)
    {
        World w(50.f, 30.f, 0.9f);
        auto v = w.Make(EVehicle::ArticulatedTruck, 30.f, 15.f);
        SoilLoad s;
        s.volume[int(mix.soil)] = 40.f;
        s.moisture = mix.moist;
        AddLoad(*v, s);
        w.Run(1.f);
        const double before = w.t->TotalMass();
        const float mass = v->Telemetry().loadMass;
        std::printf("  %-8s", mix.name);
        const float full = v->Load().Total();
        float parked = full, split = 0.f, heap = 0.f, jack = 0.f;
        for (int i = 0; i < 12; ++i)
        {
            v->SetInput(Tool(1.f, 0.f, 0.f, 0.f, i > 6 ? 0.12f : 0.f)); // stands for 14 s, then creeps forward off the heap as drivers do
            w.Run(2.f);
            std::printf(" %5.2f", v->Load().Total());
            if (i == 6)
            {
                parked = v->Load().Total();
                // One heap: up to one crest and down again. Its crest lies up to 1.5 m behind the tail, so the slope up to it
                // is no second heap; a dip between two crests is.
                const Vec3 o = v->ModelTransform().pos;
                float rise = 0.f, top = 0.f, h[40];
                for (int k = 0; k < 40; ++k) top = std::max(top, h[k] = w.t->HeightAt(o.x - 4.f - 0.25f * k, o.y) - w.t->HeightAt(o.x - 14.f, o.y));
                for (int k = 1; k < 39; ++k)
                    rise = std::max(rise, std::min(*std::max_element(h, h + k), *std::max_element(h + k + 1, h + 40)) - h[k]);
                std::printf(" [heap %.2f m, dip between crests %.2f m]", top, rise);
                const float under = w.t->HeightAt(o.x - 2.97f, o.y + 1.1f) - w.t->HeightAt(o.x + 2.9f, o.y + 1.1f);
                jack = std::max(std::fabs(under), Tilt(*v) * 0.02f);
                std::printf(" [ground under the rear wheels %+.2f m, tilt %.1f]", under, Tilt(*v));
                split = rise;
                heap = top;
            }
        }
        std::printf(" m3 every 2 s, tilt %.1f\n", Tilt(*v));
        Check(parked < 0.4f * full, "most of the load leaves a parked truck");
        Check(heap > 0.3f && split < 0.10f, "in one heap");
        Check(jack < 0.12f, "that does not lift the truck");
        Check(v->Load().Total() < 2.5f && Tilt(*v) < 8.f, "a raised body empties");
        Check(std::fabs(w.t->TotalMass() - before - (mass - v->Telemetry().loadMass)) < 60.0, "and no soil is lost");
    }
}

// Full throttle into steep heaps: the bike may jump, scramble or stop, but the rider must not be thrown onto the rear wheel.
void BikeHeap()
{
    int runs = 0, over = 0;
    float worst = 0.f;
    for (float size : {2.5f, 4.f, 5.f, 6.f})
        for (float from : {9.f, 11.f, 13.f, 15.f}) // different speeds at the heap
        for (float cut : {0.f, 20.2f, 20.7f, 21.2f}) // also with the front dug away, which leaves a steep face
        for (float y : {15.f, 15.8f})
        {
            World w(60.f, 30.f, 0.6f);
            SoilLoad heap;
            for (int i = 0; i < 3; ++i)
            {
                heap = SoilLoad();
                heap.volume[int(ESoil::Clay)] = size;
                heap.moisture = 0.3f;
                w.t->Deposit(w.At(21.f + 0.6f * i, 15.f), 2.f, heap);
            }
            for (int cy = 0; cy < w.t->CellsY(); ++cy)
                for (int cx = 0; cx * 0.25f < cut; ++cx) w.t->SetHeight(cx, cy, w.At(5.f, 5.f).z);
            w.Run(2.f);
            auto v = w.Make(EVehicle::DirtBike, from, y);
            w.Run(1.f);
            v->SetInput(Drive(1.f));
            float nose = 0.f, up = 1.f, back = 0.f;
            w.Run(3.4f, [&] { const Transform m = v->ModelTransform(); nose = std::max(nose, std::asin(Clamp(m.rot.Rotate({1.f, 0.f, 0.f}).z, -1.f, 1.f)) * kDeg); up = std::min(up, m.rot.Rotate({0.f, 0.f, 1.f}).z); });
            VehicleInput stop; stop.brake = 1.f;
            v->SetInput(stop);
            w.Run(1.2f);
            back = v->Telemetry().speed;
            const float high = w.At(21.6f, 15.f).z - w.At(40.f, 15.f).z;
            ++runs;
            worst = std::max(worst, nose);
            const bool good = nose < 72.f && up > 0.2f && back > -1.5f;
            if (good) continue;
            ++over;
            std::printf("  from %.0f, heap %.2f m, cut at %.1f, %.1f m beside: nose up to %.0f deg, least upright %.2f, %.1f km/h after braking\n", from, high, cut, y - 15.f, nose, up, back * 3.6f);
        }
    std::printf("  %d runs, nose up to %.0f deg, %d thrown\n", runs, worst, over);
    Check(over == 0, "the rider keeps the bike under him");
}

// On its back with soil fallen 1.5 m deep around it: the ground lifts it out, it does not shoot it into the air.
void Buried()
{
    for (EVehicle type : {EVehicle::Dozer, EVehicle::ArticulatedTruck})
    {
        World w(48.f, 32.f);
        auto v = w.Make(type, 24.f, 16.f);
        v->Teleport({w.At(24.f, 16.f) + Vec3(0.f, 0.f, 3.f), Quat::FromAxisAngle({1.f, 0.f, 0.f}, kPi)});
        w.Run(4.f);
        const float ground = w.At(4.f, 4.f).z;
        for (int y = 0; y < w.t->CellsY(); ++y) for (int x = 0; x < w.t->CellsX(); ++x) w.t->SetHeight(x, y, ground + 1.5f);
        const float low = v->ModelTransform().pos.z;
        float was = low, fast = 0.f;
        w.Run(6.f, [&] { const float z = v->ModelTransform().pos.z; fast = std::max(fast, (z - was) / kFrame); was = z; });
        std::printf("  %-9s lifted %.2f m, at up to %.1f m/s\n", kNames[int(type)], was - low, fast);
        Check(fast < 3.f, "buried on its back it is not shot out");
        Check(was - low > 1.f, "but it does come out");
    }
}

// Loose soil falls on and beside every machine: it must not grow into the body, lift the machine or hold it for good.
void Showered()
{
    // Without grains (only by the console, for tests) a pour is ground at once, also inside a machine: not covered here.
    if (!HasGrains(*World(8.f, 8.f).t)) { std::printf("  only with grains, as in the game\n"); return; }
    for (int k = 0; k < int(EVehicle::Count); ++k)
        for (float side : {0.f, 1.2f})
        {
            const veh::Spec& s = veh::GetSpec(EVehicle(k));
            World w(48.f, 32.f, 0.9f);
            auto v = w.Make(EVehicle(k), 20.f, 16.f);
            w.Run(2.f);
            const Vec3 a = v->ModelTransform().pos;
            const float flat = w.At(4.f, 4.f).z;
            float was = a.z, fast = 0.f, high = 0.f, lean = 0.f, inside = 0.f, parked = 0.f, sunk = 0.f;
            const auto watch = [&]
            {
                const Transform m = v->ModelTransform();
                fast = std::max(fast, (m.pos.z - was) / kFrame);
                was = m.pos.z;
                high = std::max(high, m.pos.z - a.z);
                lean = std::max(lean, Tilt(*v));
                if (lean > 45.f) return; // lies on its side: the boxes below no longer say what is under it
                for (const veh::BoxSpec& b : s.boxes)
                {
                    if (b.body != 0) continue;
                    const Vec3 c = m.ToWorld(b.centre - Vec3(0.f, 0.f, b.half.z));
                    if (c.z - flat < 0.2f) continue;
                    // The boxes of tracks reach to the ground: they sink into loose soil, which is not soil in the body.
                    float& deep = b.centre.z - b.half.z < 0.08f ? sunk : inside;
                    deep = std::max(deep, w.t->HeightAt(c.x, c.y) - c.z);
                }
            };
            for (int i = 0; i < 12; ++i)
            {
                SoilLoad heap;
                heap.volume[int(ESoil::Topsoil)] = k == int(EVehicle::DirtBike) ? 0.12f : 0.5f;
                heap.moisture = 0.2f;
                const float along = (i % 4 - 1.5f) * (k == int(EVehicle::DirtBike) ? 0.4f : 0.9f);
                PourSoil(*w.t, a + Vec3(along, side * (k == int(EVehicle::DirtBike) ? 0.6f : 1.4f), 3.2f), 0.4f, {0.f, 0.f, -2.f}, heap);
                w.Run(0.5f, watch);
            }
            w.Run(3.f, watch);
            parked = inside;
            inside = 0.f;
            float moved = 99.f;
            if (EVehicle(k) != EVehicle::Trailer && lean < 45.f)
            {
                const Vec3 b = v->ModelTransform().pos;
                v->SetInput(Drive(1.f));
                w.Run(5.f, watch);
                moved = Length(v->ModelTransform().pos - b);
            }
            std::printf("  %-9s %s: ground %.2f m into the parked body, %.2f m while driving off, tracks sunk %.2f m, lifted %.2f m at up to %.1f m/s, lean %.0f deg, then drove %.1f m\n", kNames[k], side > 0.f ? "beside" : "on top", parked, inside, sunk, high, fast, lean, moved);
            Check(parked < 0.08f, "soil does not grow into the body");
            Check(sunk < 0.20f, "its tracks sink no deeper than loose soil lets them");
            Check(fast < 1.5f && high < 0.45f, "it does not throw the machine up");
            Check(moved > 2.f, "and the machine drives out of it");
        }
}
// A truck hung up on its belly with every wheel in the air: the wheels race, the box must stay low and slip must show.
void HungUp()
{
    World w(60.f, 24.f);
    for (int y = 0; y < w.t->CellsY(); ++y)
        for (int x = 0; x < w.t->CellsX(); ++x)
        {
            const float px = x * 0.25f - 20.f, py = std::fabs(y * 0.25f - 12.f);
            const bool belly = px > -4.2f && px < 1.2f && py < 0.6f, nose = px > 4.1f && px < 5.6f && py < 1.4f;
            if (belly || nose) w.t->SetHeight(x, y, w.At(x * 0.25f, y * 0.25f).z + 1.1f);
        }
    auto v = w.Make(EVehicle::ArticulatedTruck, 20.f, 12.f);
    v->Teleport({w.At(20.f, 12.f) + Vec3(0.f, 0.f, 0.6f), Quat()});
    w.Run(1.f);
    const Vec3 a = v->ModelTransform().pos;
    v->SetInput(Drive(0.8f));
    float slip = 1.f, rise = 0.f;
    int gear = 0;
    w.Run(1.f);
    w.Run(7.f, [&] { slip = std::min(slip, v->Telemetry().slip); gear = std::max(gear, v->Telemetry().gear); });
    rise = a.z - w.At(20.f, 12.f).z;
    std::printf("  hung up %.2f m high, moved %.2f m, highest gear %d, least slip %.2f, %.0f rpm\n", rise, Length(v->ModelTransform().pos - a), gear, slip, v->Telemetry().rpm);
    Check(Length(v->ModelTransform().pos - a) < 1.f, "stays hung up");
    Check(gear <= 1 && slip > 0.8f, "holds the lowest gear and reports the slip");
}

// Uphill the machine rises faster than 1 m/s with the ground: its belly must still rest on a ridge between the wheels.
void Scrape()
{
    World w(110.f, 24.f);
    for (int y = 0; y < w.t->CellsY(); ++y)
        for (int x = 0; x < w.t->CellsX(); ++x)
        {
            const float px = x * 0.25f, py = std::fabs(y * 0.25f - 12.f);
            const bool ridge = px > 45.f && std::fmod(px, 12.f) < 2.f && py < 0.6f;
            w.t->SetHeight(x, y, 40.f + 0.2f * std::max(0.f, px - 30.f) + (ridge ? 0.9f : 0.f));
        }
    auto v = w.Make(EVehicle::ArticulatedTruck, 12.f, 12.f);
    w.Run(1.f);
    v->SetInput(Drive(1.f));
    float low = 9.f;
    w.Run(15.f, [&] { const Vec3 p = v->ModelTransform().pos; low = std::min(low, p.z - w.t->HeightAt(p.x, p.y)); });
    std::printf("  belly ridge of 0.9 m on a 20 %% climb: up to %.2f m above the wheels' ground\n", -low);
    Check(low > -0.87f, "the belly rests on the ridge while the machine climbs"); // 0.90 m without
}

// Meadow slopes and knolls: everything that rolls or crawls, the truck also with a full bed.
struct Climb { float way, best, slip, tilt, last; };
Climb Go(EVehicle type, bool full, const std::function<float(float, float)>& shape, float yaw, float seconds, float x0 = 14.f, float pace = 100.f)
{
    World w(100.f, 60.f);
    for (int y = 0; y < w.t->CellsY(); ++y)
        for (int x = 0; x < w.t->CellsX(); ++x) w.t->SetHeight(x, y, 40.f + shape(x * 0.25f, y * 0.25f));
    w.Run(0.5f);
    auto v = w.Make(type, x0, 30.f, yaw);
    if (full)
    {
        SoilLoad gravel;
        gravel.volume[int(ESoil::Gravel)] = 40.f;
        AddLoad(*v, gravel);
    }
    w.Run(1.5f);
    const Vec3 a = v->ModelTransform().pos;
    Climb r{};
    w.Run(seconds, [&]
    {
        const Transform& m = v->ModelTransform();
        const Vec3 f = m.rot.Rotate({1.f, 0.f, 0.f});
        v->SetInput(Drive(Clamp((pace - v->Telemetry().speed) * 0.4f, 0.f, 1.f), Clamp(2.f * (yaw - std::atan2(f.y, f.x)), -1.f, 1.f))); // the driver keeps his line
        const VehicleTelemetry t = v->Telemetry();
        r.best = std::max(r.best, t.speed * 3.6f);
        r.slip = std::max(r.slip, t.slip);
        r.tilt = std::max(r.tilt, Tilt(*v));
        r.last = t.speed * 3.6f;
    });
    const Vec3 d = v->ModelTransform().pos - a;
    r.way = d.x * std::cos(yaw) + d.y * std::sin(yaw);
    return r;
}

void Hills()
{
    const EVehicle all[] = {EVehicle::ArticulatedTruck, EVehicle::ArticulatedTruck, EVehicle::WheelLoader, EVehicle::Dozer, EVehicle::Excavator, EVehicle::Compactor, EVehicle::DirtBike};
    const char* names[] = {"truck", "truck 28t", "loader", "dozer", "excavator", "roller", "bike"};
    std::printf("  metres in 8 s from standstill / last km/h\n  %-22s", "");
    for (const char* n : names) std::printf("%14s", n);
    std::printf("\n");
    const auto row = [&](const char* name, const std::function<float(float, float)>& shape, float yaw, float seconds, float x0)
    {
        std::printf("  %-22s", name);
        std::vector<Climb> r;
        for (int k = 0; k < 7; ++k)
        {
            r.push_back(Go(all[k], k == 1, shape, yaw, seconds, x0, k == 6 && seconds > 8.5f ? 7.f : 100.f)); // over the knolls the bike takes it easy: 25 km/h
            std::printf("  %5.1f/%-6.1f", r.back().way, r.back().last);
        }
        std::printf("\n");
        return r;
    };
    char text[40];
    bool climbs = true, stands = true, crosses = true;
    const auto over = [&](const std::vector<Climb>& r) { for (const Climb& c : r) crosses = crosses && c.way > 10.f && c.tilt < 75.f; };
    for (float g : {0.10f, 0.15f, 0.25f, 0.35f})
    {
        std::snprintf(text, sizeof(text), "up %.0f %%", g * 100.f);
        const std::vector<Climb> up = row(text, [g](float x, float) { return g * x; }, 0.f, 8.f, 14.f);
        std::snprintf(text, sizeof(text), "across %.0f %%", g * 100.f);
        const std::vector<Climb> across = row(text, [g](float, float y) { return g * y; }, 0.f, 8.f, 14.f);
        for (int k = 0; k < 7; ++k)
        {
            // A full truck may crawl on the two steep slopes; everything else climbs dry grass from a standstill.
            climbs = climbs && up[size_t(k)].way > (k == 1 && g > 0.2f ? 2.f : 4.f) && up[size_t(k)].last > 0.5f;
            stands = stands && across[size_t(k)].way > 8.f && (k == 6 || across[size_t(k)].tilt < std::atan(g) * kDeg + 6.f);
        }
    }
    struct Knoll { float high, along; } knolls[] = {{1.f, 15.f}, {1.f, 30.f}, {2.f, 20.f}, {2.f, 30.f}, {3.f, 30.f}};
    for (const Knoll& k : knolls)
    {
        std::snprintf(text, sizeof(text), "ridges %.0f m / %.0f m", k.high, k.along);
        over(row(text, [k](float x, float) { return 0.5f * k.high * (1.f - std::cos(2.f * kPi * (x - 14.f) / k.along)); }, 0.f, 12.f, 14.f));
        std::snprintf(text, sizeof(text), "knolls %.0f m / %.0f m", k.high, k.along);
        over(row(text, [k](float x, float y) { return 0.5f * k.high * (1.f - std::cos(2.f * kPi * (x - 14.f) / k.along) * std::cos(2.f * kPi * (y - 30.f + 0.2f * k.along) / k.along)); }, 0.f, 12.f, 14.f));
        // Standing on the top.
        std::snprintf(text, sizeof(text), "start on top %.0f/%.0f", k.high, k.along);
        over(row(text, [k](float x, float y) { return 0.5f * k.high * (1.f + std::cos(2.f * kPi * (x - 14.f) / k.along) * std::cos(2.f * kPi * (y - 30.f) / k.along)); }, 0.f, 9.f, 14.f));
    }
    Check(climbs, "every machine climbs dry grass of 10 to 35 %, the full truck slowly");
    Check(stands, "every machine drives across the same slopes without tipping");
    Check(crosses, "every machine gets over ridges and knolls of 1 to 3 m, also from a stop on the top");
}

void Hitch()
{
    World w(80.f, 30.f);
    auto trailer = w.Make(EVehicle::Trailer, 20.f, 15.f);
    // Loader hitch 3.45 m behind its centre, tongue 2.95 m ahead of the trailer's.
    auto loader = w.Make(EVehicle::WheelLoader, 20.f + 2.95f + 3.45f + 0.4f, 15.f);
    w.Run(1.f);
    VehicleInput in;
    in.toolAction = true;
    loader->SetInput(in);
    w.Run(0.1f);
    loader->SetInput(Drive(0.6f));
    w.Run(6.f);
    const float gap = Length(loader->ModelTransform().ToWorld(loader->HitchLocal()) - trailer->ModelTransform().ToWorld(trailer->HitchLocal()));
    std::printf("  hitch gap %.3f m, trailer %.1f km/h, tilt %.1f\n", gap, trailer->Telemetry().speed * 3.6f, Tilt(*trailer));
    Check(gap < 0.03f && trailer->Telemetry().speed > 1.f, "tows on the ball hitch");
    std::vector<uint8_t> a, b;
    loader->Save(a);
    trailer->Save(b);
    Check(loader->Restore(a.data(), a.size()) && trailer->Restore(b.data(), b.size()), "restores hitched");
    w.Run(1.f);
    Check(Length(loader->ModelTransform().ToWorld(loader->HitchLocal()) - trailer->ModelTransform().ToWorld(trailer->HitchLocal())) < 0.05f, "couples again after loading");
    loader->SetInput(in);
    w.Run(0.1f);
    loader->SetInput(Drive(0.6f));
    w.Run(3.f);
    Check(Length(loader->ModelTransform().pos - trailer->ModelTransform().pos) > 8.f, "uncouples");
}

void Rocks()
{
    World w(50.f, 30.f);
    auto v = w.Make(EVehicle::Dozer, 12.f, 15.f);
    BodyDef d;
    d.mass = 1500.f;
    d.inertia = {250.f, 250.f, 250.f};
    Shape s;
    s.radius = 0.55f;
    d.shapes.push_back(s);
    d.transform.pos = w.At(19.f, 15.f) + Vec3(0.f, 0.f, 0.6f);
    d.userTag = TagRock;
    const BodyId rock = w.p->CreateBody(d);
    w.Run(1.f);
    const float x0 = w.p->GetState(rock).transform.pos.x;
    v->SetInput(Tool(-0.3f, 0.f, 0.f, 0.f, 0.7f));
    w.Run(1.f);
    v->SetInput(Drive(0.7f));
    w.Run(7.f);
    std::printf("  rock pushed %.1f m\n", w.p->GetState(rock).transform.pos.x - x0);
    Check(w.p->GetState(rock).transform.pos.x - x0 > 2.f, "blade pushes a 1.5 t rock");
}

void Chaos()
{
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> u(-1.f, 1.f);
    for (int k = 0; k < int(EVehicle::Count); ++k)
    {
        World w(80.f, 80.f);
        for (int y = 0; y < w.t->CellsY(); ++y)
            for (int x = 0; x < w.t->CellsX(); ++x)
                w.t->SetHeight(x, y, w.At(x * 0.25f, y * 0.25f).z + 0.8f * std::sin(x * 0.11f) * std::cos(y * 0.13f));
        auto v = w.Make(EVehicle(k), 40.f, 40.f);
        w.Run(0.5f);
        const double before = w.t->TotalMass();
        bool finite = true;
        float fastest = 0.f, spin = 0.f;
        VehicleInput in;
        int f = 0;
        w.Run(24.f, [&]
        {
            if (f++ % 70 == 0)
            {
                in = Drive(u(rng) > 0.f ? 1.f : -1.f, u(rng) > 0.f ? 1.f : -1.f, u(rng) > 0.7f ? 1.f : 0.f);
                for (float& h : in.hydraulic) h = u(rng) * 1.5f;
                in.toolAction = u(rng) > 0.f;
                in.autoGrade = u(rng) > 0.5f;
                in.gradePoint = {u(rng) * 50.f, u(rng) * 50.f, u(rng) * 20.f};
                in.gradeNormal = Normalize({u(rng), u(rng), u(rng)});
                if (f % 350 == 1) in.throttle = std::nanf("");
            }
            v->SetInput(in);
            const BodyState s = w.p->GetState(v->Chassis());
            finite = finite && std::isfinite(s.transform.pos.x + s.transform.pos.y + s.transform.pos.z + s.vel.x + s.angVel.x);
            fastest = std::max(fastest, Length(s.vel));
            spin = std::max(spin, Length(s.angVel));
        });
        const double change = w.t->TotalMass() + v->Load().Mass() - before;
        std::printf("  %-9s max %.1f m/s, %.1f rad/s, tilt %.0f deg, mass change %.1f kg\n", kNames[k], fastest, spin, Tilt(*v), change);
        Check(finite && fastest < 45.f, "no NaN, no explosion");
        Check(std::fabs(change) < 60.0, "mass conserved");
    }
}

void SaveRestore()
{
    for (int k = 0; k < int(EVehicle::Count); ++k)
    {
        World w(60.f, 40.f);
        auto v = w.Make(EVehicle(k), 20.f, 20.f);
        VehicleInput in = Drive(0.6f, 0.5f);
        in.hydraulic[0] = 0.5f;
        v->SetInput(in);
        w.Run(2.f);
        std::vector<uint8_t> data;
        v->Save(data);
        const Transform a = v->ModelTransform();
        const std::vector<PartPose> parts = v->Parts();
        v->Teleport({w.At(45.f, 10.f), Quat::FromAxisAngle({0.f, 0.f, 1.f}, 2.f)});
        v->SetInput(VehicleInput());
        w.Run(1.f);
        const bool moved = Length(v->ModelTransform().pos - a.pos) > 5.f && Tilt(*v) < 8.f;
        const bool ok = v->Restore(data.data(), data.size());
        float diff = Length(v->ModelTransform().pos - a.pos);
        const std::vector<PartPose>& now = v->Parts();
        for (size_t i = 0; i < parts.size() && now.size() == parts.size(); ++i)
            if (parts[i].part != EPart::Wheel && parts[i].part != EPart::Drum && parts[i].part != EPart::Fork && parts[i].part != EPart::Swingarm)
                diff = std::max(diff, Length(now[i].local.pos - parts[i].local.pos));
        data[data.size() / 2] ^= 0x5A;
        const bool rejects = !v->Restore(data.data(), data.size() - 1);
        std::printf("  %-9s difference %.4f m\n", kNames[k], diff);
        Check(moved && ok && diff < 0.002f && rejects, "teleport, restore round trip");
        w.Run(0.5f);
    }
}

void Cost()
{
    for (int k = 0; k < 6; ++k)
    {
        World w(120.f, 40.f);
        for (int pass = 0; pass < 2; ++pass)
        {
            std::unique_ptr<IVehicle> v;
            if (pass) v = w.Make(EVehicle(k), 15.f, 20.f);
            w.Run(1.f);
            if (v) v->SetInput(Tool(k == 5 ? 0.f : -0.2f, 0.f, 0.f, 0.f, 0.6f));
            const auto t0 = std::chrono::steady_clock::now();
            w.Run(5.f);
            const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / 300.0;
            if (pass) std::printf("  %-9s working: %.0f us per 60 Hz frame, terrain and physics included\n", kNames[k], us);
            if (pass) Check(us < 1500.0, "fits the frame budget");
        }
    }
}
} // namespace

int main(int argc, char** argv)
{
    const struct { const char* name; void (*run)(); } tests[] = {
        {"settle", Settle}, {"slope", Slope}, {"speed", Speed}, {"steering", Steering}, {"dozer", Dozer}, {"autograde", AutoGrade}, {"gradeup", GradeUp},
        {"loader", Loader}, {"excavator", Excavator}, {"level", LevelHelp}, {"digging", Digging}, {"back", BucketBack}, {"arms", LoaderArms}, {"bikebrake", BikeBrake}, {"truck", Truck}, {"weight", Weight}, {"buried", Buried}, {"showered", Showered}, {"hungup", HungUp}, {"scrape", Scrape}, {"tipfull", TipFull}, {"bikeheap", BikeHeap}, {"hills", Hills}, {"haul", Haul}, {"roller", Roller}, {"bike", Bike},
        {"hitch", Hitch}, {"rocks", Rocks}, {"chaos", Chaos}, {"save", SaveRestore}, {"cost", Cost}};
    const auto start = std::chrono::steady_clock::now();
    for (const auto& t : tests)
    {
        if (argc > 1 && !std::strstr(t.name, argv[1])) continue;
        std::printf("%s\n", t.name);
        const auto t0 = std::chrono::steady_clock::now();
        t.run();
        std::printf("  [%.1f s]\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
        std::fflush(stdout);
    }
    std::printf("%d failed, %.1f s\n", gFailed, std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    return gFailed ? 1 : 0;
}
