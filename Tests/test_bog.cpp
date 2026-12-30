// The roller on wet ground: how deep it sinks, whether it gets away again and how hard the lane becomes.
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main
int main(int argc, char** argv)
{
    const ESoil soils[] = {ESoil::Topsoil, ESoil::Clay, ESoil::Sand, ESoil::Mud};
    const char* names[] = {"topsoil", "clay", "sand", "mud"};
    int failed = 0;
    const int only = argc > 1 ? std::atoi(argv[1]) : -1;
    for (int k = 0; k < 4; ++k)
    {
        if (only >= 0 && k != only) continue;
        for (float moist : {0.9f, 1.f})
        {
            World w(60.f, 24.f);
            SoilLoad l;
            l.moisture = moist;
            l.volume[int(soils[k])] = 2.f; // half a metre
            for (float x = 14.f; x < 56.f; x += 2.f) for (float y = 2.f; y < 22.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
            w.Run(2.f);
            const float top = w.At(30.f, 12.f).z, m0 = w.t->Sample(w.At(30.f, 12.f).x, w.At(30.f, 12.f).y).moisture;
            auto v = w.Make(EVehicle::Compactor, 8.f, 12.f);
            w.Run(0.5f);
            float stuck = 0.f, far = 0.f, slip = 0.f;
            const float x0 = w.At(0.f, 12.f).x;
            std::printf("%-8s moist %.2f:", names[k], m0);
            float dir = 1.f, t = 0.f;
            int pass = 0;
            for (float time = 0.f; time < 150.f && pass < 3; time += 0.1f)
            {
                w.Run(0.1f, [&] { VehicleInput in = Drive(dir * Clamp((1.8f - std::fabs(v->Telemetry().speed)) * 1.5f, 0.f, 1.f)); in.toolAction = true; v->SetInput(in); });
                const float x = v->ModelTransform().pos.x - x0;
                far = std::max(far, x); t += 0.1f;
                if (t > 3.f && std::fabs(v->Telemetry().speed) < 0.15f) stuck += 0.1f;
                slip = std::max(slip, v->Telemetry().slip);
                if ((dir > 0.f && x > 48.f) || (dir < 0.f && x < 9.f) || t > 40.f)
                {
                    float c = 0.f, h = 0.f, a = 1.f;
                    for (int i = 0; i < 30; ++i) for (int j = -2; j <= 2; ++j) { const Vec3 q = w.At(18.f + 0.8f * i, 12.f + 0.35f * j); const float e = w.t->Sample(q.x, q.y).compaction; c += e / 150.f; a = std::min(a, e); h += q.z / 150.f; }
                    std::printf(" | %d: %.0fs comp %.2f (least %.2f) sunk %.2f", ++pass, t, c, a, top - h);
                    dir = -dir; t = 0.f;
                }
            }
            std::printf(" || far %.0f m, standing %.0f s, slip %.2f\n", far, stuck, slip);
            const bool ok = far > 45.f && stuck < 3.f;
            std::printf("    %s gets through and is never trapped\n", ok ? "ok  " : "FAIL");
            failed += !ok;
            std::fflush(stdout);
        }
    }
    std::printf("%d failed\n", failed);
    return failed ? 1 : 0;
}