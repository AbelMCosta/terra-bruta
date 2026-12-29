#include "Terrain/TerrainImpl.h"
#include <chrono>
#include <cstdio>
using namespace terra;
int main()
{
    TerrainConfig c; Terrain t(c); Grid& g = t.Data();
    const auto run = [&](const char* name, int steps, float dt)
    {
        const auto a = std::chrono::steady_clock::now();
        for (int k = 0; k < steps; ++k) t.Step(dt);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count() / steps;
        double w = 0; int wet = 0, touched = 0; float deep = 0; for (size_t i = 0; i < g.water.size(); ++i) { w += g.water[i]; wet += g.water[i] > 0.f; deep = std::max(deep, g.water[i]); touched += g.touched[i]; }
        std::printf("%-12s %.2f ms a step, %d blocks awake, %.0f m3 in %d cells, deepest %.2f, touched %d, queue %zu\n", name, ms, t.AwakeWaterBlocks(), w / 16, wet, deep, touched, t.QueuedCells());
        std::fflush(stdout);
    };
    for (int y = 1000; y < 1030; ++y) for (int x = 900; x < 1000; ++x) t.SetHeight(x, y, t.Data().h[size_t(y) * g.nx + x] - 1.f); // a trench of 25 m
    run("idle", 100, 0.1f); t.SetRain(40.f);
    run("rain 30 s", 300, 0.1f); run("rain 60 s", 300, 0.1f); run("rain 120 s", 600, 0.1f);
    t.SetRain(0.f);
    for (int k = 0; k < 6; ++k) run("after 60 s", 600, 0.1f);
    return 0;
}