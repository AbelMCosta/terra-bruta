// The motorcycle as a player with a keyboard rides it: keys are fully on or off.
#include "IVehicle.h"
#include "Vehicle/BikeGeometry.h"
#include "Vehicle/VehicleSim.h"

#include <algorithm>
#include <cstdio>
#include <functional>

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

struct World
{
    std::unique_ptr<ITerrain> t;
    std::unique_ptr<IPhysics> p;
    World(float lengthX, float lengthY, float compaction, float grade = 0.f)
    {
        TerrainConfig c;
        c.cellsX = int(lengthX * 4.f) + 1;
        c.cellsY = int(lengthY * 4.f) + 1;
        c.flat = true;
        c.flatCompaction = compaction;
        t = CreateTerrain(c);
        // Level run-in of 12 m, then the hill.
        for (int y = 0; grade > 0.f && y < c.cellsY; ++y)
            for (int x = 0; x < c.cellsX; ++x) t->SetHeight(x, y, 40.f + grade * std::max(0.f, x * 0.25f - 12.f));
        p = CreatePhysics(*t);
    }
    Vec3 At(float x, float y) const
    {
        const Vec3 o = t->Origin();
        return {o.x + x, o.y + y, t->HeightAt(o.x + x, o.y + y)};
    }
    void Rain(float millimetres) // all of it in a minute, then ten seconds to run off
    {
        t->SetRain(millimetres * 60.f);
        for (int i = 0; i < 600; ++i) t->Step(0.1f);
        t->SetRain(0.f);
        for (int i = 0; i < 100; ++i) t->Step(0.1f);
    }
    void Run(float seconds, const std::function<void(float)>& each)
    {
        for (int i = 0; i < int(seconds / kFrame + 0.5f); ++i) { each(i * kFrame); p->Tick(kFrame); }
    }
};

struct Pose { float lean, side, yaw; Vec3 f; };
Pose Look(const IVehicle& v)
{
    const Transform m = v.ModelTransform();
    const Vec3 f = m.rot.Rotate({1.f, 0.f, 0.f}), up = m.rot.Rotate({0.f, 0.f, 1.f});
    const Vec3 flat = Normalize(Vec3(f.x, f.y, 0.f), {1.f, 0.f, 0.f});
    return {std::atan2(up.x * -flat.y + up.y * flat.x, up.z) * kDeg, 0.f, std::atan2(f.y, f.x) * kDeg, f};
}

// Keys: hold a pace, then full left, full right, full left, let go. Does it stay up, and does it calm down?
void Slalom()
{
    bool up = true, calm = true, holds = true, turns = true;
    for (float wet : {0.f, 6.f})
        for (float pack : {0.45f, 0.75f})
            for (float pace : {4.f, 8.f, 13.f, 18.f})
            {
                World w(260.f, 160.f, pack);
                if (wet > 0.f) w.Rain(wet);
                auto v = CreateVehicle(EVehicle::DirtBike, *w.p, w.At(10.f, 80.f), 0.f);
                float most = 0.f, slide = 0.f, after = 0.f, turned = 0.f, last = 0.f, first = 0.f;
                Vec3 before = v->ModelTransform().pos;
                const TerrainSample g = w.t->Sample(w.At(30.f, 80.f).x, w.At(30.f, 80.f).y);
                w.Run(13.f, [&](float s)
                {
                    VehicleInput in;
                    in.throttle = v->Telemetry().speed < pace ? 1.f : 0.f;
                    if (s > 6.f && s < 7.f) in.steer = -1.f;
                    else if (s >= 7.f && s < 8.f) in.steer = 1.f;
                    else if (s >= 8.f && s < 9.f) in.steer = -1.f;
                    v->SetInput(in);
                    const Pose q = Look(*v);
                    const Vec3 now = v->ModelTransform().pos, d = (now - before) * (1.f / kFrame);
                    before = now;
                    const float fast = std::hypot(d.x, d.y);
                    if (s > 1.f) most = std::max(most, std::fabs(q.lean));
                    if (fast > 2.f) slide = std::max(slide, std::fabs(std::atan2(q.f.x * d.y - q.f.y * d.x, q.f.x * d.x + q.f.y * d.y)) * kDeg);
                    if (s <= 6.f) first = q.yaw;
                    if (s <= 7.f) turned = std::fabs(q.yaw - first);
                    if (s > 10.5f) after = std::max(after, std::fabs(q.lean));
                    last = std::fabs(q.lean);
                });
                std::printf("  rain %.0f pack %.2f moist %.2f, %4.1f m/s: lean up to %3.0f, side slip %3.0f, first turn %3.0f deg, calm to %4.1f, end %.0f deg\n", wet, pack, g.moisture, pace, most, slide, turned, after, last);
                up = up && most < 60.f;
                holds = holds && slide < 25.f;
                calm = calm && after < 6.f;
                turns = turns && turned > (pace > 15.f ? 8.f : 12.f);
            }
    Check(up, "never thrown down by the steering keys");
    Check(holds, "no more than 25 degrees of side slip");
    Check(calm, "upright and calm 1.5 s after the keys are let go");
    Check(turns, "still turns");
}

