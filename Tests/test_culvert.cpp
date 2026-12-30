// A lake cut in two by an earth fill: without a pipe one side rises and the other falls, with it they stay together.
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test culvert -Dirs Terrain
#include "Terrain/Culvert.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace terra;

namespace
{
int gFailed = 0;
void Check(bool ok, const char* what)
{
    std::printf("    %s %s\n", ok ? "ok  " : "FAIL", what);
    gFailed += !ok;
}

struct Lake
{
    std::unique_ptr<ITerrain> t;
    Vec3 o;
    float floor = 0.f;
    static constexpr float kX = 48.f, kY = 24.f;

    Lake()
    {
        TerrainConfig c;
        c.cellsX = int(kX * 4.f) + 1;
        c.cellsY = int(kY * 4.f) + 1;
        c.flat = true;
        c.flatCompaction = 0.9f;
        t = CreateTerrain(c);
        o = t->Origin();
        floor = t->HeightAt(o.x + 24.f, o.y + 12.f);
        for (int y = 0; y < c.cellsY; ++y)
            for (int x = 0; x < c.cellsX; ++x)
            {
                const float px = 0.25f * x, py = 0.25f * y;
                if (px < 3.f || py < 3.f || px > kX - 3.f || py > kY - 3.f) t->SetHeight(x, y, floor + 3.f); // banks
                else if (std::fabs(px - 24.f) < 4.f) t->SetHeight(x, y, floor + 2.2f);                       // the fill
            }
    }
    float Level(float x) const
    {
        float z = 0.f;
        for (float y = 5.f; y <= 19.f; y += 2.f) { const TerrainSample s = t->Sample(o.x + x, o.y + y); z += (s.height + s.waterDepth - floor) / 8.f; }
        return z;
    }
    double Water() const
    {
        double v = 0.0;
        for (int y = 0; y < t->CellsY(); ++y)
            for (int x = 0; x < t->CellsX(); ++x) v += t->Sample(o.x + 0.25f * x, o.y + 0.25f * y).waterDepth * 0.0625;
        return v;
    }
    void Fill(float x, float depth) // one side of the lake
    {
        for (float py = 5.f; py < 20.f; py += 2.f) for (float px = x - 6.f; px <= x + 6.f; px += 2.f) t->AddWater({o.x + px, o.y + py, floor}, 1.4f, depth * 15.f * 18.f / 56.f);
    }
};

float Run(Lake& l, const Culvert* pipe, float seconds, float inflow = 0.f)
{
    float moved = 0.f;
    for (int i = 0; i < int(seconds * 60.f); ++i)
    {
        l.t->Step(1.f / 60.f);
        if (i % 15 != 0) continue;
        if (inflow > 0.f) l.t->AddWater({l.o.x + 8.f, l.o.y + 12.f, l.floor}, 2.f, inflow * 0.25f);
        if (pipe) moved += RunCulvert(*l.t, *pipe, 0.25f).volume;
    }
    return moved;
}
}

int main()
{
    const auto pipeIn = [](const Lake& l) { return Culvert{{l.o.x + 18.5f, l.o.y + 12.f, l.floor}, {l.o.x + 29.5f, l.o.y + 12.f, l.floor}, 1.2f}; };
    {
        std::printf("  a stream runs into one half, 0.5 m3/s\n");
        Lake shut, open;
        for (Lake* l : {&shut, &open}) { l->Fill(12.f, 1.f); l->Fill(36.f, 1.f); Run(*l, nullptr, 20.f); }
        const Culvert p = pipeIn(open);
        Run(shut, nullptr, 240.f, 0.5f);
        Run(open, &p, 240.f, 0.5f);
        std::printf("    after 4 min, no pipe: %.2f and %.2f m; with the pipe: %.2f and %.2f m; fill 2.20 m\n", shut.Level(12.f), shut.Level(36.f), open.Level(12.f), open.Level(36.f));
        Check(shut.Level(12.f) - shut.Level(36.f) > 0.3f, "without a pipe the fill dams the lake");
        Check(std::fabs(open.Level(12.f) - open.Level(36.f)) < 0.15f, "with the pipe both sides stay together");
        Check(open.Level(12.f) < shut.Level(12.f) - 0.1f, "with the pipe the full side stays lower");
    }
    {
        std::printf("  one full and one empty half\n");
        Lake l;
        l.Fill(12.f, 1.6f);
        Run(l, nullptr, 20.f);
        const Culvert p = pipeIn(l);
        const double before = l.Water();
        const CulvertFlow one = RunCulvert(*l.t, p, 0.25f);
        const double after = l.Water();
        std::printf("    first quarter second: %.3f m3 through, water %.3f -> %.3f m3\n", one.volume, before, after);
        Check(one.volume > 0.05f && std::fabs(after - before) < 0.002, "what goes in comes out");
        const float moved = Run(l, &p, 180.f);
        std::printf("    after 3 min: %.0f m3 through, %.2f and %.2f m\n", moved, l.Level(12.f), l.Level(36.f));
        Check(std::fabs(l.Level(12.f) - l.Level(36.f)) < 0.08f, "the halves end level");
        const float still = std::fabs(Run(l, &p, 20.f));
        std::printf("    then in 20 s: %.2f m3\n", still);
        Check(still < 1.5f, "and stay calm");
    }
    {
        std::printf("  a mouth buried under earth\n");
        Lake l;
        l.Fill(12.f, 1.6f);
        Run(l, nullptr, 10.f);
        const Culvert p = pipeIn(l);
        for (int y = 40; y <= 56; ++y) for (int x = 118; x <= 128; ++x) l.t->SetHeight(x, y, l.floor + 1.8f);
        const CulvertFlow f = RunCulvert(*l.t, p, 0.25f);
        std::printf("    open %.2f and %.2f, %.3f m3\n", f.openA, f.openB, f.volume);
        Check(f.volume == 0.f && f.openB < 0.05f && f.openA > 0.8f, "nothing passes and it says which end");
    }
    std::printf("%d failed\n", gFailed);
    return gFailed ? 1 : 0;
}
