// Grain contacts: position-based dynamics with small substeps (two Gauss-Seidel sweeps each). Pairs are
// swept tile by tile in four colours, so results do not depend on the number of threads.
#include "GrainSim.h"

#include <chrono>

namespace terra
{
namespace
{
constexpr int kSweeps = 2;          // per substep, one in each direction
constexpr float kSpring = 0.2f;     // m/s at most that a grain gets beyond what a tool or a fall can have given it
constexpr float kPush = 1.75f;        // m/s at most with which grains that overlap are moved apart
constexpr float kCarry = 2.f;       // of the weight of the soil above a contact, what the release may give as speed: enough to carry a pile
constexpr float kSideways = 0.4f;   // share of the vertical load that soil passes on sideways (earth pressure at rest, 1 - sin of the friction angle)
constexpr float kMostCarry = 0.4f;  // m/s, the most of it
constexpr float kMu = 0.44f;        // share of tan(repose) that sliding contacts need: locking does the rest
constexpr float kMuFast = 0.8f, kFast = 0.5f; // more of it when they really slide, up to this speed in m/s
// Real grains interlock and do not roll freely. Slow, supported grains are braked, almost still ones hold.
constexpr float kDrag = 20.f, kSlow = 0.25f; // 1/s, below this speed in m/s
constexpr float kStatic = 0.01f;    // m/s
constexpr float kMaxSpeed = 20.f;   // m/s
constexpr float kRestMove = 0.25f;  // of the radius, a grain at rest may tremble this far
constexpr float kToolNear = 0.5f;   // m, soil this close to a tool stays loose, so the tool feels its whole weight
constexpr float kWakeSpeed = 0.4f;  // m/s, impact that wakes a frozen grain
constexpr float kToolMu = 0.35f;    // soil on polished steel
constexpr int kChunkTiles = 6;

double Now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
}

float GrainSim::Ground(float x, float y, float& nx, float& ny, float& nz) const
{
    const float fx = Clamp((x - corner.x) / cell, 0.f, float(gnx - 1) - 0.001f), fy = Clamp((y - corner.y) / cell, 0.f, float(gny - 1) - 0.001f);
    const int ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    const float u = fx - ix, v = fy - iy;
    const float* q = &ground[size_t(iy) * gnx + ix];
    const float a = q[0], b = q[1], c = q[gnx], d = q[gnx + 1];
    const float sx = ((b - a) * (1.f - v) + (d - c) * v) / cell, sy = ((c - a) * (1.f - u) + (d - b) * u) / cell;
    nz = 1.f / std::sqrt(1.f + sx * sx + sy * sy);
    nx = -sx * nz;
    ny = -sy * nz;
    return (a * (1.f - u) + b * u) * (1.f - v) + (c * (1.f - u) + d * u) * v;
}

void GrainSim::Sort()
{
    const int n = static_cast<int>(node.size());
    const float x0 = corner.x, y0 = corner.y, inv = 1.f / kGrainCell;
    tileOf.resize(n);
    slotOf.resize(n);
    const int maxX = mapX * kTileSide - 1, maxY = mapY * kTileSide - 1;
    crew.Phase((n + 2047) / 2048, [&](int c)
    {
        for (int i = c * 2048, e = std::min(n, i + 2048); i < e; ++i)
        {
            const int cx = std::min(std::max(static_cast<int>((node[i].p.x - x0) * inv), 0), maxX);
            const int cy = std::min(std::max(static_cast<int>((node[i].p.y - y0) * inv), 0), maxY);
            const int cz = static_cast<int>(std::floor(node[i].p.z * inv)) & (kTileLayers - 1);
            tileOf[i] = (cy / kTileSide) * mapX + cx / kTileSide;
            slotOf[i] = static_cast<uint16_t>((cz * kTileSide + cy % kTileSide) * kTileSide + cx % kTileSide);
        }
    });
    // Which tiles are used, in map order so that nothing depends on history.
    for (int u : usedTiles) tileMap[u] = -1;
    usedTiles.clear();
    std::vector<int>& count = order; // reused below
    for (int i = 0; i < n; ++i)
        if (tileMap[tileOf[i]] < 0) { tileMap[tileOf[i]] = 0; usedTiles.push_back(tileOf[i]); }
    std::sort(usedTiles.begin(), usedTiles.end());
    tiles.resize(usedTiles.size());
    for (std::vector<int>& c : colour) c.clear();
    for (size_t k = 0; k < usedTiles.size(); ++k)
    {
        const int x = usedTiles[k] % mapX, y = usedTiles[k] / mapX;
        tileMap[usedTiles[k]] = static_cast<int>(k);
        tiles[k] = {0, 0, x, y, 0};
        colour[(x & 1) + 2 * (y & 1)].push_back(static_cast<int>(k));
    }
    count.resize(n);
    for (int i = 0; i < n; ++i) { tileOf[i] = tileMap[tileOf[i]]; ++tiles[tileOf[i]].count; }
    int sum = 0;
    for (Tile& k : tiles) { k.first = sum; sum += k.count; k.count = 0; }
    for (int i = 0; i < n; ++i) { Tile& k = tiles[tileOf[i]]; order[k.first + k.count++] = i; }

    node2.resize(n); for (std::vector<float>& r : reach) r.resize(size_t(n) + 4); body2.resize(n); grip2.resize(n); held.resize(n); burden.resize(n);
    starts.resize(tiles.size() * (kTileSlots + 1));
    if (pairs.size() < tiles.size()) { pairs.resize(tiles.size()); fours.resize(tiles.size()); }
    crew.Phase(static_cast<int>(tiles.size()), [&](int k)
    {
        Tile& q = tiles[k];
        uint16_t* s = &starts[size_t(k) * (kTileSlots + 1)];
        std::fill(s, s + kTileSlots + 1, uint16_t(0));
        for (int j = 0; j < q.count; ++j) ++s[slotOf[order[q.first + j]] + 1];
        for (int c = 0; c < kTileSlots; ++c) s[c + 1] = static_cast<uint16_t>(s[c + 1] + s[c]);
        uint16_t at[kTileSlots];
        std::copy(s, s + kTileSlots, at);
        // Filled cells that lie on top of each other, counted from above: the soil that a grain has to carry.
        constexpr int kLayer = kTileSide * kTileSide;
        uint8_t above[kTileSlots] = {};
        for (int round = 0; round < 2; ++round)
            for (int c = kTileSlots - 1; c >= 0; --c)
            {
                const int up = (c + kLayer) % kTileSlots;
                above[c] = s[up + 1] > s[up] ? static_cast<uint8_t>(std::min(above[up] + 1, 60)) : uint8_t(0);
            }
        for (int j = 0; j < q.count; ++j)
        {
            const int i = order[q.first + j], to = q.first + at[slotOf[i]]++;
            node2[to] = node[i];
            const Point& p = node[i].p;
            const Vec3& v = body[i].vel;
            constexpr float half = 0.5f * kGrainStep;
            reach[0][to] = p.x + v.x * half; reach[1][to] = p.y + v.y * half; reach[2][to] = p.z + v.z * half;
            reach[3][to] = p.r + 0.5f * kGrainMargin + std::min(Length(v) * half, 0.02f);
            body2[to] = body[i];
            grip2[to] = grip[i];
            constexpr float sub = kGrainStep / kGrainSubsteps;
            burden[to] = std::min(kCarry * kGravity * sub * (1.f + above[slotOf[i]] * kGrainCell / (2.f * p.r)), kMostCarry) * sub;
            held[to] = body[i].grounded;
            q.awake += body[i].asleep == 0;
        }
    });
    node.swap(node2); body.swap(body2); grip.swap(grip2);
}

void GrainSim::FindPairs(int k)
{
    const Tile& q = tiles[k];
    std::vector<Pair>& out = pairs[k];
    out.clear();
    // Frozen soil far from anything that moves only needs its support checked, and that now and then.
    const bool check = (tick & 7u) == 0;
    const uint16_t* s = &starts[size_t(k) * (kTileSlots + 1)];
    for (int slot = 0; slot < kTileSlots; ++slot)
    {
        const int a0 = q.first + s[slot], a1 = q.first + s[slot + 1];
        if (a0 == a1) continue;
        const int lx = slot % kTileSide, ly = slot / kTileSide % kTileSide, lz = slot / (kTileSide * kTileSide);
        // The cell itself and the half of its neighbours that comes later in (z, y, x).
        for (int dz = 0; dz <= 1; ++dz)
            for (int dy = dz ? -1 : 0; dy <= 1; ++dy)
                for (int dx = dz || dy ? -1 : 0; dx <= 1; ++dx)
                {
                    // Cells of one row in one tile follow each other in memory: taken as one range.
                    const int from = dx;
                    while (dx < 1 && lx + dx >= 0 && lx + dx + 1 < kTileSide) ++dx;
                    int cx = lx + from, cy = ly + dy, tile = k;
                    const int tx = q.x + (cx < 0 ? -1 : cx >= kTileSide), ty = q.y + (cy < 0 ? -1 : cy >= kTileSide);
                    if (tx != q.x || ty != q.y)
                    {
                        if (tx < 0 || ty < 0 || tx >= mapX || ty >= mapY) continue;
                        tile = tileMap[size_t(ty) * mapX + tx];
                        if (tile < 0) continue;
                        cx &= kTileSide - 1;
                        cy &= kTileSide - 1;
                    }
                    const int other = (((lz + dz) & (kTileLayers - 1)) * kTileSide + cy) * kTileSide + cx;
                    const uint16_t* so = &starts[size_t(tile) * (kTileSlots + 1)];
                    const int b0 = tiles[tile].first + so[other], b1 = tiles[tile].first + so[other + 1 + dx - from];
                    if (!check && q.awake == 0 && tiles[tile].awake == 0) continue;
                    const bool same = dz == 0 && dy == 0 && from == 0;
                    for (int a = a0; a < a1; ++a) Match(a, same ? a + 1 : b0, b1, out);
                }
    }
    Pack(out, fours[k]);
}

void GrainSim::Match(int a, int b, int end, std::vector<Pair>& out)
{
    const float* rx = reach[0].data();
    const float* ry = reach[1].data();
    const float* rz = reach[2].data();
    const float* rr = reach[3].data();
    const __m128 x = _mm_set1_ps(rx[a]), y = _mm_set1_ps(ry[a]), z = _mm_set1_ps(rz[a]), r = _mm_set1_ps(rr[a]);
    for (; b < end; b += 4)
    {
        // Four candidates at once; the last group may read past the range, inside the array's spare room.
        const __m128 bx = _mm_sub_ps(_mm_loadu_ps(rx + b), x), by = _mm_sub_ps(_mm_loadu_ps(ry + b), y), bz = _mm_sub_ps(_mm_loadu_ps(rz + b), z), br = _mm_add_ps(_mm_loadu_ps(rr + b), r);
        const __m128 d2 = _mm_add_ps(_mm_add_ps(_mm_mul_ps(bx, bx), _mm_mul_ps(by, by)), _mm_mul_ps(bz, bz));
        int hits = _mm_movemask_ps(_mm_cmplt_ps(d2, _mm_mul_ps(br, br)));
        if (end - b < 4) hits &= (1 << (end - b)) - 1;
        for (int k = 0; hits; ++k, hits >>= 1)
        {
            if (!(hits & 1)) continue;
            const int o = b + k;
            const Point& pa = node[a].p;
            const Point& pb = node[o].p;
            // Who carries whom. Both sides may be marked by several tiles at once, always with 1.
            const float dz = pb.z - pa.z, sum = pa.r + pb.r;
            if (std::fabs(dz) > 0.3f * sum && Sq(pb.x - pa.x) + Sq(pb.y - pa.y) + dz * dz < Sq(sum + 0.004f))
                reinterpret_cast<std::atomic<uint8_t>&>(held[dz > 0.f ? o : a]).store(1, std::memory_order_relaxed);
            if (node[a].q.w <= 0.f && node[o].q.w <= 0.f) continue; // both frozen
            // The search reaches as far as a fast grain may stray. Grains that travel together do not close in on
            // each other: without this a heap in front of a blade has three times the pairs it needs.
            const float gap2 = Sq(rx[o] - rx[a]) + Sq(ry[o] - ry[a]) + Sq(rz[o] - rz[a]), near = sum + kGrainMargin + 0.5f * kGrainStep * Length(body[a].vel - body[o].vel);
            if (gap2 > near * near) continue;
            out.push_back({a, o, 0.5f * (kMu + kMuFast * std::min(1.f, LengthSq(body[a].vel - body[o].vel) / Sq(kFast))) * (grip[a].mu + grip[o].mu), std::min(grip[a].stick, grip[o].stick), std::min(burden[a], burden[o])});
        }
    }
}

// Groups the pairs of a tile in fours that share no grain, so they can be solved side by side. The
// order stays roughly upwards.
void GrainSim::Pack(const std::vector<Pair>& in, std::vector<Four>& out)
{
    out.clear();
    constexpr int kOpen = 8;
    Four open[kOpen];
    for (Four& f : open) f.n = 0;
    int oldest = 0;
    const auto close = [&](Four& f)
    {
        out.push_back(f);
        f.n = 0;
    };
    for (const Pair& p : in)
    {
        const __m128i a = _mm_set1_epi32(p.a), b = _mm_set1_epi32(p.b);
        int to = -1;
        for (int k = 0; k < kOpen && to < 0; ++k)
        {
            Four& f = open[(oldest + k) % kOpen];
            const __m128i fa = _mm_load_si128(reinterpret_cast<const __m128i*>(f.a)), fb = _mm_load_si128(reinterpret_cast<const __m128i*>(f.b));
            const __m128i same = _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi32(fa, a), _mm_cmpeq_epi32(fb, a)), _mm_or_si128(_mm_cmpeq_epi32(fa, b), _mm_cmpeq_epi32(fb, b)));
            if ((_mm_movemask_ps(_mm_castsi128_ps(same)) & ((1 << f.n) - 1)) == 0) to = (oldest + k) % kOpen;
        }
        if (to < 0) { to = oldest; close(open[to]); oldest = (oldest + 1) % kOpen; }
        Four& f = open[to];
        f.a[f.n] = p.a; f.b[f.n] = p.b; f.mu[f.n] = p.mu; f.stick[f.n] = p.stick; f.carry[f.n] = p.carry;
        if (++f.n == 4) { close(f); if (to == oldest) oldest = (oldest + 1) % kOpen; }
    }
    for (int k = 0; k < kOpen; ++k) if (open[(oldest + k) % kOpen].n) close(open[(oldest + k) % kOpen]);
}