// Out of the water and up the hill, throttle key held down, from standing and again from a stop halfway.
void OutOfWater()
{
    bool climbs = true, again = true;
    for (float rain : {0.f, 6.f, 20.f})
        for (float pack : {0.30f, 0.60f})
            for (float grade : {0.15f, 0.30f, 0.45f, 0.60f})
            {
                World w(70.f, 24.f, pack, grade);
                if (rain > 0.f) w.Rain(rain);
                for (int i = 0; i < 4; ++i) w.t->AddWater(w.At(4.f + 2.f * i, 12.f), 3.f, 3.f); // a ford at the foot
                auto v = CreateVehicle(EVehicle::DirtBike, *w.p, w.At(8.f, 12.f), 0.f);
                const float x0 = v->ModelTransform().pos.x;
                const auto ride = [&](float seconds, float throttle, float brake)
                {
                    float slip = 0.f;
                    w.Run(seconds, [&](float)
                    {
                        const Pose q = Look(*v);
                        VehicleInput in;
                        in.throttle = throttle;
                        in.brake = brake;
                        in.steer = q.yaw > 4.f ? -1.f : (q.yaw < -4.f ? 1.f : 0.f); // keys
                        v->SetInput(in);
                        slip += v->Telemetry().slip * kFrame / seconds;
                    });
                    return slip;
                };
                const float water = w.t->Sample(w.At(8.f, 12.f).x, w.At(8.f, 12.f).y).waterDepth;
                ride(1.f, 0.f, 0.f);
                const float s1 = ride(6.f, 1.f, 0.f);
                const float way = v->ModelTransform().pos.x - x0;
                // Again from standing, in the middle of the hill.
                v->Teleport({w.At(30.f, 12.f), Quat::FromAxisAngle({0.f, 1.f, 0.f}, -std::atan(grade))});
                ride(1.5f, 0.f, 1.f);
                const float x1 = v->ModelTransform().pos.x;
                const float s2 = ride(4.f, 1.f, 0.f);
                const float more = v->ModelTransform().pos.x - x1;
                const TerrainSample g = w.t->Sample(w.At(33.f, 14.f).x, w.At(33.f, 14.f).y);
                std::printf("  rain %2.0f pack %.2f moist %.2f water %.2f, hill %2.0f %%: %5.1f m in 6 s (slip %.2f), from a stop %5.1f m in 4 s (slip %.2f)\n", rain, pack, g.moisture, water, grade * 100.f, way, s1, more, s2);
                if (grade < 0.5f) { climbs = climbs && way > 15.f; again = again && more > 6.f; }
            }
    Check(climbs, "rides out of the water and up hills to 45 %");
    Check(again, "sets off again halfway up");
}

