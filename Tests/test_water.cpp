// An earth dam with water behind it, cut open as an excavator would: the water must run through, level out
// and take the soil along. The goal is the reference in docs/LISTA_DO_TESTE.md, "Água e terra molhada".
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test water
#include "Terrain/TerrainImpl.h"
#define main VehicleTests
#include "test_vehicle.cpp"
#undef main
#include <chrono>

namespace
{
struct Case { const char* name; ESoil soil; float comp; bool cut; float finalDepth[2] = {}, bottom = 0.f, width = 0.f, massError = 0.f, waterError = 0.f, ms = 0.f, fan = 0.f, top = 0.f; };

void Raise(Grid& g, int i, float up, ESoil soil, float comp)
{
    Column& c = g.col[i];
    c = Column();
    c.rock = -3.f;
    c.bank[0] = 3.f + up;
    c.bankSoil[0] = uint8_t(soil);
    g.comp[i] = comp;
    g.moisture[i] = 0.3f;
    g.grass[i] = 0;
    g.water[i] = 0.f;
    g.h[i] = ColumnHeight(c, comp);
}

void Run(Case& k)
{
    World w(40.f, 24.f);
    Terrain& t = *static_cast<Terrain*>(w.t.get());
    Grid& g = t.Data();
    const auto X = [&](int i) { return (i % g.nx) * g.cell; };
    const auto Y = [&](int i) { return (i / g.nx) * g.cell; };
    const int n = g.nx * g.ny;
    const float lx = (g.nx - 1) * g.cell, ly = (g.ny - 1) * g.cell, mid = 0.5f * ly;
    for (int i = 0; i < n; ++i)
    {
        const float edge = std::min(std::min(X(i), lx - X(i)), std::min(Y(i), ly - Y(i)));
        float up = Clamp((2.f - edge) * 1.f, 0.f, 2.f);                      // a rim that keeps all in
        up = std::max(up, Clamp((3.4f - std::fabs(X(i) - 16.f)) * 0.6f, 0.f, 1.5f)); // the dam, 1.8 m wide at the top
        Raise(g, i, up, k.soil, k.comp);
    }
    for (int i = 0; i < n; ++i) if (X(i) < 16.f && g.h[i] < 1.2f) g.water[i] = 1.2f - g.h[i];
    for (int i = 0; i < n; ++i) t.Refresh(i);
    const auto run = [&](float s) { for (int i = 0; i < int(s * 60.f); ++i) t.Step(1.f / 60.f); };
    run(3.f);
    if (k.cut)
        for (int i = 0; i < n; ++i)
            if (std::fabs(Y(i) - mid) < 0.6f && std::fabs(X(i) - 16.f) < 3.5f && g.h[i] > 0.7f) t.SetHeight(i % g.nx, i / g.nx, 0.7f);
    const double m0 = t.TotalMass();
    const auto water = [&] { double v = 0.0; for (int i = 0; i < n; ++i) v += g.water[i] + g.moisture[i] * kSoilStorage; return v * g.cell * g.cell; };
    const double w0 = water() + t.WaterLost();
    std::printf("%-22s", k.name);
    const auto look = [&](float at)
    {
        float low = 9.f, wide = 0.f, up = 0.f, down = 0.f, fast = 0.f;
        int nu = 0, nd = 0;
        for (int i = 0; i < n; ++i)
        {
            const float x = X(i), y = Y(i);
            if (std::fabs(x - 16.f) < 0.5f * g.cell) { low = std::min(low, g.h[i]); wide += g.h[i] < 1.f ? g.cell : 0.f; }
            if (x > 4.f && x < 10.f && y > 4.f && y < ly - 4.f) { up += g.h[i] + g.water[i]; ++nu; }
            if (x > 30.f && x < 36.f && y > 4.f && y < ly - 4.f) { down += g.h[i] + g.water[i]; ++nd; }
            const TerrainVertex q = [&] { TerrainVertex v; t.ReadPatch(i % g.nx, i / g.nx, 1, 1, 1, &v); return v; }();
            if (x > 14.f && x < 24.f && q.water > 0.02f) fast = std::max(fast, std::hypot(float(q.flowX), float(q.flowY)));
        }
        std::printf(" | %3.0f s %.2f/%.2f m, cut %.2f m deep, %.1f wide, %.1f", at, up / nu, down / nd, 1.5f - low, wide, fast);
        k.finalDepth[0] = up / nu; k.finalDepth[1] = down / nd; k.bottom = low; k.width = wide;
    };
    look(0.f);
    const auto c0 = std::chrono::steady_clock::now();
    run(5.f);
    k.ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - c0).count() / 300.f;
    look(5.f); run(15.f); look(20.f); run(40.f); look(60.f);
    for (int i = 0; i < n; ++i)
    {
        if (X(i) > 20.f && X(i) < 30.f && std::fabs(Y(i) - mid) < 6.f) k.fan = std::max(k.fan, LooseSum(g.col[i]));
        if (X(i) > 3.f && X(i) < lx - 3.f && Y(i) > 3.f && Y(i) < ly - 3.f) k.top = std::max(k.top, g.h[i]);
    }
    k.massError = float(t.TotalMass() - m0);
    k.waterError = float(water() + t.WaterLost() - w0);
    std::printf("\n    fan %.2f m, highest %.2f m, %.2f ms a frame, mass error %.2f of %.0f kg, water error %.4f m3\n", k.fan, k.top, k.ms, k.massError, m0, k.waterError);
}
}

int main()
{
    Case all[] = {{"sand", ESoil::Sand, 0.5f, true}, {"topsoil", ESoil::Topsoil, 0.5f, true}, {"clay, firm", ESoil::Clay, 0.9f, true}, {"gravel", ESoil::Gravel, 0.6f, true}, {"topsoil, not cut", ESoil::Topsoil, 0.5f, false}};
    for (Case& k : all) Run(k);
    for (Case& k : all)
    {
        std::printf("%s\n", k.name);
        Check(std::fabs(k.massError) < 5.f, "no soil is made or lost");
        Check(std::fabs(k.waterError) < 0.05f, "no water is made or lost");
        Check(k.top < 1.6f, "nothing piles up higher than the dam");
        if (!k.cut) { Check(k.bottom > 1.45f && k.finalDepth[1] < 0.02f, "a whole dam holds"); continue; }
        Check(k.finalDepth[1] > 0.1f, "the low side floods");
    }
    Check(all[0].bottom < 0.4f && all[0].width > 2.5f, "sand: the stream digs the cut deeper and wider");
    Check(all[1].bottom < 0.6f, "topsoil: the stream digs the cut deeper");
    Check(all[0].width > all[2].width, "firm clay holds better than sand");
    Check(all[0].fan > 0.03f, "the soil comes to rest below the dam");
    std::printf("%d failed\n", gFailed);
    return gFailed ? 1 : 0;
}