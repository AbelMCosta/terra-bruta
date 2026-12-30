// Every tool at work in every soil: dig, lift, dump, push, tow a loaded trailer, roll.
//   test.exe <dig|scoop|push|tow|haul|roll> [grains] [up|down|side]   the last: on an 8 degree slope, as the machine faces it
#define _CRT_SECURE_NO_WARNINGS
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main
namespace
{
const ESoil kSoils[] = {ESoil::Topsoil, ESoil::Sand, ESoil::Clay, ESoil::Gravel, ESoil::Mud, ESoil::Rubble};
const char* kSoil[] = {"topsoil", "sand", "clay", "gravel", "mud", "rubble"};
const float kMoist[] = {0.05f, 0.3f, 0.75f, 1.f};
const char* kState[] = {"dry", "normal", "wet", "soaked"};
int gRuns = 0, gBad = 0;
float gUp = 0.f, gSide = 0.f; // slope along and across the machine
char gWhy[300];
void Fault(bool yes, const char* text) { if (yes) { std::strcat(gWhy, " "); std::strcat(gWhy, text); } }
void Row(const char* what, int s, int c, const char* numbers)
{
    ++gRuns; gBad += gWhy[0] != 0;
    std::printf("%-6s %-7s %-6s %s%s%s\n", what, kSoil[s], kState[c], numbers, gWhy[0] ? "  <<" : "", gWhy);
    std::fflush(stdout);
}
void Cover(World& w, float lx, float ly, int s, int c, float deep)
{
    const float base = w.At(1.f, 1.f).z;
    if (gUp != 0.f || gSide != 0.f) for (int y = 0; y < w.t->CellsY(); ++y) for (int x = 0; x < w.t->CellsX(); ++x) w.t->SetHeight(x, y, base + 0.25f * (gUp * x + gSide * y) + (gUp < 0.f ? -gUp * lx : 0.f));
    SoilLoad l; l.moisture = kMoist[c]; l.volume[int(kSoils[s])] = 4.f * deep;
    for (float x = 2.f; x < lx - 1.f; x += 2.f) for (float y = 2.f; y < ly - 1.f; y += 2.f) w.t->Deposit(w.At(x, y), 1.9f, l);
}
}
int main(int argc, char** argv)
{
    const char* only = argc > 1 ? argv[1] : "";
    bool grains = false;
    for (int i = 2; i < argc; ++i)
    {
        if (!std::strcmp(argv[i], "grains")) grains = true;
        if (!std::strcmp(argv[i], "up")) gUp = 0.14f;
        if (!std::strcmp(argv[i], "down")) gUp = -0.14f;
        if (!std::strcmp(argv[i], "side")) gSide = 0.14f;
    }
    const float lean = gUp != 0.f || gSide != 0.f ? 8.f : 0.f;
    const auto wanted = [&](const char* n) { return !only[0] || !std::strcmp(only, n); };
    char t[300];
    for (int s = 0; s < 6; ++s) for (int c = 0; c < 4; ++c)
    {
        if (wanted("dig"))
        {
            gWhy[0] = 0;
            World w(44.f, 40.f); Cover(w, 44.f, 40.f, s, c, 1.f); if (grains) EnableGrains(*w.t); w.Run(2.f);
            auto v = w.Make(EVehicle::Excavator, 18.f, 20.f); w.Run(1.f);
            const double before = w.t->TotalMass();
            const float ground = w.At(24.f, 20.f).z;
            float volume = 0.f, left = 0.f, tilt = 0.f;
            int tick = 0; const bool trace = std::getenv("DIG_TRACE") != nullptr;
            const auto seen = [&] { tilt = std::max(tilt, Tilt(*v)); if (trace && ++tick % 20 == 0) { const Transform tool = Compose(v->ModelTransform(), v->Parts().back().local); const auto q = v->Telemetry(); std::printf("   %4.1f s pitch %5.1f roll %5.1f tip %.2f ahead %.2f force %3.0f kN load %.2f\n", tick * kFrame, q.pitch * kDeg, q.roll * kDeg, tool.ToWorld({1.45f, 0.f, 0.f}).z - ground, tool.pos.x - v->ModelTransform().pos.x, q.bladeForce * 1e-3f, v->Load().Total()); } };
            for (int pass = 0; pass < 3; ++pass)
            {
                v->SetInput(Tool(0.f, -1.f, -1.f)); w.Run(2.4f, seen);
                w.Run(4.f, [&] { const Vec3 tip = Compose(v->ModelTransform(), v->Parts().back().local).ToWorld({1.45f, 0.f, 0.f}); v->SetInput(Tool(tip.z > ground - 0.3f * float(pass + 1) ? -1.f : 0.f)); seen(); });
                w.Run(3.5f, [&] { v->SetInput(Tool(v->Telemetry().bladeForce > 100000.f ? 0.6f : 0.f, 0.8f, 0.35f)); seen(); });
                v->SetInput(Tool(0.7f, 0.f, 1.f)); w.Run(3.2f, seen);
                v->SetInput(Tool(1.f)); w.Run(2.f, seen);
                volume += v->Load().Total();
                v->SetInput(Tool(0.f, 0.f, 0.f, 1.f)); w.Run(2.2f, seen);
                v->SetInput(Tool(0.f, -0.5f, -1.f)); w.Run(3.f, seen);
                left = std::max(left, v->Load().Total());
                v->SetInput(Tool(0.f, 0.f, 0.f, -1.f)); w.Run(2.2f, seen);
                v->SetInput(VehicleInput()); w.Run(0.5f, seen);
            }
            const double off = w.t->TotalMass() + v->Load().Mass() - before;
            std::snprintf(t, sizeof(t), "3 buckets %.2f m3, left inside %.3f, tilt %.0f, mass %+.0f kg", volume, left, tilt, off);
            Fault(volume < (c == 3 ? 0.9f : 1.6f), "fills-badly"); Fault(left > 0.12f, "does-not-empty"); Fault(tilt > 20.f + lean, "tips"); Fault(std::fabs(off) > 40.0, "loses-soil");
            Row("dig", s, c, t);
        }
        if (wanted("scoop"))
        {
            gWhy[0] = 0;
            World w(60.f, 32.f); Cover(w, 60.f, 32.f, s, c, 0.3f); w.Run(1.f);
            SoilLoad heap; heap.moisture = kMoist[c]; heap.volume[int(kSoils[s])] = 8.f;
            for (int i = 0; i < 8; ++i) { w.t->Deposit(w.At(34.f + 0.4f * (i % 4), 16.f + 1.2f * (i / 4 - 0.5f)), 2.f, heap); w.Run(0.2f); }
            if (grains) EnableGrains(*w.t);
            w.Run(1.f);
            auto v = w.Make(EVehicle::WheelLoader, 21.f, 16.f); w.Run(1.f);
            const double before = w.t->TotalMass();
            float tilt = 0.f, slip = 0.f; int n = 0; bool full = false;
            int tick = 0; const bool trace = std::getenv("DIG_TRACE") != nullptr;
            const auto seen = [&] { tilt = std::max(tilt, Tilt(*v)); if (trace && ++tick % 15 == 0) { const auto q = v->Telemetry(); std::printf("   %4.1f s x %.1f speed %.2f gear %d rpm %.0f slip %.2f back %.0f pitch %.1f load %.2f blade %.0f kN tail %.2f\n", tick * kFrame, v->ModelTransform().pos.x - w.At(0.f, 0.f).x, q.speed, q.gear, q.rpm, q.slip, static_cast<veh::Machine*>(v.get())->BackLoad() * 1e-3f, q.pitch * kDeg, v->Load().Total(), q.bladeForce * 1e-3f, v->ModelTransform().ToWorld({-3.f, 0.f, 0.f}).z - w.At(v->ModelTransform().ToWorld({-3.f, 0.f, 0.f}).x - w.At(0.f, 0.f).x, 16.f).z); } };
            v->SetInput(Tool(-1.f, -0.65f)); w.Run(0.9f, seen);
            v->SetInput(Tool(0.f, 0.f, 0.f, 0.f, 0.8f)); w.Run(5.f, [&] { seen();
                // Downhill he creeps, and stops once the bucket is full: at full throttle he drove over the heap.
                if (gUp < 0.f) { if (v->Load().Total() > 2.4f) full = true; v->SetInput(full ? Drive(0.f, 0.f, 1.f) : Drive(Clamp((2.f - v->Telemetry().speed) * 1.5f, 0.f, 0.8f), 0.f, v->Telemetry().speed > 2.5f ? 0.5f : 0.f)); }
                slip += v->Telemetry().slip; ++n; });
            v->SetInput(Tool(0.4f, 0.8f, 0.f, 0.f, gUp < 0.f ? 0.f : 0.6f)); w.Run(2.5f, seen);
            v->SetInput(Tool(0.8f, 0.f, 0.f, 0.f, -0.7f));
            const float x0 = v->ModelTransform().pos.x; w.Run(5.f, seen);
            const float back = x0 - v->ModelTransform().pos.x, load = v->Load().Total();
            v->SetInput(VehicleInput()); w.Run(1.f, seen);
            v->SetInput(Tool(0.f, -1.f)); w.Run(5.f, seen);
            const float left = v->Load().Total();
            const double off = w.t->TotalMass() + v->Load().Mass() - before;
            std::snprintf(t, sizeof(t), "bucket %.2f m3, slip %.2f, backs out %.1f m, left %.3f, tilt %.0f, mass %+.0f kg", load, slip / n, back, left, tilt, off);
            Fault(load < (s == 4 && (c > 1 || gUp > 0.f) ? (gUp > 0.f ? 0.6f : 0.8f) : 1.5f), "fills-badly"); Fault(back < 4.f, "stuck-in-heap"); Fault(left > 0.3f, "does-not-empty"); Fault(tilt > 20.f + lean, "tips"); Fault(std::fabs(off) > 40.0, "loses-soil");
            Row("scoop", s, c, t);
        }
        if (wanted("push"))
        {
            gWhy[0] = 0;
            World w(80.f, 26.f); Cover(w, 80.f, 26.f, s, c, 0.6f); if (grains) EnableGrains(*w.t); w.Run(2.f);
            float way[2], load = 0.f, tilt = 0.f, still = 0.f;
            for (int d = 0; d < 2; ++d)
            {
                auto v = w.Make(EVehicle::Dozer, d ? 66.f : 12.f, d ? 7.f : 18.f); w.Run(1.f);
                const float x0 = v->ModelTransform().pos.x; float time = 0.f;
                w.Run(14.f, [&] { v->SetInput(Tool(time < 1.2f ? -1.f : 0.f, 0.f, 0.f, 0.f, d ? -1.f : 1.f)); time += kFrame; tilt = std::max(tilt, Tilt(*v)); const auto q = v->Telemetry(); if (!d) { load = std::max(load, q.loadMass); still += time > 2.f && std::fabs(q.speed) < 0.15f ? kFrame : 0.f; } });
                way[d] = std::fabs(v->ModelTransform().pos.x - x0);
            }
            std::snprintf(t, sizeof(t), "forward %.1f m with %.1f t at most, standing %.1f s, reverse %.1f m, tilt %.0f", way[0], load * 1e-3f, still, way[1], tilt);
            Fault(way[0] < 9.f, "too-weak"); Fault(still > 2.f, "stands"); Fault(tilt > 20.f + lean, "tips");
            Row("push", s, c, t);
        }
        if (wanted("roll"))
        {
            gWhy[0] = 0;
            World w(60.f, 24.f); Cover(w, 60.f, 24.f, s, c, 0.3f); if (grains) EnableGrains(*w.t); w.Run(2.f);
            auto v = w.Make(EVehicle::Compactor, 14.f, 12.f); w.Run(1.f);
            const auto firm = [&](float& least, float& height) { float sum = 0.f; int n = 0; least = 1.f; height = 0.f; for (float X = 22.f; X <= 34.f; X += 0.5f) for (float Y = 11.4f; Y <= 12.6f; Y += 0.3f) { const Vec3 q = w.At(X, Y); const float d = w.t->Sample(q.x, q.y).compaction; sum += d; least = std::min(least, d); height += q.z; ++n; } height /= n; return sum / n; };
            float least, h0, h, tilt = 0.f, slip = 0.f, got[5]; int n = 0; bool there = true;
            got[0] = firm(least, h0);
            for (int pass = 1; pass <= 8; ++pass)
            {
                const float dir = pass & 1 ? 1.f : -1.f; float time = 0.f;
                const float goal = w.At(pass & 1 ? 42.f : 14.f, 12.f).x;
                while (time < 40.f && (goal - v->ModelTransform().pos.x) * dir > 0.f)
                {
                    // The driver keeps to the lane.
                    const Transform m = v->ModelTransform(); const Vec3 ahead = m.rot.Rotate({1.f, 0.f, 0.f});
                    const float off = m.pos.y - w.At(14.f, 12.f).y, yaw = std::atan2(ahead.y, ahead.x);
                    VehicleInput in = Drive(dir * Clamp((1.8f - dir * v->Telemetry().speed) * 1.5f, 0.f, 1.f), Clamp(dir * 2.5f * (Clamp(-0.2f * dir * off, -0.3f, 0.3f) - yaw), -1.f, 1.f)); in.toolAction = true;
                    v->SetInput(in); w.Run(kFrame); time += kFrame; tilt = std::max(tilt, Tilt(*v)); slip += v->Telemetry().slip; ++n;
                }
                there = there && time < 40.f;
                if (pass == 2 || pass == 4 || pass == 6 || pass == 8) got[pass / 2] = firm(least, h);
            }
            float rough = 0.f; int m = 0;
            for (float X = 22.f; X < 34.f; X += 0.5f) { rough = std::max(rough, std::fabs(w.At(X, 12.f).z - 0.5f * (w.At(X - 1.f, 12.f).z + w.At(X + 1.f, 12.f).z))); ++m; }
            const Vec3 end = v->ModelTransform().pos; const float astray = std::fabs(end.y - w.At(14.f, 12.f).y);
            std::snprintf(t, sizeof(t), "firm %.2f, after 2/4/6/8 passes %.2f %.2f %.2f %.2f (least %.2f), down %.2f m, waves %.2f m, astray %.1f m, slip %.2f, tilt %.0f", got[0], got[1], got[2], got[3], got[4], least, h0 - h, rough, astray, slip / n, tilt);
            Fault(!there, "stuck"); Fault(!(s == 4 && c == 3) && got[4] < std::min(0.85f, 0.9f * PackedCompaction(kSoils[s], kMoist[c], 4.e5f)), "does-not-pack"); Fault(rough > (lean > 0.f ? 0.12f : 0.08f), "leaves-waves"); Fault(astray > 1.5f, "slides-off"); Fault(tilt > 12.f + lean, "tips");
            Row("roll", s, c, t);
        }
        if (wanted("tow") || wanted("haul"))
        {
            // Loaded trailer behind the loader; or the full truck, which then tips.
            const bool tow = wanted("tow");
            gWhy[0] = 0;
            World w(100.f, 40.f); Cover(w, 100.f, 40.f, s, c, 0.4f); if (grains) EnableGrains(*w.t); w.Run(2.f);
            const float x0 = 20.f;
            auto cart = w.Make(tow ? EVehicle::Trailer : EVehicle::ArticulatedTruck, x0, 20.f);
            std::unique_ptr<IVehicle> tug; if (tow) tug = w.Make(EVehicle::WheelLoader, x0 + 6.8f, 20.f);
            IVehicle& front = tow ? *tug : *cart;
            w.Run(1.f);
            VehicleInput hook; hook.toolAction = true;
            if (tow) { tug->SetInput(hook); w.Run(0.1f); tug->SetInput(VehicleInput()); w.Run(0.2f); }
            const float want = tow ? 4.f : 12.f;
            SoilLoad l; l.moisture = kMoist[c]; l.volume[int(kSoils[s])] = want;
            static_cast<veh::Machine*>(cart.get())->Fill(l);
            w.Run(1.f);
            const float had = cart->Load().Total();
            float tilt = 0.f; const Vec3 a = front.ModelTransform().pos;
            const auto seen = [&] { tilt = std::max(tilt, Tilt(*cart)); };
            w.Run(14.f, [&] { front.SetInput(Drive(Clamp((3.f - front.Telemetry().speed) * 1.5f, 0.f, 0.8f), 0.f)); seen(); });
            const float way = Length(front.ModelTransform().pos - a);
            w.Run(6.f, [&] { front.SetInput(Drive(Clamp((2.5f - front.Telemetry().speed) * 1.5f, 0.f, 0.8f), 0.7f)); seen(); });
            const float gap = tow ? Length(tug->ModelTransform().ToWorld(tug->HitchLocal()) - cart->ModelTransform().ToWorld(cart->HitchLocal())) : 0.f;
            const float kept = cart->Load().Total();
            w.Run(3.f, [&] { front.SetInput(Drive(0.f, 0.f, 1.f)); seen(); });
            const float ride = tilt; tilt = 0.f;
            w.Run(12.f, [&] { front.SetInput(tow ? Tool(0.f, 0.f, 1.f) : Tool(1.f)); seen(); });
            w.Run(6.f, [&] { front.SetInput(tow ? Tool(0.f, 0.f, 1.f, 0.f, 0.35f) : Tool(1.f, 0.f, 0.f, 0.f, 0.35f)); seen(); });
            const float left = cart->Load().Total();
            std::snprintf(t, sizeof(t), "load %.1f m3, drove %.1f m, kept %.1f, tilt %.0f then %.0f tipping, hitch gap %.2f, left %.2f m3", had, way, kept, ride, tilt, gap, left);
            Fault(way < (gUp > 0.f ? 9.f : 15.f), "too-slow"); Fault(kept < (s == 4 && c == 3 && lean > 0.f ? 0.7f : 0.85f) * had, "spills"); /* liquid mud runs over the edge */ Fault(std::max(ride, tilt) > 20.f + lean, "tips-over"); Fault(gap > 0.1f, "hitch-lets-go"); Fault(left > (s == 2 || s == 4 ? 0.15f : 0.12f) * had, "does-not-empty");
            Row(tow ? "tow" : "haul", s, c, t);
        }
    }
    std::printf("%d runs, %d with faults\n", gRuns, gBad);
    return gBad ? 1 : 0;
}