// The game's own map: straight on over the meadow with the throttle key held. How much does it sway?
void Meadow()
{
    TerrainConfig c;
    auto t = CreateTerrain(c);
    auto p = CreatePhysics(*t);
    int down = 0, runs = 0, crashes = 0;
    float sway = 0.f;
    const Vec3 o = t->Origin();
    const float wide = t->CellsX() * t->CellSize(), high = t->CellsY() * t->CellSize();
    for (int k = 0; k < 24; ++k)
    {
        const float x = o.x + wide * (0.25f + 0.5f * float((k * 7) % 24) / 24.f), y = o.y + high * (0.35f + 0.3f * float((k * 11) % 24) / 24.f);
        auto v = CreateVehicle(EVehicle::DirtBike, *p, {x, y, t->HeightAt(x, y)}, 0.7f * k);
        float most = 0.f, sum = 0.f, far = 0.f;
        bool crash = false;
        const Vec3 a = v->ModelTransform().pos;
        for (int i = 0; i < 480; ++i)
        {
            VehicleInput in;
            in.throttle = v->Telemetry().speed < 11.f ? 1.f : 0.f;
            v->SetInput(in);
            p->Tick(kFrame);
            const float lean = std::fabs(Look(*v).lean);
            if (lean > 60.f && most <= 60.f)
            {
                const Vec3 q = v->ModelTransform().pos;
                const TerrainSample g = t->Sample(q.x, q.y);
                std::printf("    thrown at %.1f s, %.1f m/s, soil %d, moist %.2f, water %.2f; ground every 2 m back:", i * kFrame, v->Telemetry().speed, int(g.soil), g.moisture, g.waterDepth);
                const Vec3 back = Normalize(a - q, {1.f, 0.f, 0.f});
                for (int s = -1; s < 7; ++s) std::printf(" %.2f", t->HeightAt(q.x + 2.f * s * back.x, q.y + 2.f * s * back.y) - q.z);
                std::printf("\n");
                // Riding into a rock face or over a cliff is a crash, not a loss of balance.
                for (float turn = 0.f; turn < 6.2f; turn += 0.4f)
                    if (std::fabs(t->HeightAt(q.x + 2.f * std::cos(turn), q.y + 2.f * std::sin(turn)) - t->HeightAt(q.x, q.y)) > 1.5f) { crash = true; break; }
            }
            if (i > 60) { most = std::max(most, lean); sum += lean / 419.f; }
        }
        far = Length(v->ModelTransform().pos - a);
        if (crash) { ++crashes; std::printf("  run %2d: crashed into or off a steep face\n", k); continue; }
        ++runs;
        down += most > 60.f;
        sway += sum;
        std::printf("  run %2d: lean up to %3.0f, mean %4.1f deg, %5.1f m\n", k, most, sum, far);
    }
    sway /= float(std::max(1, runs));
    std::printf("  %d of %d runs thrown, %d crashes, mean lean %.1f deg\n", down, runs, crashes, sway);
    Check(down <= 1 && crashes <= 5, "rides straight over the map without falling");
    Check(sway < 5.f, "without swaying");
}
// The drawn wheels never leave their axles, and the drawn tyre stands where the physics has the ground.
void Axles()
{
    float off = 0.f, gap = 0.f;
    for (float steer = -0.7f; steer < 0.71f; steer += 0.05f)
        for (float up = -0.09f; up < 0.2101f; up += 0.03f)
            for (float roll = -0.8f; roll < 0.81f; roll += 0.2f)
            {
                const float travel[2] = {up, up};
                const Vec3 n = veh::RollRight(roll).Rotate({0.f, 0.f, 1.f});
                const Vec3 ground[2] = {n, n};
                const bike::Pose p = bike::Place(steer, travel, ground);
                off = std::max(off, Length(p.fork.ToWorld({bike::kOffset, 0.f, -bike::kLeg}) - p.wheel[0].pos));
                if (std::fabs(p.slide) > 0.09f / std::cos(bike::kRake) || p.slide > 0.21f) continue; // at a stop the tyre gives
                // Lowest point of the round tyre against the plane under the thin disc of the physics.
                const Vec3 disc(0.74f, 0.f, 0.35f + up), a = veh::YawRight(steer).Rotate({0.f, 1.f, 0.f}), b = p.wheel[0].rot.Rotate({0.f, 1.f, 0.f});
                const float plane = Dot(disc, n) - 0.35f * std::sqrt(1.f - Dot(a, n) * Dot(a, n));
                const float low = Dot(p.wheel[0].pos, n) - 0.30f * std::sqrt(1.f - Dot(b, n) * Dot(b, n)) - 0.05f;
                gap = std::max(gap, std::fabs(low - plane));
            }
    std::printf("    front wheel off its axle by at most %.3f mm, tyre off the ground by at most %.3f mm\n", off * 1000.f, gap * 1000.f);
    Check(off < 0.001f, "front wheel on its axle in every position");
    Check(gap < 0.001f, "front tyre on the ground in every position");

    // The same on the machine itself, ridden over rough ground with full left and right.
    World w(120.f, 60.f, 0.5f);
    for (int x = 60; x < 470; ++x)
        for (int y = 0; y < 241; ++y) w.t->SetHeight(x, y, 40.f + 0.10f * std::sin(x * 0.55f) + 0.04f * std::sin(y * 0.8f + x * 0.2f));
    auto v = CreateVehicle(EVehicle::DirtBike, *w.p, w.At(8.f, 30.f), 0.f);
    float front = 0.f, rear = 0.f, steer = 0.f, most = 0.f, least = 0.f;
    w.Run(10.f, [&](float t) {
        VehicleInput in;
        in.throttle = v->Telemetry().speed < 9.f ? 1.f : 0.f;
        in.steer = t < 2.f ? 0.f : (std::fmod(t, 1.6f) < 0.8f ? 1.f : -1.f);
        v->SetInput(in);
        Transform fork, arm, wheel[2];
        for (const PartPose& p : v->Parts())
        {
            if (p.part == EPart::Fork) fork = p.local;
            if (p.part == EPart::Swingarm) arm = p.local;
            if (p.part == EPart::Wheel) wheel[p.index] = p.local;
        }
        front = std::max(front, Length(fork.ToWorld({bike::kOffset, 0.f, -bike::kLeg}) - wheel[0].pos));
        rear = std::max(rear, Length(arm.ToWorld({-std::sqrt(0.56f * 0.56f + 0.08f * 0.08f), 0.f, 0.f}) - wheel[1].pos));
        steer = std::max(steer, std::fabs(std::asin(Clamp(wheel[0].rot.Rotate({1.f, 0.f, 0.f}).y, -1.f, 1.f))));
        most = std::max(most, wheel[0].pos.z - 0.35f);
        least = std::min(least, wheel[0].pos.z - 0.35f);
    });
    std::printf("    ridden: front %.3f mm, rear %.3f mm off the axle; steering up to %.0f deg, front travel %.0f to %.0f mm\n", front * 1000.f, rear * 1000.f, steer * kDeg, least * 1000.f, most * 1000.f);
    Check(front < 0.001f && rear < 0.001f, "wheels on their axles while riding");
    Check(steer > 0.1f && most > 0.03f, "it steered and the fork worked");
}
} // namespace

int main(int argc, char** argv)
{
    struct { const char* name; void (*run)(); } all[] = {{"axles", Axles}, {"slalom", Slalom}, {"water", OutOfWater}, {"meadow", Meadow}};
    for (const auto& a : all)
    {
        if (argc > 1 && std::string(argv[1]) != a.name) continue;
        std::printf("%s\n", a.name);
        a.run();
    }
    std::printf("%d failed\n", gFailed);
    return gFailed ? 1 : 0;
}