void GrainSim::SolvePairs(int k, float h, bool up)
{
    const __m128 zero = _mm_setzero_ps(), one = _mm_set1_ps(1.f), maxBias = _mm_set1_ps(kPush * h);
    const __m128 scale = _mm_set1_ps(h * h), tiny = _mm_set1_ps(1e-12f);
    // Upwards and downwards in turn, so weight and support both travel through a pile.
    const std::vector<Four>& list = fours[k];
    const size_t n = list.size();
    for (size_t e = 0; e < n; ++e)
    {
        const Four& f = list[up ? e : n - 1 - e];
        Node* a[4];
        Node* b[4];
        for (int c = 0; c < 4; ++c) { const int from = c < f.n ? c : 0; a[c] = &node[f.a[from]]; b[c] = &node[f.b[from]]; }
        __m128 ax = _mm_load_ps(&a[0]->p.x), ay = _mm_load_ps(&a[1]->p.x), az = _mm_load_ps(&a[2]->p.x), ar = _mm_load_ps(&a[3]->p.x);
        __m128 bx = _mm_load_ps(&b[0]->p.x), by = _mm_load_ps(&b[1]->p.x), bz = _mm_load_ps(&b[2]->p.x), br = _mm_load_ps(&b[3]->p.x);
        _MM_TRANSPOSE4_PS(ax, ay, az, ar);
        _MM_TRANSPOSE4_PS(bx, by, bz, br);
        const __m128 dx = _mm_sub_ps(bx, ax), dy = _mm_sub_ps(by, ay), dz = _mm_sub_ps(bz, az), sum = _mm_add_ps(ar, br);
        const __m128 stick = _mm_mul_ps(_mm_load_ps(f.stick), scale);
        const __m128 touch = _mm_mul_ps(sum, _mm_add_ps(one, _mm_and_ps(_mm_cmpgt_ps(stick, zero), _mm_set1_ps(0.10f))));
        const __m128 d2 = _mm_add_ps(_mm_add_ps(_mm_mul_ps(dx, dx), _mm_mul_ps(dy, dy)), _mm_mul_ps(dz, dz));
        __m128 on = _mm_cmplt_ps(d2, _mm_mul_ps(touch, touch));
        if (_mm_movemask_ps(on) == 0) continue;
        __m128 qx = _mm_load_ps(&a[0]->q.x), qy = _mm_load_ps(&a[1]->q.x), qz = _mm_load_ps(&a[2]->q.x), wa = _mm_load_ps(&a[3]->q.x);
        __m128 ox = _mm_load_ps(&b[0]->q.x), oy = _mm_load_ps(&b[1]->q.x), oz = _mm_load_ps(&b[2]->q.x), wb = _mm_load_ps(&b[3]->q.x);
        _MM_TRANSPOSE4_PS(qx, qy, qz, wa);
        _MM_TRANSPOSE4_PS(ox, oy, oz, wb);
        on = _mm_and_ps(on, _mm_cmpgt_ps(_mm_add_ps(wa, wb), zero));
        const __m128 dist = _mm_sqrt_ps(_mm_add_ps(d2, tiny)), inv = _mm_div_ps(one, dist);
        const __m128 nx = _mm_mul_ps(dx, inv), ny = _mm_mul_ps(dy, inv), nz = _mm_mul_ps(dz, inv);
        // Relative movement during this substep: its normal part is cancelled, the rest rubs.
        const __m128 mx = _mm_sub_ps(_mm_sub_ps(bx, ox), _mm_sub_ps(ax, qx)), my = _mm_sub_ps(_mm_sub_ps(by, oy), _mm_sub_ps(ay, qy)), mz = _mm_sub_ps(_mm_sub_ps(bz, oz), _mm_sub_ps(az, qz));
        const __m128 mn = _mm_add_ps(_mm_add_ps(_mm_mul_ps(mx, nx), _mm_mul_ps(my, ny)), _mm_mul_ps(mz, nz)), pen = _mm_sub_ps(sum, dist);
        // Approach is stopped at once and overlap released no faster than kPush.
        // Of that release only as much becomes speed as carries the soil above the contact; the rest moves start and
        // end of the substep alike. All of it as speed would add up from grain to grain, and soil squeezed in front
        // of a blade would fly off at many m/s. At the surface nothing lies above, so nothing is thrown.
        // Grains that part already carry nothing: they get no more speed. Given in every substep all the same, it
        // summed up to a kick of 0.5 m/s in one frame wherever the blade squeezed the soil.
        // Without overlap only cohesion acts, against moving apart. (Reduced mass left out: sizes are close.)
        const __m128 inside = _mm_cmpgt_ps(pen, zero);
        const __m128 pushIn = _mm_min_ps(pen, _mm_sub_ps(maxBias, mn)), pushOut = _mm_sub_ps(zero, _mm_max_ps(mn, zero));
        const __m128 push = _mm_max_ps(_mm_or_ps(_mm_and_ps(inside, pushIn), _mm_andnot_ps(inside, pushOut)), _mm_sub_ps(zero, stick));
        const __m128 tx = _mm_sub_ps(mx, _mm_mul_ps(nx, mn)), ty = _mm_sub_ps(my, _mm_mul_ps(ny, mn)), tz = _mm_sub_ps(mz, _mm_mul_ps(nz, mn));
        const __m128 slip = _mm_sqrt_ps(_mm_add_ps(_mm_add_ps(_mm_add_ps(_mm_mul_ps(tx, tx), _mm_mul_ps(ty, ty)), _mm_mul_ps(tz, tz)), _mm_set1_ps(1e-20f)));
        const __m128 hold = _mm_min_ps(one, _mm_div_ps(_mm_mul_ps(_mm_load_ps(f.mu), _mm_add_ps(_mm_max_ps(push, zero), stick)), slip));
        const __m128 total = _mm_max_ps(_mm_add_ps(wa, wb), tiny);
        const __m128 sa = _mm_and_ps(on, _mm_div_ps(wa, total)), sb = _mm_and_ps(on, _mm_div_ps(wb, total));
        const __m128 apart = _mm_and_ps(inside, _mm_max_ps(zero, _mm_sub_ps(push, _mm_max_ps(zero, _mm_sub_ps(_mm_mul_ps(_mm_load_ps(f.carry), _mm_max_ps(_mm_andnot_ps(_mm_set1_ps(-0.f), nz), _mm_set1_ps(kSideways))), mn)))));
        if (_mm_movemask_ps(_mm_and_ps(on, _mm_cmpgt_ps(apart, zero))))
        {
            const __m128 ma = _mm_mul_ps(apart, sa), mb = _mm_mul_ps(apart, sb);
            qx = _mm_sub_ps(qx, _mm_mul_ps(nx, ma)); qy = _mm_sub_ps(qy, _mm_mul_ps(ny, ma)); qz = _mm_sub_ps(qz, _mm_mul_ps(nz, ma));
            ox = _mm_add_ps(ox, _mm_mul_ps(nx, mb)); oy = _mm_add_ps(oy, _mm_mul_ps(ny, mb)); oz = _mm_add_ps(oz, _mm_mul_ps(nz, mb));
            _MM_TRANSPOSE4_PS(qx, qy, qz, wa);
            _MM_TRANSPOSE4_PS(ox, oy, oz, wb);
            const __m128 qa[4] = {qx, qy, qz, wa}, qb[4] = {ox, oy, oz, wb};
            for (int c = 0; c < f.n; ++c) { _mm_store_ps(&a[c]->q.x, qa[c]); _mm_store_ps(&b[c]->q.x, qb[c]); }
        }
        const __m128 fx = _mm_sub_ps(_mm_mul_ps(nx, push), _mm_mul_ps(tx, hold)), fy = _mm_sub_ps(_mm_mul_ps(ny, push), _mm_mul_ps(ty, hold)), fz = _mm_sub_ps(_mm_mul_ps(nz, push), _mm_mul_ps(tz, hold));
        ax = _mm_sub_ps(ax, _mm_mul_ps(fx, sa)); ay = _mm_sub_ps(ay, _mm_mul_ps(fy, sa)); az = _mm_sub_ps(az, _mm_mul_ps(fz, sa));
        bx = _mm_add_ps(bx, _mm_mul_ps(fx, sb)); by = _mm_add_ps(by, _mm_mul_ps(fy, sb)); bz = _mm_add_ps(bz, _mm_mul_ps(fz, sb));
        _MM_TRANSPOSE4_PS(ax, ay, az, ar);
        _MM_TRANSPOSE4_PS(bx, by, bz, br);
        const __m128 na[4] = {ax, ay, az, ar}, nb[4] = {bx, by, bz, br};
        for (int c = 0; c < f.n; ++c) { _mm_store_ps(&a[c]->p.x, na[c]); _mm_store_ps(&b[c]->p.x, nb[c]); }
        // Weight alone does not wake frozen soil, only something running into it.
        const int frozen = _mm_movemask_ps(_mm_and_ps(on, _mm_cmple_ps(_mm_min_ps(wa, wb), zero)));
        for (int c = 0; frozen && c < f.n; ++c)
        {
            if (!(frozen & (1 << c))) continue;
            Body& hit = body[a[c]->q.w <= 0.f ? f.a[c] : f.b[c]];
            const Vec3 v = body[a[c]->q.w <= 0.f ? f.b[c] : f.a[c]].vel; // of this substep, free of the sweep's own corrections
            const float px = a[c]->p.x - b[c]->p.x, py = a[c]->p.y - b[c]->p.y, pz = a[c]->p.z - b[c]->p.z, away = &hit == &body[f.a[c]] ? 1.f : -1.f;
            const float into = (v.x * px + v.y * py + v.z * pz) * away;
            if (into > 0.f && into * into > Sq(kWakeSpeed) * (px * px + py * py + pz * pz)) hit.wake = 1;
        }
    }
}
void GrainSim::SolveGround(int first, int last, int chunk, float h, bool lastSubstep)
{
    const float maxBias = kPush * h, invH = 1.f / h;
    const int nTools = static_cast<int>(plates.size());
    Vec3* force = nTools ? &chunkForce[size_t(chunk) * nTools] : nullptr;
    const auto nearTool = [&](const Point& p)
    {
        for (int k = 0; k < nTools; ++k)
        {
            const Plate& t0 = plates[k];
            if (p.x > t0.lo.x - kToolNear && p.y > t0.lo.y - kToolNear && p.z > t0.lo.z - kToolNear && p.x < t0.hi.x + kToolNear && p.y < t0.hi.y + kToolNear && p.z < t0.hi.z + kToolNear) return true;
        }
        return false;
    };
    for (int i = first; i < last; ++i)
    {
        Point& p = node[i].p;
        Prev& q = node[i].q;
        Body& b = body[i];
        float nx, ny, nz;
        const float g = Ground(p.x, p.y, nx, ny, nz);
        const float sit = 0.8f * p.r, gap = (p.z - g) * nz; // grains press a little into the ground
        const bool frozen = b.asleep != 0;
        if (frozen)
        {
            // Frozen soil only watches: a tool near it, a hard hit, or its support gone.
            bool wake = wakeAll || b.wake != 0 || (b.grounded && gap > sit + 0.012f);
            wake = wake || nearTool(p);
            if (gap < sit - 0.003f) { p.z += std::min((sit - gap) / nz, maxBias); q.z = p.z; b.grounded = 1; }
            b.still += h;
            b.low = gap < sit + 0.9f * p.r;
            if (wake) { b.asleep = 0; b.wake = 0; b.still = wakeAll ? 0.f : 0.5f * kGrainAsleep; b.anchor = Vec3(p.x, p.y, p.z); q.w = 1.f / (p.r * p.r * p.r); b.vel = Vec3(); }
            continue;
        }
        const float mu = grip[i].mu, cling = grip[i].stick * h * h;
        float mx = p.x - q.x, my = p.y - q.y, mz = p.z - q.z;
        b.grounded = 0;
        if (gap < sit)
        {
            const float mn = mx * nx + my * ny + mz * nz, pen = sit - gap;
            const float push = Clamp(-mn, 0.f, pen), bias = std::min(pen - push, maxBias);
            const float tx = mx - mn * nx, ty = my - mn * ny, tz = mz - mn * nz;
            const float slip = std::sqrt(tx * tx + ty * ty + tz * tz), limit = mu * push + cling;
            const float hold = slip > 1e-9f ? std::min(1.f, limit / slip) : 0.f;
            p.x += (push + bias) * nx - tx * hold;
            p.y += (push + bias) * ny - ty * hold;
            p.z += (push + bias) * nz - tz * hold;
            q.x += bias * nx; q.y += bias * ny; q.z += bias * nz;
            b.grounded = 1;
        }
        else if (gap < sit + 0.2f * p.r) b.grounded = 1;
        for (int k = 0; k < nTools; ++k)
        {
            const Plate& t0 = plates[k];
            if (p.x < t0.lo.x || p.y < t0.lo.y || p.z < t0.lo.z || p.x > t0.hi.x || p.y > t0.hi.y || p.z > t0.hi.z) continue;
            // In the frame of the tool: where the grain is and where it was, so a fast plate cannot pass it.
            const Vec3 l = t0.rotB.Unrotate(Vec3(p.x, p.y, p.z) - t0.posB), l0 = t0.rotA.Unrotate(Vec3(q.x, q.y, q.z) - t0.posA);
            const float at[3] = {l.x, l.y, l.z}, was[3] = {l0.x, l0.y, l0.z}, half[3] = {t0.half.x, t0.half.y, t0.half.z};
            float c[3], n[3], d2 = 0.f;
            for (int e = 0; e < 3; ++e) { c[e] = Clamp(at[e], -half[e], half[e]); n[e] = at[e] - c[e]; d2 += n[e] * n[e]; }
            const int thin = t0.thin;
            const float side = was[thin] >= 0.f ? 1.f : -1.f;
            const bool lateral = std::fabs(at[(thin + 1) % 3]) < half[(thin + 1) % 3] && std::fabs(at[(thin + 2) % 3]) < half[(thin + 2) % 3];
            float pen;
            if (lateral && (d2 <= 0.f || (at[thin] * side < 0.f && std::fabs(was[thin]) > half[thin])))
            {
                n[0] = n[1] = n[2] = 0.f;
                n[thin] = side;
                pen = half[thin] + p.r - at[thin] * side;
            }
            else
            {
                if (d2 <= 0.f || d2 >= p.r * p.r) continue;
                const float d = std::sqrt(d2);
                for (float& e : n) e /= d;
                pen = p.r - d;
            }
            const Vec3 nl(n[0], n[1], n[2]), m = l - l0;
            const float mn = Dot(m, nl), push = Clamp(-mn, 0.f, pen), bias = std::min(pen - push, 6.f * maxBias);
            const Vec3 tan = m - nl * mn;
            const float slip = Length(tan), limit = std::min(mu, kToolMu) * push + 0.5f * cling;
            const float hold = slip > 1e-9f ? std::min(1.f, limit / slip) : 0.f;
            const Vec3 shift = t0.rotB.Rotate(nl * push - tan * hold), out = t0.rotB.Rotate(nl * bias);
            p.x += shift.x + out.x; p.y += shift.y + out.y; p.z += shift.z + out.z;
            q.x += out.x; q.y += out.y; q.z += out.z;
            force[k] -= shift * (b.eq * Soils().density[b.soil] * invH * invH);
        }
        Vec3 v((p.x - q.x) * invH, (p.y - q.y) * invH, (p.z - q.z) * invH);
        float speed = Length(v);
        // Contacts pass on what a tool or a fall has given. Squeezed soil that springs back adds to it from grain to grain:
        // that much is no more than a tremble, or crumbs hop off the crest of a heap before a standing blade.
        const float most = toolSpeed + kSpring + std::sqrt(2.f * kGravity * std::max(0.f, topGrain - p.z));
        if (speed > most)
            if (const float had = Length(b.vel); speed > had)
            {
                v *= std::max(most, had) / speed;
                speed = std::max(most, had);
                p.x = q.x + v.x * h; p.y = q.y + v.y * h; p.z = q.z + v.z * h;
            }
        if (speed > kMaxSpeed) v *= kMaxSpeed / speed;
        // Static friction: supported and hardly moving means not moving.
        else if (speed < kStatic && (held[i] || b.grounded)) { p.x = q.x; p.y = q.y; p.z = q.z; v = Vec3(); }
        // Real grains lock and do not roll freely: slow ones that touch others are braked. Too weak to hold a falling grain.
        else if (speed < kSlow && (held[i] || b.grounded)) v *= 1.f / (1.f + kDrag * h);
        b.vel = v;
        b.still += h;
        const Vec3 now(p.x, p.y, p.z);
        if (wakeAll || LengthSq(now - b.anchor) > Sq(kRestMove * p.r)) { b.anchor = now; b.still = 0.f; }
        if (lastSubstep && b.still > kGrainAsleep && held[i])
        {
            if (nearTool(p)) { b.still = 0.f; continue; }
            b.asleep = 1;
            b.low = gap < sit + 0.9f * p.r;
            b.wake = 0;
            b.vel = Vec3();
            q.w = 0.f;
        }
    }
}

