#include "GrainSim.h"

namespace terra
{
void Grid::Allocate(const TerrainConfig& cfg)
{
    nx = std::max(cfg.cellsX, 3);
    ny = std::max(cfg.cellsY, 3);
    cell = cfg.cellSize;
    origin = Vec3(-0.5f * float(nx - 1) * cell, -0.5f * float(ny - 1) * cell, 0.f);
    const size_t n = size_t(nx) * size_t(ny);
    col.assign(n, Column());
    h.assign(n, 0.f);
    water.assign(n, 0.f);
    moisture.assign(n, 0.f);
    comp.assign(n, 0.f);
    grass.assign(n, 0);
    ground.assign(n, 0);
    stony.assign(n, 0);
    touched.assign(n, 0);
    dir.assign(n, 0);
    film.assign(n, 0);
    springs.clear();
}

std::unique_ptr<ITerrain> CreateTerrain(const TerrainConfig& cfg) { return std::make_unique<Terrain>(cfg); }

Terrain::Terrain(const TerrainConfig& c) : cfg((RefreshSoils(), c))
{
    g.Allocate(cfg);
    GenerateGrid(cfg, g, pool);
    ResetRuntime();
}

void Terrain::ResetRuntime()
{
    const size_t n = g.h.size();
    qx.assign(n, 0.f);
    qy.assign(n + size_t(g.nx), 0.f);
    limit.assign(n, 1.f);
    dw.assign(n, 0.f);
    for (auto& s : silt) s.reset();
    queued.assign(n, 0);
    blocked.assign(n, 0);
    queue.clear();
    working.clear();
    blockedCells.clear();
    clods.clear();
    motion.clear();
    events.clear();
    clodHead.clear();
    usedTiles.clear();
    slabs.clear();
    for (auto& row : pockets) for (Pocket& p : row) p = Pocket();
    bx = (g.nx + kBlock - 1) / kBlock;
    by = (g.ny + kBlock - 1) / kBlock;
    chunksX = (g.nx - 1 + kBlock - 1) / kBlock;
    chunksY = (g.ny - 1 + kBlock - 1) / kBlock;
    blocks.assign(size_t(bx) * size_t(by), Block());
    siltIn.assign(blocks.size(), 0);
    for (int b = 0; b < bx * by; ++b)
    {
        Block& bl = blocks[b];
        bl.lastHydro = time;
        bl.maxH = -1e9f;
        const int X0 = (b % bx) * kBlock, Y0 = (b / bx) * kBlock;
        for (int y = Y0; y < std::min(Y0 + kBlock, g.ny); ++y)
            for (int x = X0; x < std::min(X0 + kBlock, g.nx); ++x)
            {
                const int i = y * g.nx + x;
                bl.maxH = std::max(bl.maxH, g.h[i]);
                if (g.water[i] > 0.0015f) bl.awake = 1;
                bl.soft |= g.touched[i];
            }
    }
    dirtyFlag.assign(size_t(chunksX) * size_t(chunksY), 1);
    lookVersion.resize(dirtyFlag.size(), 0);
    soilVersion.resize(dirtyFlag.size(), 0); // keeps counting through Load
    for (uint32_t& v : soilVersion) ++v;
    waterDebt = 0.f;
    calmWater = false;
    deepest = 10.f;
    dirtyList.clear();
    for (int i = 0; i < chunksX * chunksY; ++i) dirtyList.push_back(i);
    hydroCursor = waterCursor = 0;
}

float Terrain::RoomUnder(int i) const
{
    const float under = grains ? grains->Under(g.origin.x + (i % g.nx) * g.cell, g.origin.y + (i / g.nx) * g.cell) : 1e9f;
    return under > 1e8f ? 1e9f : under - g.h[i];
}

int Terrain::CellAt(float x, float y) const
{
    const int cx = static_cast<int>(Clamp((x - g.origin.x) / g.cell + 0.5f, 0.f, float(g.nx - 1)));
    const int cy = static_cast<int>(Clamp((y - g.origin.y) / g.cell + 0.5f, 0.f, float(g.ny - 1)));
    return cy * g.nx + cx;
}

float Terrain::HeightAt(float x, float y) const
{
    const float fx = Clamp((x - g.origin.x) / g.cell, 0.f, float(g.nx - 1));
    const float fy = Clamp((y - g.origin.y) / g.cell, 0.f, float(g.ny - 1));
    const int ix = std::min(static_cast<int>(fx), g.nx - 2), iy = std::min(static_cast<int>(fy), g.ny - 2);
    const float tx = fx - ix, ty = fy - iy;
    const float* r0 = &g.h[size_t(iy) * g.nx + ix];
    const float* r1 = r0 + g.nx;
    return Lerp(Lerp(r0[0], r0[1], tx), Lerp(r1[0], r1[1], tx), ty);
}

TerrainSample Terrain::Sample(float x, float y) const
{
    TerrainSample s;
    s.height = HeightAt(x, y);
    const float d = g.cell;
    s.normal = Normalize(Vec3(HeightAt(x - d, y) - HeightAt(x + d, y), HeightAt(x, y - d) - HeightAt(x, y + d), 2.f * d));
    const int i = CellAt(x, y);
    const Column& c = g.col[i];
    s.soil = static_cast<ESoil>(SurfaceSoil(c));
    s.moisture = g.moisture[i];
    s.compaction = g.comp[i];
    s.looseDepth = LooseHeight(c, g.comp[i]);
    s.waterDepth = g.water[i];
    s.grass = g.grass[i] / 255.f;
    if (grains)
        if (const float heap = grains->HeapAt(x, y); heap > 0.f)
        {
            // The surface is that of the heap, as when AddLooseOne covers a column with it.
            const float before = LooseSum(c);
            s.compaction *= (0.1f + before) / (0.1f + before + heap / Soils().swell[static_cast<int>(s.soil)]);
            s.looseDepth += heap;
        }
    return s;
}

TerrainHit Terrain::Raycast(const Vec3& from, const Vec3& direction, float maxDistance) const
{
    TerrainHit r;
    const Vec3 dir = Normalize(direction, Vec3(0.f, 0.f, -1.f));
    const auto clear = [&](float t) { const Vec3 p = from + dir * t; return p.z - HeightAt(p.x, p.y); };
    if (clear(0.f) <= 0.f)
    {
        r.hit = true;
        r.point = from;
        r.normal = Sample(from.x, from.y).normal;
        return r;
    }
    const float side = kBlock * g.cell;
    const float horizontal = std::sqrt(dir.x * dir.x + dir.y * dir.y);
    // Fine enough not to step over a one-cell ridge; vertical rays need few steps.
    const float step = horizontal > 0.05f ? 0.5f * g.cell / horizontal : 2.f;
    float t = 0.f;
    while (t < maxDistance)
    {
        const Vec3 p = from + dir * t;
        // Skip a whole block when the ray passes above everything in it.
        const float lx = (p.x - g.origin.x) / side, ly = (p.y - g.origin.y) / side;
        const int cx = static_cast<int>(std::floor(lx)), cy = static_cast<int>(std::floor(ly));
        const bool inside = cx >= 0 && cy >= 0 && cx < bx && cy < by;
        float exit = maxDistance;
        if (inside && horizontal > 1e-5f)
        {
            if (dir.x > 1e-6f) exit = std::min(exit, t + (cx + 1 - lx) * side / dir.x);
            if (dir.x < -1e-6f) exit = std::min(exit, t + (cx - lx) * side / dir.x);
            if (dir.y > 1e-6f) exit = std::min(exit, t + (cy + 1 - ly) * side / dir.y);
            if (dir.y < -1e-6f) exit = std::min(exit, t + (cy - ly) * side / dir.y);
            // Bilinear patches reach one cell into the next block, hence the margin.
            const float top = std::max(blocks[cy * bx + cx].maxH,
                std::max(blocks[cy * bx + std::min(cx + 1, bx - 1)].maxH, blocks[std::min(cy + 1, by - 1) * bx + cx].maxH));
            const float zMin = std::min(p.z, p.z + dir.z * (exit - t));
            const float corner = blocks[std::min(cy + 1, by - 1) * bx + std::min(cx + 1, bx - 1)].maxH;
            if (zMin > std::max(top, corner)) { t = exit + 0.001f; continue; }
        }
        const float next = std::min(t + step, maxDistance);
        if (clear(next) <= 0.f)
        {
            float a = t, b = next;
            for (int k = 0; k < 14; ++k) { const float m = 0.5f * (a + b); (clear(m) > 0.f ? a : b) = m; }
            r.hit = true;
            r.distance = b;
            r.point = from + dir * b;
            r.normal = Sample(r.point.x, r.point.y).normal;
            return r;
        }
        t = next;
        if (next >= maxDistance) break;
    }
    return r;
}

ESoil Terrain::SoilAtDepth(float x, float y, float depth) const
{
    const int i = CellAt(x, y);
    const Column& c = g.col[i];
    float d = depth - LooseHeight(c, g.comp[i]);
    if (d < 0.f) return static_cast<ESoil>(LooseSoil(c));
    for (int k = 0; k < kBankLayers; ++k)
    {
        if (c.bank[k] <= 0.f) continue;
        d -= c.bank[k];
        if (d < 0.f) return static_cast<ESoil>(c.bankSoil[k]);
    }
    return ESoil::Bedrock;
}

void Terrain::MarkDirty(int x, int y, bool onlyWater)
{
    // A vertex belongs to up to four chunks, and normals read one cell further.
    const int cx0 = std::max(0, (x - 2) / kBlock), cx1 = std::min(chunksX - 1, (x + 1) / kBlock);
    const int cy0 = std::max(0, (y - 2) / kBlock), cy1 = std::min(chunksY - 1, (y + 1) / kBlock);
    for (int cy = cy0; cy <= cy1; ++cy)
        for (int cx = cx0; cx <= cx1; ++cx)
        {
            const int c = cy * chunksX + cx;
            if (!onlyWater) ++soilVersion[c];
            if (!dirtyFlag[c]) { dirtyFlag[c] = 1; dirtyList.push_back(c); }
        }
}

void Terrain::Changed(int i)
{
    const int x = i % g.nx, y = i / g.nx;
    g.touched[i] = 1;
    MarkDirty(x, y);
    const int b = (y / kBlock) * bx + x / kBlock;
    Block& bl = blocks[b];
    bl.maxH = std::max(bl.maxH, g.h[i]);
    bl.focusUntil = static_cast<float>(time) + 10.f;
    bl.settled = 0;
    bl.soft = 1;
    if (g.water[i] > 0.0015f) WakeWater(b);
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
        {
            const int xx = x + dx, yy = y + dy;
            if (xx < 0 || yy < 0 || xx >= g.nx || yy >= g.ny) continue;
            const int j = yy * g.nx + xx;
            Push(j);
            if (g.water[j] > 0.0015f) WakeWater((yy / kBlock) * bx + xx / kBlock);
        }
}

void Terrain::ConsumeDirtyChunks(std::vector<int>& out)
{
    out = dirtyList;
    for (int c : dirtyList) dirtyFlag[c] = 0;
    dirtyList.clear();
}

void Terrain::SetHeight(int cx, int cy, float height)
{
    if (cx < 0 || cy < 0 || cx >= g.nx || cy >= g.ny) return;
    const int i = cy * g.nx + cx;
    g.col[i].rock += height - g.h[i];
    Refresh(i);
}

double Terrain::TotalMass() const
{
    const SoilTable& t = Soils();
    const double rock = t.density[static_cast<int>(ESoil::Bedrock)];
    double s = 0.0;
    for (const Column& c : g.col)
    {
        double m = (double(c.rock) - kDatum) * rock;
        for (int k = 0; k < kBankLayers; ++k) m += double(c.bank[k]) * t.density[c.bankSoil[k]];
        for (int k = 0; k < kLooseSoils; ++k) if (c.loose[k] > 0.f) m += double(c.loose[k]) * t.density[c.looseSoil[k]];
        s += m;
    }
    s *= double(g.cell) * g.cell;
    for (int k = 0; k < kSoilCount; ++k) s += (double(pockets[k][0].volume) + pockets[k][1].volume) * t.density[k];
    for (const Clod& c : clods)
        s += 4.0 / 3.0 * double(kPi) * double(c.radius) * c.radius * c.radius * t.density[static_cast<int>(c.soil)];
    s += SiltMass();
    if (grains) { grains->Finish(); s += grains->Mass(); }
    return s;
}

void Terrain::ReadPatch(int x0, int y0, int countX, int countY, int stride, TerrainVertex* out) const
{
    for (int j = 0; j < countY; ++j)
    {
        const int y = std::min(std::max(y0 + j * stride, 0), g.ny - 1);
        for (int k = 0; k < countX; ++k)
        {
            const int x = std::min(std::max(x0 + k * stride, 0), g.nx - 1);
            const int i = y * g.nx + x;
            const Column& c = g.col[i];
            TerrainVertex& v = *out++;
            v.height = g.h[i];
            v.water = g.water[i];
            const float inv = v.water > 0.003f ? 1.f / v.water : 0.f;
            v.flowX = Clamp(qx[i] * inv, -4.f, 4.f);
            v.flowY = Clamp(qy[size_t(i) + g.nx] * inv, -4.f, 4.f);
            v.soil = static_cast<uint8_t>(SurfaceSoil(c));
            v.moisture = static_cast<uint8_t>(Clamp(g.moisture[i], 0.f, 1.f) * 255.f + 0.5f);
            v.compaction = static_cast<uint8_t>(Clamp(g.comp[i], 0.f, 1.f) * 255.f + 0.5f);
            v.grass = g.grass[i];
            v.dir = g.dir[i];
            v.wet = std::max(v.moisture, v.water > 0.004f ? uint8_t(255) : g.film[i]);
            v.silt = v.siltSoil = v.foam = 0;
            if (v.water > 0.004f)
            {
                const float v2 = v.flowX * v.flowX + v.flowY * v.flowY, speed = std::sqrt(v2);
                const float froude = speed / std::sqrt(kGravity * v.water); // above 1 the water shoots
                v.foam = static_cast<uint8_t>(255.f * std::max(Smooth01((speed - 1.6f) / 2.4f), Smooth01((froude - 1.f) / 1.5f) * Smooth01((speed - 0.5f) / 1.5f)));
                if (const uint16_t in = siltIn[BlockOf(i)])
                {
                    float sum = 0.f, most = 0.f;
                    for (int s = 0; s < kSoilCount; ++s)
                        if (in >> s & 1) { const float q = silt[s][i]; sum += q; if (q > most) { most = q; v.siltSoil = static_cast<uint8_t>(s); } }
                    v.silt = static_cast<uint8_t>(255.f * std::sqrt(Clamp(sum / v.water / 100.f, 0.f, 1.f)));
                }
            }
            v.loose = static_cast<uint8_t>(Clamp(LooseSum(c) * 2.f, 0.f, 1.f) * 255.f + 0.5f);
        }
    }
}
void ReadTerrainPatch(const ITerrain& t, int x0, int y0, int countX, int countY, int stride, TerrainVertex* out)
{
    static_cast<const Terrain&>(t).ReadPatch(x0, y0, countX, countY, stride, out);
}
uint32_t TerrainSoilVersion(const ITerrain& t, int chunk) { return static_cast<const Terrain&>(t).SoilVersion(chunk); }
uint32_t TerrainLookVersion(const ITerrain& t, int chunk) { return static_cast<const Terrain&>(t).LookVersion(chunk); }

float Terrain::Random()
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return float(rng >> 8) / 16777216.f;
}

void Terrain::Step(float dt)
{
    dt = Clamp(dt, 0.f, 0.25f);
    if (dt <= 0.f) return;
    time += dt;
    StepClods(dt);
    Collapse(24000);
    if (ownGrains) ownGrains->Step(dt);
    for (int i : blockedCells) blocked[i] = 0;
    blockedCells.clear();
    StepHydrology();
    // Shallow undisturbed water is stable at half the simulation rate.
    if (calmWater && dt < 0.035f && WaterDt() > 0.0665f)
    {
        waterDebt += dt;
        if (waterDebt < 0.06f) return;
        StepWater(std::min(waterDebt, 1.f / 15.f));
        waterDebt = 0.f;
        return;
    }
    waterDebt = 0.f;
    const int n = std::max(1, static_cast<int>(std::ceil(dt / WaterDt() - 0.01f)));
    for (int k = 0; k < n; ++k) StepWater(dt / n);
}
} // namespace terra