// A machine stuck in a bog that keeps spinning forwards and backwards: the mud must not grow into pyramids.
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main
int main(int argc, char** argv)
{
    const EVehicle kinds[] = {EVehicle::Dozer, EVehicle::WheelLoader, EVehicle::Compactor, EVehicle::ArticulatedTruck, EVehicle::Excavator};
    const char* names[] = {"dozer", "loader", "roller", "truck", "excavator"};
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;
    const float seconds = argc > 2 ? float(std::atof(argv[2])) : 120.f;
    int failed = 0;
    for (int k = 0; k < 5; ++k)
    {
        if (only >= 0 && k != only) continue;
        for (int wet = 0; wet < 2; ++wet)
        {
            World w(60.f, 40.f);
            SoilLoad l;
            l.moisture = 1.f;
            l.volume[int(ESoil::Mud)] = 5.f; // more than a metre
            for (float x = 12.f; x < 50.f; x += 2.f) for (float y = 6.f; y < 36.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
            w.Run(3.f);
            if (wet) { for (float x = 16.f; x < 46.f; x += 4.f) for (float y = 10.f; y < 32.f; y += 4.f) w.t->AddWater(w.At(x, y), 2.5f, 4.f); w.Run(5.f); }
            auto v = w.Make(kinds[k], 30.f, 20.f);
            w.Run(1.f);
            const auto top = [&](float& steep, Vec3& where) {
                float high = -1e9f; steep = 0.f;
                for (float x = 15.f; x < 47.f; x += 0.25f) for (float y = 9.f; y < 33.f; y += 0.25f)
                {
                    const Vec3 p = w.At(x, y), q = w.At(x + 0.25f, y), r = w.At(x, y + 0.25f), at2 = v->ModelTransform().pos;
                    if (kinds[k] == EVehicle::Dozer && std::hypot(p.x - at2.x, p.y - at2.y) < 4.5f) continue; // soil against the steel of the blade
                    if (p.z > high) { high = p.z; where = Vec3(x, y, p.z); }
                    steep = std::max(steep, std::max(std::fabs(p.z - q.z), std::fabs(p.z - r.z)));
                }
                return high;
            };
            float steep = 0.f; Vec3 at;
            const float before = top(steep, at);
            std::printf("%s %s: surface %.2f\n", names[k], wet ? "under water" : "wet mud", before);
            float worst = 0.f, sharp = 0.f;
            for (int s = 0; s < int(seconds / 5.f); ++s)
            {
                const float dir = (s / 1) & 1 ? -1.f : 1.f;
                w.Run(5.f, [&] { VehicleInput in = Drive(dir); in.steer = (s % 6) == 5 ? 0.6f : 0.f; v->SetInput(in); });
                const float high = top(steep, at);
                if (steep > 0.35f)
                    for (float x = 15.f; x < 47.f; x += 0.25f) for (float y = 9.f; y < 33.f; y += 0.25f)
                    {
                        const Vec3 p = w.At(x, y), q = w.At(x + 0.25f, y), r = w.At(x, y + 0.25f);
                        const float d = std::max(std::fabs(p.z - q.z), std::fabs(p.z - r.z));
                        if (d > 0.8f * steep) { const Vec3 at2 = v->ModelTransform().pos; std::printf("   %3d s: step %.2f at %.1f %.1f, heights %.2f %.2f %.2f, machine %.1f %.1f\n", (s + 1) * 5, d, x, y, p.z - before, q.z - before, r.z - before, at2.x - w.At(0.f, 0.f).x, at2.y - w.At(0.f, 0.f).y); }
                    }
                worst = std::max(worst, high - before); sharp = std::max(sharp, steep);
                const Vec3 p = v->ModelTransform().pos;
                if (s % 4 == 3) std::printf("   %3d s: highest %+.2f at %.1f %.1f, steepest step %.2f in 0.25 m, machine %.1f %.1f %.2f slip %.2f\n", (s + 1) * 5, high - before, at.x, at.y, steep, p.x - w.At(0.f, 0.f).x, p.y - w.At(0.f, 0.f).y, p.z - before, v->Telemetry().slip);
            }
            const bool ok = worst < 0.6f && sharp < 0.35f;
            std::printf("  %s highest heap %.2f m, steepest step %.2f m\n", ok ? "ok  " : "FAIL", worst, sharp);
            failed += !ok;
            std::fflush(stdout);
        }
    }
    std::printf("%d failed\n", failed);
    return failed ? 1 : 0;
}