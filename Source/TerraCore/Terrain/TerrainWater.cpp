// Shallow water on the cell grid: virtual pipes with Manning-like friction (local inertial scheme,
// Bates et al. 2010). Fluxes live on cell faces, so volume is conserved by construction.
#include "TerrainImpl.h"

namespace terra
{
namespace
{
constexpr float kFilm = 0.001f;       // m kept by surface roughness: thinner films do not run
constexpr float kManning = 0.035f;    // natural channel
// Stability of the explicit scheme on the shortest wave: 8 C + 16 D < 4, with the squared Courant
// number C = depth / unit, the damping D = damp / unit and unit = cell^2 / (g dt^2). Substeps keep C
// below this limit; water deepened since the last scan is capped to it, which only slows its waves.
constexpr float kMaxCourant = 0.3f;
constexpr int kMaxWaterBlocks = 128;  // per step; more than that only happens in heavy rain
constexpr int8_t kFed = 76;            // ground water from which puddles stand
constexpr float kPuddle = 0.20f;      // m
constexpr int kHydroBlocks = 8;       // moisture updates per step
constexpr float kFilmTime = 240.f;    // s until a surface that was under water has lost its shine
constexpr float kSoaking = 0.02f;     // m of water from which it soaks into the banks
constexpr float kTopSoil = 0.3f;      // m that Grid::moisture describes

// Momentum on n faces between cells 0 and 1 (bed h, depth w, last depth change c). Free function with
// restricted pointers so that the compiler vectorises it.
void FaceFlux(const float* __restrict h0, const float* __restrict w0, const float* __restrict c0,
              const float* __restrict h1, const float* __restrict w1, const float* __restrict c1,
              float* __restrict q, const int n, const float slope, const float fr, const float unit)
{
    for (int x = 0; x < n; ++x)
    {
        const float e0 = h0[x] + w0[x], e1 = h1[x] + w1[x];
        const float e = e0 > e1 ? e0 : e1;
        const float z = h0[x] > h1[x] ? h0[x] : h1[x];
        const float run = e - z - kFilm;
        const float d = run > 0.f ? run : 0.f;
        const float dm = d < kMaxCourant * unit ? d : kMaxCourant * unit;
        const float spare = 0.225f * unit - 0.5f * dm;
        const float damp = 4.f * dm < spare ? 4.f * dm : spare;
        // Friction from |q|; a dry face has d = 0, and the huge denominator stops it.
        const float v = (q[x] + slope * (dm * (e0 - e1) + damp * (c0[x] - c1[x]))) / (1.f + fr * std::fabs(q[x]) / (d * d + 1e-7f));
        const float open = d * 1e9f < 1.f ? d * 1e9f : 1.f;
        q[x] = v * open;
    }
}
}

float Terrain::WaterDt() const
{
    // Longest stable step for the deepest awake water; from about 4.5 m on the cap in FaceFlux acts.
    return Clamp(g.cell * std::sqrt(kMaxCourant / (kGravity * std::max(deepest, 0.05f))), 1.f / 120.f, 1.f / 15.f);
}

void Terrain::WakeWater(int b)
{
    if (!blocks[b].awake) blocks[b].awake = 1;
    blocks[b].quiet = 0;
}

void Terrain::FindRuns(int b)
{
    // Water moves at most one cell per step, so a row needs its wet span and those of the rows above
    // and below, one cell wider, plus the border cell next to a wet neighbouring block.
    const int cx = b % bx, cy = b / bx;
    Block& bl = blocks[b];
    const int n = std::min(kBlock, g.nx - cx * kBlock), rows = std::min(kBlock, g.ny - cy * kBlock);
    const Block* left = cx > 0 && blocks[b - 1].processed ? &blocks[b - 1] : nullptr;
    const Block* right = cx < bx - 1 && blocks[b + 1].processed ? &blocks[b + 1] : nullptr;
    const Block* up = cy > 0 && blocks[b - bx].processed ? &blocks[b - bx] : nullptr;
    const Block* down = cy < by - 1 && blocks[b + bx].processed ? &blocks[b + bx] : nullptr;
    for (int y = 0; y < rows; ++y)
    {
        int lo = n, hi = 0;
        const auto add = [&](const Block& o, int row)
        {
            if (o.wetLo[row] >= o.wetHi[row]) return;
            lo = std::min(lo, o.wetLo[row] - 1);
            hi = std::max(hi, o.wetHi[row] + 1);
        };
        add(bl, y);
        if (y > 0) add(bl, y - 1); else if (up) add(*up, kBlock - 1);
        if (y < rows - 1) add(bl, y + 1); else if (down) add(*down, 0);
        if (left && left->wetHi[y] == kBlock && left->wetLo[y] < kBlock) { lo = 0; hi = std::max(hi, 1); }
        if (right && right->wetLo[y] == 0 && right->wetHi[y] > 0) { hi = n; lo = std::min(lo, n - 1); }
        bl.runLo[y] = static_cast<uint8_t>(std::max(lo, 0));
        bl.runHi[y] = static_cast<uint8_t>(std::min(hi, n));
    }
}
void Terrain::FluxPass(int b, float dt)
{
    const int cx = b % bx, cy = b / bx, nx = g.nx;
    const int X0 = cx * kBlock, X1 = std::min(X0 + kBlock, nx), Y0 = cy * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
    const bool openR = cx < bx - 1 && blocks[b + 1].processed, openD = cy < by - 1 && blocks[b + bx].processed;
    const bool openL = cx > 0 && blocks[b - 1].processed, openU = cy > 0 && blocks[b - bx].processed;
    FindRuns(b);
    const Block& bl = blocks[b];
    const float gdt = kGravity * dt, slope = gdt / g.cell, fr = gdt * kManning * kManning * 2.f;
    // Divergence damping: the last depth change acts as extra pressure. It removes grid-scale ripples
    // that friction cannot reach and leaves long waves and steady flow alone.
    const float unit = g.cell * g.cell / (kGravity * dt * dt);
    for (int y = Y0; y < Y1; ++y)
    {
        const int i = y * nx + X0, n = X1 - X0;
        if (!openL && X0 > 0) qx[i - 1] = 0.f;
        float* qr = &qx[i];
        float* qd = &qy[size_t(i) + nx];
        const int lo = bl.runLo[y - Y0], hi = bl.runHi[y - Y0];
        std::fill(qr, qr + (lo < hi ? lo : n), 0.f);
        std::fill(qd, qd + (lo < hi ? lo : n), 0.f);
        if (lo >= hi) continue;
        std::fill(qr + hi, qr + n, 0.f);
        std::fill(qd + hi, qd + n, 0.f);
        const float* h = &g.h[i] + lo;
        const float* w = &g.water[i] + lo;
        const float* d = &dw[i] + lo;
        const int inner = std::min(hi, openR ? n : n - 1) - lo;
        FaceFlux(h, w, d, h + 1, w + 1, d + 1, qr + lo, inner, slope, fr, unit);
        if (!openR) qr[n - 1] = 0.f;
        if (y < g.ny - 1 && (y < Y1 - 1 || openD)) FaceFlux(h, w, d, h + nx, w + nx, d + nx, qd + lo, hi - lo, slope, fr, unit);
        else std::fill(qd + lo, qd + hi, 0.f);
    }
    if (!openU && Y0 > 0)
    {
        float* q = &qy[size_t(Y0) * nx + X0];
        std::fill(q, q + (X1 - X0), 0.f);
    }
}

void Terrain::LimitPass(int b, float dt)
{
    // Outflow may not exceed what the cell holds.
    const int cx = b % bx, cy = b / bx, nx = g.nx;
    const int X0 = cx * kBlock, Y0 = cy * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
    const Block& bl = blocks[b];
    const float r = dt / g.cell;
    for (int y = Y0; y < Y1; ++y)
    {
        const int lo = bl.runLo[y - Y0], hi = bl.runHi[y - Y0];
        if (lo >= hi) continue;
        const int i = y * nx + X0;
        const float* w = &g.water[i];
        const float* right = &qx[i];
        const float* down = &qy[size_t(i) + nx];
        const float* up = &qy[i];
        float* __restrict k = &limit[i];
        const auto cell = [&](int x, float left)
        {
            const float out = r * ((right[x] > 0.f ? right[x] : 0.f) + (down[x] > 0.f ? down[x] : 0.f)
                + (left < 0.f ? -left : 0.f) + (up[x] < 0.f ? -up[x] : 0.f));
            const float s = w[x] / (out + 1e-12f);
            k[x] = s < 1.f ? s : 1.f;
        };
        if (lo == 0) cell(0, X0 > 0 ? qx[i - 1] : 0.f);
        for (int x = std::max(lo, 1); x < hi; ++x) cell(x, right[x - 1]);
    }
}

void Terrain::MovePass(int b, float dt, float& maxChange, float& maxFlux)
{
    const int cx = b % bx, cy = b / bx, nx = g.nx;
    const int X0 = cx * kBlock, X1 = std::min(X0 + kBlock, nx), Y0 = cy * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
    const Block& bl = blocks[b];
    const float r = dt / g.cell;
    maxChange = maxFlux = 0.f;
    for (int y = Y0; y < Y1; ++y)
    {
        const int lo = bl.runLo[y - Y0], hi = bl.runHi[y - Y0];
        if (lo >= hi) continue;
        const int i = y * nx + X0;
        float* __restrict w = &g.water[i];
        float* __restrict dwRow = &dw[i];
        const float* __restrict right = &qx[i];
        const float* __restrict down = &qy[size_t(i) + nx];
        const float* __restrict up = &qy[i];
        const float* __restrict k = &limit[i];
        const float* kd = y < g.ny - 1 ? k + nx : k;
        const float* ku = y > 0 ? k - nx : k;
        float mc = 0.f, mf = 0.f;
        const auto cell = [&](int x, float left, float kl, float kr)
        {
            const float fr = right[x] * (right[x] > 0.f ? k[x] : kr);
            const float fl = left * (left > 0.f ? kl : k[x]);
            const float fd = down[x] * (down[x] > 0.f ? k[x] : kd[x]);
            const float fu = up[x] * (up[x] > 0.f ? ku[x] : k[x]);
            const float change = r * (fl - fr + fu - fd);
            dwRow[x] = change;
            const float nw = w[x] + change;
            w[x] = nw > 0.f ? nw : 0.f;
            const float a = change < 0.f ? -change : change, f = fr < 0.f ? -fr : fr, f2 = fd < 0.f ? -fd : fd;
            mc = mc > a ? mc : a;
            mf = mf > f ? mf : f;
            mf = mf > f2 ? mf : f2;
        };
        const int n = X1 - X0;
        const float leftOuter = X0 > 0 ? qx[i - 1] : 0.f, kOuter = X0 > 0 ? limit[i - 1] : 1.f;
        const float rightOuter = X1 < nx ? limit[i + n] : 1.f;
        if (lo == 0) cell(0, leftOuter, kOuter, n > 1 ? k[1] : rightOuter);
        const int last = std::min(hi, n - 1);
        for (int x = std::max(lo, 1); x < last; ++x) cell(x, right[x - 1], k[x - 1], k[x + 1]);
        if (hi == n && n > 1) cell(n - 1, right[n - 2], k[n - 2], rightOuter);
        maxChange = std::max(maxChange, mc);
        maxFlux = std::max(maxFlux, mf);
    }
}

void Terrain::StepWater(float dt)
{
    // Pick the blocks to simulate: near recent work first, the rest in a sliding window when the
    // budget is exceeded. Faces towards blocks that are not simulated are closed this step.
    processList.clear();
    awakeCount = 0;
    const int nb = bx * by;
    for (int b = 0; b < nb; ++b) { blocks[b].processed = 0; awakeCount += blocks[b].awake; }
    if (awakeCount == 0) return;
    if (awakeCount <= kMaxWaterBlocks)
    {
        for (int b = 0; b < nb; ++b) if (blocks[b].awake) processList.push_back(b);
    }
    else
    {
        for (int b = 0; b < nb && processList.size() < kMaxWaterBlocks / 3; ++b)
            if (blocks[b].awake && blocks[b].focusUntil > time) { blocks[b].processed = 1; processList.push_back(b); }
        int b = waterCursor, half = -1;
        for (int n = 0; n < nb && processList.size() < size_t(kMaxWaterBlocks); ++n, b = (b + 1) % nb)
        {
            if (!blocks[b].awake || blocks[b].processed) continue;
            blocks[b].processed = 1;
            processList.push_back(b);
            if (half < 0 && processList.size() >= kMaxWaterBlocks * 2 / 3) half = b;
        }
        waterCursor = half >= 0 ? half : b; // windows overlap, so every face opens regularly
    }
    for (int b : processList)
    {
        Block& bl = blocks[b];
        bl.processed = 1;
        bl.anyWet = false;
        const int X0 = (b % bx) * kBlock, X1 = std::min(X0 + kBlock, g.nx), Y0 = (b / bx) * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
        for (int y = Y0; y < Y1; ++y)
        {
            const float* w = &g.water[size_t(y) * g.nx + X0];
            int lo = 0, hi = X1 - X0;
            while (lo < hi && w[lo] <= 0.f) ++lo;
            while (hi > lo && w[hi - 1] <= 0.f) --hi;
            bl.wetLo[y - Y0] = static_cast<uint8_t>(lo);
            bl.wetHi[y - Y0] = static_cast<uint8_t>(hi);
            bl.anyWet |= lo < hi;
        }
    }
    const int n = static_cast<int>(processList.size());
    constexpr int kParallel = 12;
    std::vector<float> change(n), flux(n);
    pool.For(n, kParallel, [&](int k) { FluxPass(processList[k], dt); });
    pool.For(n, kParallel, [&](int k) { LimitPass(processList[k], dt); });
    CarrySilt(dt);
    pool.For(n, kParallel, [&](int k) { MovePass(processList[k], dt, change[k], flux[k]); });

    ErodeAndSettle(dt);
    ++waterTick;
    calmWater = awakeCount <= kMaxWaterBlocks;
    deepest = 0.f;
    // Springs hold their level; water leaves over the map border at critical flow.
    for (const Grid::Spring& s : g.springs)
    {
        const float d = s.depth - g.water[s.cell];
        waterLost -= double(d) * g.cell * g.cell;
        g.water[s.cell] = s.depth;
        WakeWater(BlockOf(s.cell));
    }
    const auto drain = [&](int i)
    {
        const float w = g.water[i];
        if (w <= kFilm) return;
        const float out = std::min(w - kFilm, w * std::sqrt(kGravity * w) * dt / g.cell);
        g.water[i] = w - out;
        waterLost += double(out) * g.cell * g.cell;
    };
    for (int k = 0; k < n; ++k)
    {
        const int b = processList[k];
        Block& bl = blocks[b];
        const int cx = b % bx, cy = b / bx;
        const int X0 = cx * kBlock, X1 = std::min(X0 + kBlock, g.nx), Y0 = cy * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
        if (bl.anyWet)
        {
            if (cx == 0) for (int y = Y0; y < Y1; ++y) drain(y * g.nx);
            if (X1 == g.nx) for (int y = Y0; y < Y1; ++y) drain(y * g.nx + g.nx - 1);
            if (cy == 0) for (int x = X0; x < X1; ++x) drain(x);
            if (Y1 == g.ny) for (int x = X0; x < X1; ++x) drain((g.ny - 1) * g.nx + x);
        }
        // Wake a sleeping neighbour when water wants to cross the shared border, either way.
        const auto cross = [&](int nbBlock, int a0, int b0, int stride, int count)
        {
            if (blocks[nbBlock].awake) return;
            for (int q = 0; q < count; ++q)
            {
                const int a = a0 + q * stride, c = b0 + q * stride;
                const float d = (g.h[a] + g.water[a]) - (g.h[c] + g.water[c]);
                if ((d > 0.002f && g.water[a] > 2.f * kFilm) || (d < -0.002f && g.water[c] > 2.f * kFilm)) { WakeWater(nbBlock); return; }
            }
        };
        if (cx > 0) cross(b - 1, Y0 * g.nx + X0, Y0 * g.nx + X0 - 1, g.nx, Y1 - Y0);
        if (cx < bx - 1) cross(b + 1, Y0 * g.nx + X1 - 1, Y0 * g.nx + X1, g.nx, Y1 - Y0);
        if (cy > 0) cross(b - bx, Y0 * g.nx + X0, (Y0 - 1) * g.nx + X0, 1, X1 - X0);
        if (cy < by - 1) cross(b + bx, (Y1 - 1) * g.nx + X0, Y1 * g.nx + X0, 1, X1 - X0);

        // Redraw the water after a sudden change, or when the level drifted; steady ripples do not count.
        bl.waterDrift = bl.waterDrift * 0.9f + change[k];
        bool redraw = bl.waterDrift > 0.03f;
        if (redraw || (waterTick + unsigned(b)) % 8 == 0)
        {
            double sum = 0.0;
            int wet = 1;
            float most = 0.f;
            for (int y = Y0; y < Y1; ++y)
                for (int i = y * g.nx + X0; bl.anyWet && i < y * g.nx + X1; ++i)
                {
                    const float w = g.water[i];
                    if (w <= 0.f) continue;
                    sum += w;
                    ++wet;
                    most = std::max(most, w);
                }
            bl.maxWater = most;
            redraw |= std::fabs(sum - bl.waterSum) > 0.004 * wet;
            if (redraw) { bl.waterSum = sum; bl.waterDrift = 0.f; MarkDirty(X0 + kBlock / 2, Y0 + kBlock / 2, true); }
        }
        deepest = std::max(deepest, bl.maxWater);
        if (bl.focusUntil > time) calmWater = false;
        if (change[k] < 2e-5f && flux[k] < 2e-4f && !siltIn[b]) { if (++bl.quiet > 30) { bl.awake = 0; bl.quiet = 0; } }
        else bl.quiet = 0;
    }
}

float RestMoisture(int soil, int8_t ground)
{
    const SoilMaterial& mat = GetSoilModel().material[soil];
    const float r = mat.restMoisture, w = float(ground) / 127.f;
    if (w <= 0.f) return r * (1.f + w);
    return r + (1.f - r) * w * mat.capillarity; // coarse soil lifts little water
}

// Water seeps sideways into a bank and climbs in fine soil. The bank gets heavy and weak there, which TerrainCollapse
// takes into account by itself. What soaks in is taken from the water. cap: m that each soil swallows in this time.
void Terrain::SoakBanks(int i, const float* cap)
{
    const int x = i % g.nx, y = i / g.nx, up = 2 * g.nx;
    // In the middle of the water there is no bank.
    if (x > 1 && y > 1 && x < g.nx - 2 && y < g.ny - 2 && g.water[i - 2] > 0.f && g.water[i + 2] > 0.f && g.water[size_t(i) - up] > 0.f && g.water[size_t(i) + up] > 0.f
        && g.water[i - 1] > 0.f && g.water[i + 1] > 0.f && g.water[i - g.nx] > 0.f && g.water[i + g.nx] > 0.f) return;
    const float level = g.h[i] + g.water[i];
    static constexpr int dx[8] = {1, -1, 0, 0, 2, -2, 0, 0}, dy[8] = {0, 0, 1, -1, 0, 0, 2, -2};
    for (int k = 0; k < 8; ++k)
    {
        const int xx = x + dx[k], yy = y + dy[k];
        if (xx < 0 || yy < 0 || xx >= g.nx || yy >= g.ny) continue;
        const int j = yy * g.nx + xx;
        if (g.water[j] > 0.f) continue;
        const int s = SurfaceSoil(g.col[j]);
        const float climb = 0.5f * GetSoilModel().material[s].capillarity;
        // Darcy: suction over the way to go.
        const float share = Clamp((level + climb - (g.h[j] - kTopSoil)) / (kTopSoil + climb), 0.f, 1.f);
        if (share <= 0.f) continue;
        if (level > g.h[j] - 0.15f && g.film[j] < 230) { g.film[j] = 255; blocks[BlockOf(j)].soaked += 0.2f; }
        const float m = g.moisture[j], rest = RestMoisture(s, g.ground[j]), goal = rest + (1.f - rest) * share;
        const float dm = std::min(std::min(goal - m, cap[s] * climb / (g.cell * (k < 4 ? 1.f : 2.f)) / kSoilStorage), 0.5f * g.water[i] / kSoilStorage);
        if (dm <= 1e-6f) continue;
        const float w = g.water[i], now = m + dm;
        g.moisture[j] = now;
        g.water[i] = w - (now - m) * kSoilStorage;
        waterLost += ((double(w) - g.water[i]) - (double(now) - m) * kSoilStorage) * g.cell * g.cell;
        Block& bl = blocks[BlockOf(j)];
        bl.settled = 0;
        bl.soaked += dm;
        // Weaker: does it still stand? The slopes of the generated map have seen rain before.
        if (g.touched[j] && static_cast<int>(now * 8.f) != static_cast<int>(m * 8.f)) Push(j);
    }
}

// Soft mud holds no water back: a puddle behind a low rim of it seeps through to where the ground or the water is lower.
// Without this a drained bog kept pools at many levels side by side until something drove through their rims.
void Terrain::SeepMud(int i, float seconds)
{
    constexpr int kThrough = 14;       // cells that it finds its way through
    constexpr float kHead = 0.025f;    // m of difference that stays
    constexpr float kRate = 0.12f;     // m/s at a slope of 1
    const int mud = static_cast<int>(ESoil::Mud), x = i % g.nx, y = i / g.nx;
    if (SurfaceSoil(g.col[i]) != mud) return;
    const float level = g.h[i] + g.water[i];
    int to = -1;
    float steep = 0.f;
    static constexpr int dx[4] = {1, -1, 0, 0}, dy[4] = {0, 0, 1, -1};
    for (int k = 0; k < 4; ++k)
    {
        bool rim = false; // with open water between them it runs by itself
        for (int d = 1; d <= kThrough; ++d)
        {
            const int xx = x + dx[k] * d, yy = y + dy[k] * d;
            if (xx < 0 || yy < 0 || xx >= g.nx || yy >= g.ny) break;
            const int j = yy * g.nx + xx;
            if (SurfaceSoil(g.col[j]) != mud) break;
            rim = rim || g.h[j] > level - 0.002f;
            const float drop = level - g.h[j] - g.water[j];
            if (rim && drop > kHead && drop / float(d) > steep) { steep = drop / float(d); to = j; }
        }
    }
    if (to < 0) return;
    const float drop = level - g.h[to] - g.water[to];
    const float go = std::min(std::min(g.water[i], 0.25f * drop), kRate * seconds * steep / g.cell);
    if (go < 1e-5f) return;
    g.water[i] -= go;
    g.water[to] += go;
    WakeWater(BlockOf(i));
    WakeWater(BlockOf(to));
}

void Terrain::StepHydrology()
{
    const SoilTable& t = Soils();
    const int nb = bx * by, count = std::min(kHydroBlocks, nb);
    const float rainRate = rain / 3.6e6f * kHydroSpeed;                       // m/s
    const float evaporation = rain > 0.f ? 0.f : 0.25f / 3.6e6f * kHydroSpeed; // 0.25 mm/h, sunny day
    const float area = g.cell * g.cell;
    const auto tight = [&t](const Column& c)
    {
        float p = 1.f;
        int seen = 0;
        for (int k = 0; k < kBankLayers && seen < 2; ++k)
            if (c.bank[k] > 0.f)
            {
                p = std::min(p, t.perm[c.bankSoil[k]]);
                ++seen;
                // A thick bed of sand or gravel swallows the rain: what lies under it does not hold it up.
                if (c.bank[k] > 1.f && t.perm[c.bankSoil[k]] > 1e-5f) return p;
            }
        return seen < 2 ? std::min(p, t.perm[static_cast<int>(ESoil::Bedrock)]) : p;
    };
    // Each block by itself on the threads; what crosses to its neighbours follows in order.
    struct Turn { int b = -1; float most = 0.f, drift = 0.f; double filmed = 0.0, lost = 0.0; float el = 0.f, cap[kSoilCount]; };
    Turn turns[kHydroBlocks];
    const uint32_t tick = waterTick;
    pool.For(count, 4, [&](int n)
    {
        const int b = (hydroCursor + n) % nb;
        Block& bl = blocks[b];
        const float el = static_cast<float>(time - bl.lastHydro);
        bl.lastHydro = time;
        if (rain > 0.f || bl.awake) bl.settled = 0;
        if (el <= 0.f || bl.settled) return;
        Turn& turn = turns[n];
        float* const cap = turn.cap;
        uint32_t noise = (tick * 0x9E3779B9u) ^ (uint32_t(b) * 0x85EBCA77u) | 1u; // only for the shine: the dice of the simulation stay in order
        float dry[kSoilCount], rise[kSoilCount];
        for (int s = 0; s < kSoilCount; ++s)
        {
            const float tau = GetSoilModel().material[s].dryingTime;
            dry[s] = rain > 0.f ? 0.f : 1.f - std::exp(-el / tau);
            rise[s] = 1.f - std::exp(-0.5f * el / tau);
            cap[s] = t.perm[s] * el * kHydroSpeed;
        }
        const float spill = 1.f - std::exp(-el / 300.f);
        const float add = rainRate * el, evap = evaporation * el;
        const int X0 = (b % bx) * kBlock, X1 = std::min(X0 + kBlock, g.nx), Y0 = (b / bx) * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
        float drift = 0.f, most = 0.f, top = -1e9f;
        double filmed = 0.0;
        double lost = 0.0;
        for (int y = Y0; y < Y1; ++y)
            for (int i = y * g.nx + X0, e = y * g.nx + X1; i < e; ++i)
            {
                top = std::max(top, g.h[i]);
                float w = g.water[i] + add;
                float m = g.moisture[i];
                const float m0 = m, w0 = w;
                const int s = SurfaceSoil(g.col[i]);
                const int8_t ground = g.ground[i];
                const float rest = RestMoisture(s, ground);
                if (w > 0.f)
                {
                    // Compaction closes the pores: wheel ruts hold puddles, loose soil drinks them.
                    const float c = g.comp[i];
                    // Weather runs faster than real time, streams and ponds do not: what deep water loses to the depth goes on its own clock,
                    // or a lake would be gone through a sandy bed before it can flow anywhere. So does a flood that runs thin.
                    const float runs = std::fabs(qx[i]) + std::fabs(qy[size_t(i) + g.nx]);
                    const float clock = Lerp(1.f, 1.f / kHydroSpeed, std::max(Smooth01((w - 0.05f) / 0.15f), Smooth01((runs - 0.005f) / 0.015f)));
                    const float open = cap[s] * (1.f - 0.97f * c * c);
                    const float in = std::min(std::min(w, open), (1.f - m) * kSoilStorage);
                    const float can = std::max(in, std::min(w, open * clock));
                    // Below the wetted zone the tightest of the next layers decides: gravel on clay ponds.
                    // Waterlogged ground feeds its puddles instead, and lets go of what the rain put on top.
                    const bool fed = ground > kFed;
                    const float deep = fed ? 0.f : std::min(can - in, tight(g.col[i]) * el * kHydroSpeed * clock);
                    m += in / kSoilStorage;
                    float out = std::min(w - in - deep, fed && w < kPuddle ? 0.f : evap);
                    if (fed && s != static_cast<int>(ESoil::Mud) && w > kPuddle && rain <= 0.f) out = std::max(out, (w - kPuddle) * spill);
                    w -= in + deep + out;
                    if (w < 1e-6f) w = 0.f;
                    g.water[i] = w;
                    most = std::max(most, w);
                    if (w > 0.004f) g.film[i] = 255;
                }
                else if (m > rest)
                {
                    const float d = (m - rest) * dry[s];
                    m -= d;
                }
                else if (ground > 0 && m < rest)
                {
                    const float d = (rest - m) * rise[s]; // from below
                    m += d;
                }
                g.moisture[i] = m;
                if (g.film[i] && w <= 0.004f)
                {
                    const uint8_t f = static_cast<uint8_t>(std::max(0.f, g.film[i] - el * (255.f / kFilmTime) + float((noise = noise * 1664525u + 1013904223u) >> 8) / 16777216.f));
                    filmed += f;
                    drift += float(g.film[i] - f) / 255.f;
                    g.film[i] = f;
                }
                // What really changed, not what should have: amounts below the precision of the depth would be counted but never go.
                if (w != w0 || m != m0) lost += (double(w0) - w) - (double(m) - m0) * kSoilStorage;
                drift += std::fabs(m - m0);
            }
        bl.maxH = top;
        turn.b = b; turn.most = most; turn.drift = drift; turn.filmed = filmed; turn.lost = lost; turn.el = el;
    });
    hydroCursor = (hydroCursor + count) % nb;
    for (const Turn& turn : turns)
    {
        const int b = turn.b;
        if (b < 0) continue;
        Block& bl = blocks[b];
        const int X0 = (b % bx) * kBlock, X1 = std::min(X0 + kBlock, g.nx), Y0 = (b / bx) * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
        const float most = turn.most, drift = turn.drift, el = turn.el, add = rainRate * el;
        const double filmed = turn.filmed;
        const float* cap = turn.cap;
        waterLost += turn.lost * area;
        if (most > kSoaking)
            for (int y = Y0; y < Y1; ++y)
                for (int i = y * g.nx + X0, e = y * g.nx + X1; i < e; ++i) if (g.water[i] > kSoaking) SoakBanks(i, cap);
        if (most > 0.004f)
            for (int y = Y0; y < Y1; ++y)
                for (int i = y * g.nx + X0, e = y * g.nx + X1; i < e; ++i) if (g.water[i] > 0.002f) SeepMud(i, std::min(el, 20.f));
        if (most > 1.5f * kFilm && (add > 0.f)) WakeWater(b);
        bl.settled = most <= 0.f && filmed <= 0.0 && drift < 1e-4f * el * float((X1 - X0) * (Y1 - Y0)) * 0.01f;
        bl.moistDrift += drift / float((X1 - X0) * (Y1 - Y0));
        // A narrow wet edge changes little of a whole block and still has to be seen.
        if (bl.moistDrift > 0.02f || bl.soaked > 4.f) { bl.soaked = 0.f; bl.moistDrift = 0.f; // colour only: no need to rebuild the shape at once
            const int c = std::min(Y0 / kBlock, chunksY - 1) * chunksX + std::min(X0 / kBlock, chunksX - 1);
            ++lookVersion[c];
        }
    }
}
} // namespace terra