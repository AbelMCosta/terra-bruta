// Loosened soil as colliding grains. The height field stays the truth for soil at rest: tools turn it
// into grains, grains that came to rest turn back into it, and every kilogram is always in exactly one
// of the two. The solver runs in its own threads between Begin and Finish.
#pragma once

#include "ITerrain.h"

#include <functional>

namespace terra
{
// One solid part of a tool (blade plate, bucket floor, side, bed): a box that moved during the step.
struct GrainTool
{
    Vec3 half;            // m, half extents
    Transform prev, curr; // at the start and the end of the step
    Vec3 inner;           // local unit axis towards the side that carries soil, (0,0,0) = none
    bool cuts = false;    // loosens the ground it moves through
};
struct Grain
{
    Vec3 pos, vel;
    float radius;         // m
    float moisture;
    float rest;           // s without moving
    uint32_t id;          // for life
    ESoil soil;
};
struct GrainStats
{
    int active = 0, asleep = 0, pairs = 0, spawned = 0, merged = 0;
    float solveMs = 0.f;  // wall time of the last solve, in the background
    float gameMs = 0.f;   // time of the last Begin on the calling thread, without waiting
    float waitMs = 0.f;   // time the caller waited for the solve
};

class GrainField
{
public:
    virtual ~GrainField() = default;
    // Exchanges soil with the terrain, then solves dt in the background. Between Begin and Finish the
    // terrain may be used freely; the grains may not be read.
    virtual void Begin(float dt, const GrainTool* tools, int count) = 0;
    virtual void Finish() = 0;
    void Step(float dt, const GrainTool* tools = nullptr, int count = 0) { Begin(dt, tools, count); Finish(); }

    virtual const std::vector<Grain>& Grains() const = 0;
    virtual const std::vector<Vec3>& ToolForces() const = 0; // N, mean over the last step, on each tool
    virtual const GrainStats& Stats() const = 0;
    virtual double Mass() const = 0;                         // kg held as grains
    // Loose soil (m3) appears as grains inside a ball: dumping, tests.
    virtual void Pour(const Vec3& pos, float radius, const Vec3& vel, const SoilLoad& load) = 0;
    // Everything back into the terrain, where it lies: to switch the grains off. Saving does not need it.
    virtual void MergeAll() = 0;
    virtual int Capacity() const = 0;
    // Runs in the background after every Begin, once the grains are solved: the one place outside
    // Finish..Begin where Grains() may be read. Finish waits for it. For preparing what is drawn.
    virtual void AfterSolve(std::function<void()> work) = 0;
};
// Only for terrains made by CreateTerrain, which must outlive the field. threads = 0: by processor.
// capacity = 0: what the solver threads were measured to solve in 3 ms with every grain awake,
// 15000 with 10 threads, 8100 with 4, 2400 with 1. Above half of it new grains get bigger, up to 1.45x.
TERRACORE_API std::unique_ptr<GrainField> CreateGrainField(ITerrain& terrain, int capacity = 0, int threads = 0);
} // namespace terra
