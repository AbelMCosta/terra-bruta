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
    pool.For(n, kParallel, [&](int k) { MovePass(processList[k], dt, change[k], flux[k]); });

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
        if (change[k] < 2e-5f && flux[k] < 2e-4f) { if (++bl.quiet > 30) { bl.awake = 0; bl.quiet = 0; } }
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
    for (int n = 0; n < count; ++n)
    {
        const int b = hydroCursor;
        hydroCursor = (hydroCursor + 1) % nb;
        Block& bl = blocks[b];
        const float el = static_cast<float>(time - bl.lastHydro);
        bl.lastHydro = time;
        if (rain > 0.f || bl.awake) bl.settled = 0;
        if (el <= 0.f || bl.settled) continue;
        float dry[kSoilCount], rise[kSoilCount], cap[kSoilCount];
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
        double lost = 0.0;
        for (int y = Y0; y < Y1; ++y)
            for (int i = y * g.nx + X0, e = y * g.nx + X1; i < e; ++i)
            {
                top = std::max(top, g.h[i]);
                float w = g.water[i] + add;
                float m = g.moisture[i];
                const float m0 = m;
                const int s = SurfaceSoil(g.col[i]);
                const int8_t ground = g.ground[i];
                const float rest = RestMoisture(s, ground);
                if (w > 0.f)
                {
                    // Compaction closes the pores: wheel ruts hold puddles, loose soil drinks them.
                    const float c = g.comp[i];
                    const float can = std::min(w, cap[s] * (1.f - 0.97f * c * c));
                    const float in = std::min(can, (1.f - m) * kSoilStorage);
                    // Below the wetted zone the tightest of the next layers decides: gravel on clay ponds.
                    // Waterlogged ground feeds its puddles instead, and lets go of what the rain put on top.
                    const bool fed = ground > kFed;
                    const float deep = fed ? 0.f : std::min(can - in, tight(g.col[i]) * el * kHydroSpeed);
                    m += in / kSoilStorage;
                    float out = std::min(w - in - deep, fed && w < kPuddle ? 0.f : evap);
                    if (fed && s != static_cast<int>(ESoil::Mud) && w > kPuddle && rain <= 0.f) out = std::max(out, (w - kPuddle) * spill);
                    w -= in + deep + out;
                    if (w < 1e-6f) { lost += w; w = 0.f; }
                    lost += deep + out;
                    g.water[i] = w;
                    most = std::max(most, w);
                }
                else if (m > rest)
                {
                    const float d = (m - rest) * dry[s];
                    m -= d;
                    lost += d * kSoilStorage;
                }
                else if (ground > 0 && m < rest)
                {
                    const float d = (rest - m) * rise[s]; // from below
                    m += d;
                    lost -= d * kSoilStorage;
                }
                g.moisture[i] = m;
                drift += std::fabs(m - m0);
            }
        waterLost += lost * area;
        bl.maxH = top;
        if (most > 1.5f * kFilm && (add > 0.f)) WakeWater(b);
        bl.settled = most <= 0.f && drift < 1e-4f * el * float((X1 - X0) * (Y1 - Y0)) * 0.01f;
        bl.moistDrift += drift / float((X1 - X0) * (Y1 - Y0));
        if (bl.moistDrift > 0.02f) { bl.moistDrift = 0.f; // colour only: no need to rebuild the shape at once
            const int c = std::min(Y0 / kBlock, chunksY - 1) * chunksX + std::min(X0 / kBlock, chunksX - 1);
            ++lookVersion[c];
        }
    }
}
} // namespace terra