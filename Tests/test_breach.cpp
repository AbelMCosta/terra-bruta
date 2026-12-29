// One breach over time, with a bigger lake than test_water: a table to look at, nothing is checked but the balance.
#include "Terrain/TerrainImpl.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
using namespace terra;
int main(int argc, char** argv)
{
    const ESoil soils[] = {ESoil::Sand, ESoil::Topsoil, ESoil::Clay, ESoil::Topsoil};
    const float firm[] = {0.5f, 0.5f, 0.9f, 0.2f};
    const char* names[] = {"sand", "topsoil", "clay, rolled", "topsoil, loose"};
    for (int k = 0; k < 4; ++k)
    {
        if (argc > 1 && std::atoi(argv[1]) != k) continue;
        TerrainConfig c; c.cellsX = 385; c.cellsY = 161; c.flat = true;
        auto w = CreateTerrain(c);
        Terrain& t = *static_cast<Terrain*>(w.get());
        Grid& g = t.Data();
        const int n = g.nx * g.ny;
        const float lx = (g.nx - 1) * g.cell, ly = (g.ny - 1) * g.cell, mid = 0.5f * ly, dam = 56.f;
        const auto X = [&](int i) { return (i % g.nx) * g.cell; };
        const auto Y = [&](int i) { return (i / g.nx) * g.cell; };
        for (int i = 0; i < n; ++i)
        {
            const float edge = std::min(X(i) < dam ? std::min(X(i), std::min(Y(i), ly - Y(i))) : std::min(Y(i), ly - Y(i)), lx);
            float up = Clamp(2.f - edge, 0.f, 2.f);
            up = std::max(up, Clamp((3.4f - std::fabs(X(i) - dam)) * 0.6f, 0.f, 1.5f));
            if (X(i) > dam) up += 0.8f - 0.02f * (X(i) - dam); else up += 0.8f; // falls away below the dam
            Column& q = g.col[i]; q = Column(); q.rock = -3.f; q.bank[0] = 3.f + up; q.bankSoil[0] = uint8_t(soils[k]);
            g.comp[i] = firm[k]; g.moisture[i] = 0.3f; g.grass[i] = 0; g.water[i] = 0.f; g.h[i] = ColumnHeight(q, firm[k]);
        }
        for (int i = 0; i < n; ++i) if (X(i) < dam && g.h[i] < 2.f) g.water[i] = 2.f - g.h[i];
        for (int i = 0; i < n; ++i) t.Refresh(i);
        for (int i = 0; i < n; ++i) if (std::fabs(Y(i) - mid) < 0.6f && std::fabs(X(i) - dam) < 3.5f && g.h[i] > 1.75f) t.SetHeight(i % g.nx, i / g.nx, 1.75f);
        const double m0 = t.TotalMass();
        std::printf("%s\n  time   lake  notch: depth  width top/water  water  speed   flow m3/s  silt kg/m3  slabs  ms/frame mean worst\n", names[k]);
        const auto level = [&] { double s = 0; int m = 0; for (int i = 0; i < n; ++i) if (X(i) > 5.f && X(i) < 40.f && std::fabs(Y(i) - mid) < 12.f) { s += g.h[i] + g.water[i]; ++m; } return s / m; };
        double before = 0.0, spent = 0.0, worst = 0.0, sum = 0.0; int frames = 0, slides = 0;
        std::vector<SoilEvent> ev;
        const auto volume = [&] { double s = 0; for (int i = 0; i < n; ++i) if (X(i) < dam) s += g.water[i]; return s * g.cell * g.cell; };
        before = volume();
        std::vector<TerrainVertex> row(size_t(g.ny));
        for (int s = 0; s <= 300; ++s)
        {
            if (s == 0 || s == 5 || s == 10 || s == 20 || s == 30 || s == 45 || s == 60 || s == 90 || s == 120 || s == 180 || s == 240 || s == 300)
            {
                const int xi = int(dam / g.cell);
                t.ReadPatch(xi, 0, 1, g.ny, 1, row.data());
                float low = 9.f, top = 0.f, wet = 0.f, deep = 0.f, fast = 0.f, silt = 0.f;
                for (const TerrainVertex& q : row)
                {
                    low = std::min(low, q.height); top += q.height < 2.2f ? g.cell : 0.f; wet += q.water > 0.02f ? g.cell : 0.f;
                    if (q.water > 0.02f) { deep = std::max(deep, q.water); fast = std::max(fast, std::hypot(q.flowX, q.flowY)); silt = std::max(silt, 100.f * (q.silt / 255.f) * (q.silt / 255.f)); }
                }
                const double v = volume(); static int last = 0; if (s == 0) last = 0;
                const double flow = s > last ? (before - v) / (s - last) : 0.0; before = v; last = s;
                std::printf("  %3d s  %.2f   %.2f m       %.2f / %.2f m     %.2f m  %.1f    %6.2f      %6.1f     %4d    %.2f %.2f\n", s, level(), 2.3f - low, top, wet, deep, fast, flow, silt, slides, frames ? sum / frames : 0.0, worst);
                sum = worst = 0.0; frames = 0; slides = 0;
            }
            for (int f = 0; f < 60; ++f)
            {
                const auto a = std::chrono::steady_clock::now();
                t.Step(1.f / 60.f);
                spent = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
                sum += spent; worst = std::max(worst, spent); ++frames;
                t.TakeEvents(ev); for (const SoilEvent& e : ev) slides += e.kind == SoilEvent::Slide && e.volume > 0.004f;
            }
        }
        std::printf("  mass error %.2f kg\n", t.TotalMass() - m0);
    }
    return 0;
}