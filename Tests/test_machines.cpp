// Every machine on every soil in every condition: forward, back, a turn, standing still, on flat, sloping and bumpy ground.
//   test.exe <vehicle> [grains]   0 dozer 1 loader 2 excavator 3 truck 4 roller 5 bike 6 trailer; without a number all
#define _CRT_SECURE_NO_WARNINGS
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main
int main(int argc, char** argv)
{
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;
    const bool grains = argc > 2;
    const ESoil soils[] = {ESoil::Topsoil, ESoil::Sand, ESoil::Clay, ESoil::Gravel, ESoil::Mud, ESoil::Rubble};
    const char* soilNames[] = {"topsoil", "sand", "clay", "gravel", "mud", "rubble"};
    const char* states[] = {"dry", "normal", "wet", "soaked", "water"};
    const char* grounds[] = {"flat", "slope", "bumps"};
    const float moist[] = {0.05f, 0.3f, 0.75f, 1.f, 1.f};
    int runs = 0, bad = 0;
    for (int k = 0; k < int(EVehicle::Count); ++k)
    {
        if (only >= 0 && k != only) continue;
        const EVehicle type = EVehicle(k);
        const bool bike = type == EVehicle::DirtBike, towed = type == EVehicle::Trailer;
        for (int g = 0; g < 3; ++g) for (int s = 0; s < 6; ++s) for (int c = 0; c < 5; ++c)
        {
            if (g == 1 && c == 4) continue; // water does not stand on a slope
            World w(90.f, 40.f);
            const float base = w.At(1.f, 1.f).z;
            for (int y = 0; y < w.t->CellsY(); ++y) for (int x = 0; x < w.t->CellsX(); ++x)
            {
                const float X = x * 0.25f, Y = y * 0.25f;
                if (g == 1) w.t->SetHeight(x, y, base + 0.14f * X); // 8 degrees
                if (g == 2) w.t->SetHeight(x, y, base + 0.14f * std::sin(X * 0.9f) * std::sin(Y * 0.7f + 1.f));
            }
            SoilLoad l; l.moisture = moist[c]; l.volume[int(soils[s])] = 1.6f; // 0.4 m
            for (float x = 2.f; x < 89.f; x += 2.f) for (float y = 2.f; y < 39.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
            if (c == 4) for (float x = 4.f; x < 88.f; x += 4.f) for (float y = 4.f; y < 38.f; y += 4.f) w.t->AddWater(w.At(x, y), 2.5f, 1.6f); // 10 cm
            if (grains) EnableGrains(*w.t);
            w.Run(2.f);
            auto v = w.Make(type, 24.f, 20.f);
            w.Run(1.5f);
            float tilt = 0.f, hop = 0.f, way[2] = {}, slip[2] = {}, turned = 0.f, deep = 0.f;
            bool finite = true;
            Vec3 last = v->ModelTransform().pos;
            const auto watch = [&] { const Vec3 p = v->ModelTransform().pos; finite = finite && std::isfinite(p.x + p.y + p.z); tilt = std::max(tilt, Tilt(*v)); hop = std::max(hop, (p.z - last.z) / kFrame); deep = std::max(deep, w.t->HeightAt(p.x, p.y) - p.z); last = p; };
            const float cruise = bike ? 6.f : 3.f;
            const float power = type == EVehicle::ArticulatedTruck || type == EVehicle::WheelLoader ? 0.7f : 1.f;
            const auto speedy = [&](float want) { return Clamp((want - v->Telemetry().speed) * 1.5f, want > 0.f ? 0.f : -power, want > 0.f ? power : 0.f); };
            const auto heading = [&] { const Vec3 f = v->ModelTransform().rot.Rotate({1.f, 0.f, 0.f}); return std::atan2(f.y, f.x); };
            if (!towed)
            {
                for (int d = 0; d < 2; ++d)
                {
                    const Vec3 from = v->ModelTransform().pos; int n = 0;
                    w.Run(d ? 7.f : 9.f, [&] { v->SetInput(Drive(speedy(d ? -2.f : cruise))); watch(); slip[d] += v->Telemetry().slip; ++n; });
                    slip[d] /= n; const Vec3 to = v->ModelTransform().pos; way[d] = std::hypot(to.x - from.x, to.y - from.y);
                }
                float was = heading();
                w.Run(6.f, [&] { v->SetInput(Drive(speedy(cruise), bike ? 0.4f : 1.f)); watch(); const float h = heading(); turned += std::remainder(h - was, 2.f * kPi); was = h; });
                turned = std::fabs(turned) * kDeg;
                w.Run(3.f, [&] { v->SetInput(Drive(0.f, 0.f, 1.f)); watch(); });
            }
            const Vec3 a = v->ModelTransform().pos;
            w.Run(3.f, [&] { v->SetInput(VehicleInput()); watch(); });
            const Vec3 b = v->ModelTransform().pos;
            const float drift = std::hypot(b.x - a.x, b.y - a.y);
            char why[200] = "";
            const auto fault = [&](bool yes, const char* text) { if (yes) { std::strcat(why, " "); std::strcat(why, text); } };
            fault(!finite, "NOT-FINITE");
            if (!towed)
            {
                const float full = type == EVehicle::Excavator ? 7.f : 11.f;
                fault(way[0] < 0.6f * full, "no-way-forward");
                fault(way[1] < (type == EVehicle::Excavator ? 4.f : 5.f) && !bike, "no-way-back");
                fault(slip[0] > (bike ? 0.7f : 0.45f), "spins");
                fault(turned < (type == EVehicle::Compactor || type == EVehicle::ArticulatedTruck ? 20.f : 30.f), "does-not-turn");
            }
            fault(tilt > (bike ? 60.f : 25.f), "tips");
            fault(hop > (bike ? 3.f : 1.5f), "hops");
            fault(drift > (towed ? 0.25f : 0.15f), "slides-parked");
            fault(deep > 0.5f, "sinks");
            ++runs;
            if (why[0]) { ++bad; std::printf("%-9s %-5s %-7s %-6s forward %4.1f m slip %.2f, back %4.1f m slip %.2f, turned %3.0f, tilt %2.0f, hop %.1f, drift %.2f, deep %.2f:%s\n", kNames[k], grounds[g], soilNames[s], states[c], way[0], slip[0], way[1], slip[1], turned, tilt, hop, drift, deep, why); std::fflush(stdout); }
        }
    }
    std::printf("%d runs, %d with faults\n", runs, bad);
    return bad ? 1 : 0;
}