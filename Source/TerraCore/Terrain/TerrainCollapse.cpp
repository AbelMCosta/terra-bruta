// Slope stability. Only cells that were disturbed (or whose neighbours moved) are in the queue.
#include "TerrainImpl.h"

namespace terra
{
namespace
{
constexpr int kDx[8] = {1, -1, 0, 0, 1, 1, -1, -1};
constexpr int kDy[8] = {0, 0, 1, -1, 1, -1, 1, -1};
constexpr float kDiag[8] = {1.f, 1.f, 1.f, 1.f, 1.41421356f, 1.41421356f, 1.41421356f, 1.41421356f};
// A tall face is weaker than the small sample the soil table describes: fissures (x 0.38) and the
// tension crack behind the crest (Terzaghi, 2.67 / 4).
constexpr float kMassStrength = 0.38f * 0.67f;
constexpr int kReach[4] = {1, 3, 8, 16}; // cells: from one-cell walls to 4 m wide slopes
} // namespace

void Terrain::WakeFar(int i)
{
    const int x = i % g.nx, y = i / g.nx;
    for (int r = 1; r < 4; ++r)
        for (int k = 0; k < 8; ++k)
        {
            const int xx = x + kDx[k] * kReach[r], yy = y + kDy[k] * kReach[r];
            if (xx >= 0 && yy >= 0 && xx < g.nx && yy < g.ny) Push(yy * g.nx + xx);
        }
}

float Terrain::Raised(int i)
{
    raised.resize(g.h.size());
    if (raised[i].round != round) raised[i] = {round, g.h[i]};
    return g.h[i] - raised[i].from;
}

void Terrain::Collapse(int budget)
{
    slabs.erase(std::remove_if(slabs.begin(), slabs.end(), [this](const Slab& s) { return time >= s.until; }), slabs.end());
    fresh.erase(std::remove_if(fresh.begin(), fresh.end(), [this](const Fresh& s) { return time >= s.until; }), fresh.end());
    for (int pass = 0; pass < 2 && budget > 0 && !queue.empty(); ++pass)
    {
        const int n = std::min(budget, static_cast<int>(queue.size()));
        budget -= n;
        working.assign(queue.begin(), queue.begin() + n);
        queue.erase(queue.begin(), queue.begin() + n);
        for (int i : working) queued[i] = 0;
        for (int i : working) CollapseCell(i);
    }
    ++round;
}

void Terrain::CollapseCell(int i)
{
    if (blocked[i]) { Push(i); return; }
    const SoilTable& t = Soils();
    const int x = i % g.nx, y = i / g.nx;
    Column& c = g.col[i];
    float h = g.h[i];
    float loose = LooseHeight(c, g.comp[i]);

    // Loose material runs down everything steeper than its angle of repose.
    if (loose > 1e-4f)
    {
        const int soil = LooseSoil(c);
        const SoilFast& f = t.Get(soil, g.moisture[i]);
        const float comp = g.comp[i];
        // Compacted fill regains cohesion: a rolled embankment stands steeper than a dumped heap.
        const float stand = comp * comp * std::min(2.f * f.cohesion / (t.density[soil] * kGravity), 0.6f);
        float excess[8], sum = 0.f, top = 0.f;
        int to[8];
        for (int k = 0; k < 8; ++k)
        {
            excess[k] = 0.f;
            const int xx = x + kDx[k], yy = y + kDy[k];
            if (xx < 0 || yy < 0 || xx >= g.nx || yy >= g.ny) continue;
            const int j = yy * g.nx + xx;
            if (blocked[j]) continue;
            float e = h - g.h[j] - f.tanRepose * g.cell * kDiag[k] - stand;
            if (e <= 0.f) continue;
            // Under a machine it only trickles in, or it would throw the tracks up: 2 cm a step jacked a dozer over its blade. Mud flows.
            const float room = soil == int(ESoil::Mud) ? e : std::min(kRaise - Raised(j), std::max(RoomUnder(j), 0.005f));
            if (room < e) { e = room; Push(i); }
            if (e <= 0.f) continue;
            to[k] = j;
            excess[k] = e;
            sum += e;
            top = std::max(top, e);
        }
        if (top > 0.004f)
        {
            // Big slides run, the last grains only trickle: a disturbed slope stays alive for a moment.
            float move = std::min(loose, Lerp(0.12f, 0.45f, Smooth01(top / 0.12f)) * top);
            for (const Fresh& s : fresh)
            {
                const float px = g.origin.x + x * g.cell, py = g.origin.y + y * g.cell;
                if (px > s.x0 && px < s.x1 && py > s.y0 && py < s.y1) move = std::min(move, 0.004f);
            }
            const float share = move / loose;
            if (move > 0.004f)
            {
                Vec3 down;
                for (int q = 0; q < 8; ++q) down += Vec3(float(kDx[q]), float(kDy[q]), 0.f) * (excess[q] / (sum * kDiag[q]));
                Report(SoilEvent::Slide, Vec3(g.origin.x + x * g.cell, g.origin.y + y * g.cell, h), down * 1.2f, 0.5f * g.cell, move / t.swell[soil] * g.cell * g.cell, soil, g.moisture[i]);
            }
            const Column src = c; // amounts before the move
            const float moist = g.moisture[i];
            for (int k = 0; k < kLooseSoils; ++k)
            {
                if (src.loose[k] <= 0.f) continue;
                const float eq = share >= 0.9999f ? src.loose[k] : src.loose[k] * share;
                c.loose[k] -= eq;
                if (c.loose[k] <= 0.f) { c.loose[k] = 0.f; c.looseSoil[k] = kNoSoil; }
                for (int q = 0; q < 8; ++q)
                    if (excess[q] > 0.f) AddLooseOne(to[q], src.looseSoil[k], eq * excess[q] / sum, moist);
            }
            for (int q = 0; q < 8; ++q) if (excess[q] > 0.f) Refresh(to[q]);
            if (LooseSum(c) <= 0.f) g.comp[i] = 0.5f;
            Refresh(i);
            h = g.h[i];
            loose = LooseHeight(c, g.comp[i]);
        }
    }

    // Undisturbed ground: Culmann's critical height for a slope of angle beta,
    // Hc = 4c/gamma * sin(beta) cos(phi) / (1 - cos(beta - phi)).
    float thick = 0.f;
    int first = -1;
    for (int k = 0; k < kBankLayers; ++k)
    {
        if (c.bank[k] <= 0.f) continue;
        if (t.hard[c.bankSoil[k]]) break;
        if (first < 0) first = k;
        thick += c.bank[k];
    }
    if (first < 0 || thick < 0.02f || loose > 0.6f) return;
    // Mean strength of the whole ground; for sand and gravel only of what the face cuts through, because
    // clay below its foot holds no loose grains up.
    const bool grainy = t.granular[c.bankSoil[first]];
    float cohesion = 0.f, tanPhi = 0.f, density = 0.f;
    const auto strength = [&](float height, float moist)
    {
        cohesion = tanPhi = density = 0.f;
        float left = grainy ? Clamp(height, 0.02f, thick) : thick, sum = 0.f;
        for (int k = first; k < kBankLayers && left > 0.f; ++k)
        {
            if (c.bank[k] <= 0.f) continue;
            const float part = std::min(left, c.bank[k]);
            const SoilFast& f = t.Get(c.bankSoil[k], moist);
            cohesion += f.cohesion * part;
            tanPhi += f.tanPhi * part;
            density += t.density[c.bankSoil[k]] * part;
            left -= part;
            sum += part;
        }
        cohesion /= sum;
        tanPhi /= sum;
        density /= sum;
    };
    const float px = g.origin.x + x * g.cell, py = g.origin.y + y * g.cell;
    bool cohesive = false; // the intact soil of the worst face
    bool inSlab = false, cracking = false;
    for (const Slab& s : slabs)
        if (time < s.until && (px - s.x) * (px - s.x) + (py - s.y) * (py - s.y) < s.radius * s.radius) (time < s.from ? cracking : inSlab) = true;
    const float over = grainy ? loose : 0.f; // a heap does not make a face without cohesion any steeper
    const float whole = kMassStrength * (inSlab ? 0.45f : 1.f); // cracked: the neighbours no longer support it
    float fail = 0.f, face = 0.f, load = 1.f;
    int toX = 0, toY = 0;
    // The strength is only needed where the face is steeper than the weakest layer would allow, and in soil with binder it
    // is the same for every direction. The margin keeps the rounding of the mean out of the decision.
    float least = 1e9f;
    for (int k = first; k < kBankLayers; ++k) if (c.bank[k] > 0.f) least = std::min(least, t.Get(c.bankSoil[k], g.moisture[i]).tanPhi);
    least *= 0.999f;
    if (!grainy) strength(0.f, g.moisture[i]);
    for (int r = 0; r < 4; ++r)
        for (int k = 0; k < 8; ++k)
        {
            const int xx = x + kDx[k] * kReach[r], yy = y + kDy[k] * kReach[r];
            if (xx < 0 || yy < 0 || xx >= g.nx || yy >= g.ny) continue;
            const int j = yy * g.nx + xx;
            const float dist = g.cell * kDiag[k] * kReach[r], drop = h - over - g.h[j];
            if (drop <= 0.1f * dist + 0.02f) continue; // flatter than any soil fails
            if (drop <= least * dist + 0.02f) continue;
            // Damp grains hold together, wet ones do not: with its foot in the water the face has nothing to stand on.
            if (grainy) strength(drop, g.water[j] > 0.02f ? 1.f : g.moisture[i]);
            if (drop <= tanPhi * dist + 0.02f) continue;
            const float cosPhi = 1.f / std::sqrt(1.f + tanPhi * tanPhi), sinPhi = tanPhi * cosPhi;
            const float hyp = std::sqrt(dist * dist + drop * drop);
            const float sinB = drop / hyp, cosB = dist / hyp;
            const float critical = 4.f * whole * cohesion / (density * kGravity) * sinB * cosPhi / std::max(1e-4f, 1.f - (cosB * cosPhi + sinB * sinPhi));
            const float height = std::min(drop, thick + loose);
            const float f = std::min(0.3f * (drop - tanPhi * dist), height);
            if (height > critical && f > fail) { cohesive = cohesion > 2500.f; fail = f; face = height; load = height / std::max(critical, 0.01f); toX = kDx[k]; toY = kDy[k]; }
        }
    if (fail <= 0.004f) return;
    if (cohesive && !inSlab)
    {
        // The crack opens first: a barely overloaded face holds for a second or more.
        if (cracking) { Push(i); return; }
        if (slabs.size() < 32)
        {
            const double from = time + Lerp(1.5f, 0.2f, Clamp((load - 1.f) / 0.5f, 0.f, 1.f));
            const Slab s{px, py, Clamp(0.4f + 0.35f * face, 0.5f, 2.f), from + 0.6, from};
            slabs.push_back(s);
            ForDisc(Vec3(px, py, 0.f), s.radius, [&](int j, float) { Push(j); });
            return;
        }
    }
    // The failed slab breaks up into loose soil and pieces that fall down the face.
    float slab = std::min(fail, 0.3f);
    for (int k = first; k < kBankLayers && slab > 0.f; ++k)
    {
        if (c.bank[k] <= 0.f) continue;
        if (t.hard[c.bankSoil[k]]) break;
        const float eq = std::min(slab, c.bank[k]);
        c.bank[k] -= eq;
        slab -= eq;
        const int s = c.bankSoil[k];
        const float area = g.cell * g.cell, moist = g.moisture[i];
        const Vec3 at(px + toX * 0.6f * g.cell, py + toY * 0.6f * g.cell, h), out(toX * 0.9f, toY * 0.9f, 0.f);
        Mix m;
        m.Add(s, eq * area);
        Report(SoilEvent::Slide, at, out, 0.5f * g.cell, eq * area, s, moist);
        Shed(m, 0.5f, nullptr, at, out, 0.4f * g.cell, moist);
        AddLooseOne(i, s, m.eq[s] / area, moist);
    }
    if (g.grass[i] > 60) g.grass[i] = 60;
    Refresh(i);
    WakeFar(i);
}
} // namespace terra