void GrainSim::Solve(int steps)
{
    const double t0 = Now();
    const float h = kGrainStep / kGrainSubsteps;
    const int nTools = static_cast<int>(moving.size()), total = steps * kGrainSubsteps;
    plates.resize(nTools);
    stats.pairs = 0;
    // The fastest corner of all tools: what it has given wears off by friction. And the highest grain, where every fall begins.
    toolSpeed = std::max(0.f, toolSpeed - 0.65f * kGravity * steps * kGrainStep);
    for (const GrainTool& g : moving)
        for (int k = 0; k < 8; ++k)
        {
            const Vec3 c((k & 1 ? 1.f : -1.f) * g.half.x, (k & 2 ? 1.f : -1.f) * g.half.y, (k & 4 ? 1.f : -1.f) * g.half.z);
            toolSpeed = std::max(toolSpeed, Length(g.curr.ToWorld(c) - g.prev.ToWorld(c)) / (std::max(1, steps) * kGrainStep));
        }
    topGrain = -1e9f;
    for (const Node& n : node) topGrain = std::max(topGrain, n.p.z);
    for (int s = 0; s < steps; ++s)
    {
        Sort();
        ++tick;
        const int nTiles = static_cast<int>(tiles.size()), chunks = (nTiles + kChunkTiles - 1) / kChunkTiles;
        crew.Phase(nTiles, [&](int k) { FindPairs(k); });
        if (s == 0)
        {
            chunkForce.assign(size_t(std::max(chunks, 1)) * std::max(nTools, 1), Vec3());
        }
        else if (chunkForce.size() < size_t(chunks) * nTools) chunkForce.resize(size_t(chunks) * nTools, Vec3());
        for (int k = 0; k < nTiles; ++k) stats.pairs += static_cast<int>(pairs[k].size());
        // A frozen grain that lost what carried it falls.
        if ((tick & 7u) == 0) crew.Phase(chunks, [&](int c)
        {
            const int last = std::min((c + 1) * kChunkTiles, nTiles) - 1;
            for (int i = tiles[c * kChunkTiles].first, e = tiles[last].first + tiles[last].count; i < e; ++i)
                if (body[i].asleep && !held[i]) body[i].wake = 1;
        });
        for (int u = 0; u < kGrainSubsteps; ++u)
        {
            const float a0 = float(s * kGrainSubsteps + u) / total, a1 = float(s * kGrainSubsteps + u + 1) / total;
            for (int k = 0; k < nTools; ++k)
            {
                const GrainTool& g = moving[k];
                Plate& p = plates[k];
                p.half = g.half;
                const auto pose = [&g](float a, Vec3& at, Quat& rot)
                {
                    at = g.prev.pos + (g.curr.pos - g.prev.pos) * a;
                    const Quat& r0 = g.prev.rot;
                    Quat r1 = g.curr.rot;
                    if (r0.x * r1.x + r0.y * r1.y + r0.z * r1.z + r0.w * r1.w < 0.f) r1 = Quat(-r1.x, -r1.y, -r1.z, -r1.w);
                    rot = Quat(Lerp(r0.x, r1.x, a), Lerp(r0.y, r1.y, a), Lerp(r0.z, r1.z, a), Lerp(r0.w, r1.w, a));
                    rot.Renormalize();
                };
                pose(a0, p.posA, p.rotA);
                pose(a1, p.posB, p.rotB);
                const Vec3 ex = p.rotB.Rotate(Vec3(g.half.x, 0, 0)), ey = p.rotB.Rotate(Vec3(0, g.half.y, 0)), ez = p.rotB.Rotate(Vec3(0, 0, g.half.z)), go = p.posB - p.posA;
                const Vec3 r(std::fabs(ex.x) + std::fabs(ey.x) + std::fabs(ez.x) + std::fabs(go.x) + 0.10f, std::fabs(ex.y) + std::fabs(ey.y) + std::fabs(ez.y) + std::fabs(go.y) + 0.10f,
                             std::fabs(ex.z) + std::fabs(ey.z) + std::fabs(ez.z) + std::fabs(go.z) + 0.10f);
                p.lo = p.posB - r;
                p.hi = p.posB + r;
                p.thin = g.half.x <= g.half.y && g.half.x <= g.half.z ? 0 : (g.half.y <= g.half.z ? 1 : 2);
            }
            const auto range = [&](int c, int& first, int& last)
            {
                const int k = std::min((c + 1) * kChunkTiles, nTiles) - 1;
                first = tiles[c * kChunkTiles].first;
                last = tiles[k].first + tiles[k].count;
            };
            crew.Phase(chunks, [&](int c)
            {
                int first, last;
                range(c, first, last);
                for (int i = first; i < last; ++i)
                {
                    Point& p = node[i].p;
                    Prev& q = node[i].q;
                    q.x = p.x; q.y = p.y; q.z = p.z;
                    if (body[i].asleep) continue;
                    Vec3& v = body[i].vel;
                    v.z -= kGravity * h;
                    p.x += v.x * h; p.y += v.y * h; p.z += v.z * h;
                }
            });
            for (int w = 0; w < kSweeps; ++w)
                for (const std::vector<int>& c : colour)
                    crew.Phase(static_cast<int>(c.size()), [&](int k) { SolvePairs(c[k], h, (u + w) % 2 == 1); });
            crew.Phase(chunks, [&](int c)
            {
                int first, last;
                range(c, first, last);
                SolveGround(first, last, c, h, u == kGrainSubsteps - 1);
            });
        }
    }
    forces.assign(nTools, Vec3());
    if (steps > 0 && nTools > 0)
        for (size_t k = 0; k < chunkForce.size() / nTools * nTools; ++k) forces[k % nTools] += chunkForce[k] / float(total);
    Publish();
    stats.solveMs = static_cast<float>(Now() - t0);
}

void GrainSim::Publish()
{
    const int n = static_cast<int>(node.size());
    shown.resize(n);
    std::atomic<int> asleep{0};
    crew.Phase((n + 2047) / 2048, [&](int c)
    {
        int count = 0;
        for (int i = c * 2048, e = std::min(n, i + 2048); i < e; ++i)
        {
            const Body& b = body[i];
            shown[i] = {Vec3(node[i].p.x, node[i].p.y, node[i].p.z), b.vel, node[i].p.r, b.moisture, b.still, b.id, static_cast<ESoil>(b.soil)};
            count += b.asleep;
        }
        asleep.fetch_add(count);
    });
    stats.active = n;
    stats.asleep = asleep.load();
}
} // namespace terra
