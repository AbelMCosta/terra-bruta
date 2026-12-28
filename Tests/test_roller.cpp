// The roller on ground that is already hard, straight and turning: it must never leave the soil looser than it found it.
// Also on the game's own map, where the driver first noticed a drop on the display.
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main

namespace
{
void Over(const char* name, IPhysics& p, ITerrain& t, const Vec3& at, float yaw, float steer, bool vibrates, float least)
{
    auto v = CreateVehicle(EVehicle::Compactor, p, at, yaw);
    for (int i = 0; i < 60; ++i) p.Tick(kFrame);
    struct Spot { float x, y, before; int soil; };
    std::vector<Spot> spots;
    Vec3 last(1e9f, 0.f, 0.f);
    for (int i = 0; i < 600; ++i)
    {
        VehicleInput in = Drive(Clamp((2.2f - v->Telemetry().speed) * 1.5f, 0.f, 1.f), steer);
        in.toolAction = vibrates;
        v->SetInput(in);
        const Transform m = v->ModelTransform();
        const Vec3 q = m.pos + m.rot.Rotate({4.2f, 0.f, 0.f}); // clear ground ahead of the drum
        if (steer == 0.f && i < 480 && std::hypot(q.x - last.x, q.y - last.y) > 0.5f)
        {
            const TerrainSample s = t.Sample(q.x, q.y);
            spots.push_back({q.x, q.y, s.compaction, int(s.soil)});
            last = q;
        }
        p.Tick(kFrame);
    }
    if (steer != 0.f) // the circle: what was there is known, look at everything under the machine's path
        for (float a = -4.f; a <= 4.f; a += 0.5f) for (float b = -4.f; b <= 4.f; b += 0.5f) { const Vec3 q = v->ModelTransform().pos + Vec3(a, b, 0.f); const TerrainSample s = t.Sample(q.x, q.y); spots.push_back({q.x, q.y, least, int(s.soil)}); }
    float before = 0.f, after = 0.f, worst = 1.f, drop = 0.f;
    for (const Spot& s : spots) { const float c = t.Sample(s.x, s.y).compaction; before += s.before; after += c; worst = std::min(worst, c); drop = std::max(drop, s.before - c); }
    const float n = float(std::max<size_t>(1, spots.size()));
    std::printf("  %-26s soil %d %-9s %-8s compaction %.2f -> %.2f, least %.2f, largest drop %.2f\n", name, spots.empty() ? -1 : spots[0].soil, vibrates ? "vibrating" : "still", steer == 0.f ? "straight" : "turning", before / n, after / n, worst, drop);
    if (vibrates) Check(after / n > before / n - (spots[0].soil == int(ESoil::Bedrock) || spots[0].soil == 5 ? 0.10f : 0.05f), "does not loosen what it rolls");
}
}

int main()
{
    for (bool vib : {true, false})
        for (float steer : {0.f, 0.8f})
        {
            World w(60.f, 60.f, 0.92f);
            Over("flat, hard", *w.p, *w.t, w.At(20.f, 30.f), 0.f, steer, vib, 0.92f);
        }
    TerrainConfig c;
    for (bool vib : {true, false})
    {
        auto t = CreateTerrain(c);
        auto p = CreatePhysics(*t);
        int k = 0;
        std::vector<MapPoi> pois;
        std::vector<MapScatter> scatter;
        GetMapLayout(c, *t, pois, scatter);
        for (const MapPoi& s : pois)
        {
            if (++k > 21) break;
            if (s.type == MapPoi::WetGround || s.type == MapPoi::Bog) continue; // waterlogged ground is churned, not packed
            const Vec3 at(s.pos.x, s.pos.y, t->HeightAt(s.pos.x, s.pos.y));
            char name[32];
            std::snprintf(name, sizeof(name), "map, place %d", int(s.type));
            Over(name, *p, *t, at, 0.4f, 0.f, vib, 0.f);
        }
    }
    std::printf("%d failed\n", gFailed);
    return gFailed ? 1 : 0;
}