// Everything that moves soil on request: cutting, dumping, compaction, slip, rock breaking, clods.
#include "GrainSim.h"

namespace terra
{
namespace
{
float ClodVolume(float r) { return 4.f / 3.f * kPi * r * r * r; }
int Dominant(const Mix& m)
{
    int best = 0;
    for (int s = 1; s < kSoilCount; ++s) if (m.eq[s] > m.eq[best]) best = s;
    return best;
}
} // namespace

float Terrain::TakeTop(int i, float height, bool cutRock, Mix& out, bool& hitRock)
{
    if (height <= 0.f) return 0.f;
    const SoilTable& t = Soils();
    Column& c = g.col[i];
    float rem = height;
    const float loose = LooseHeight(c, g.comp[i]);
    if (loose > 0.f)
    {
        const float take = std::min(loose, rem);
        const bool all = loose - take < 1e-5f;
        for (int k = 0; k < kLooseSoils; ++k)
        {
            if (c.loose[k] <= 0.f) continue;
            const float eq = all ? c.loose[k] : c.loose[k] * (take / loose);
            out.Add(c.looseSoil[k], eq);
            c.loose[k] -= eq;
            if (all) { c.loose[k] = 0.f; c.looseSoil[k] = kNoSoil; }
        }
        rem = all ? rem - loose : 0.f;
    }
    if (rem > 1e-5f)
    {
        bool stopped = false;
        for (int k = 0; k < kBankLayers && rem > 1e-5f; ++k)
        {
            if (c.bank[k] <= 0.f) continue;
            if (t.hard[c.bankSoil[k]] && !cutRock) { hitRock = stopped = true; break; }
            const float eq = c.bank[k] - rem < 1e-5f ? c.bank[k] : rem;
            out.Add(c.bankSoil[k], eq);
            c.bank[k] -= eq;
            rem = std::max(0.f, rem - eq);
            g.comp[i] = 0.5f; // freshly exposed undisturbed soil
        }
        if (!stopped && rem > 1e-5f)
        {
            if (cutRock)
            {
                const int bedrock = static_cast<int>(ESoil::Bedrock), rubble = static_cast<int>(GetSoilModel().material[bedrock].breaksInto);
                out.Add(rubble, rem * t.density[bedrock] / t.density[rubble]);
                c.rock -= rem;
                rem = 0.f;
            }
            else hitRock = true;
            g.comp[i] = 1.f;
        }
    }
    const float removed = height - rem;
    if (removed > 0.02f) g.grass[i] = 0;
    return removed;
}

// Puts eq m of a soil on a column, as loose material.
void LayLoose(Column& c, int soil, float eq)
{
    const SoilTable& t = Soils();
    int slot = -1;
    for (int k = 0; k < kLooseSoils && slot < 0; ++k) if (c.loose[k] > 0.f && c.looseSoil[k] == soil) slot = k;
    for (int k = 0; k < kLooseSoils && slot < 0; ++k) if (c.loose[k] <= 0.f) { slot = k; c.loose[k] = 0.f; }
    float add = eq;
    if (slot < 0)
    {
        // More materials than a column holds: the smallest share is absorbed by the largest, keeping mass.
        int small = 0, big = 0;
        for (int k = 1; k < kLooseSoils; ++k) { if (c.loose[k] < c.loose[small]) small = k; if (c.loose[k] >= c.loose[big]) big = k; }
        if (c.loose[small] < eq)
        {
            c.loose[big] += c.loose[small] * t.density[c.looseSoil[small]] / t.density[c.looseSoil[big]];
            c.loose[small] = 0.f;
            slot = small;
        }
        else
        {
            slot = big;
            add = eq * t.density[soil] / t.density[c.looseSoil[big]];
            soil = c.looseSoil[big];
        }
    }
    c.looseSoil[slot] = static_cast<uint8_t>(soil);
    c.loose[slot] += add;
}

void Terrain::AddLooseOne(int i, int soil, float eq, float moist)
{
    Raised(i); // remembers how high it was before: what comes later in this step counts from there
    if (eq <= 0.f) return;
    Column& c = g.col[i];
    if (undo) undo->push_back({i, c, g.comp[i], g.moisture[i], g.water[i], g.grass[i], g.touched[i]});
    const float before = LooseSum(c);
    LayLoose(c, soil, eq);
    // Fresh material is loose; a thin sprinkle keeps the firmness of the soil below. Bare rock has none to give.
    float bed = before;
    for (float b : c.bank) bed += b;
    const float firm = bed > 0.f ? before + 0.1f : 0.f;
    g.comp[i] *= firm / (firm + eq);
    // Only the water of the top soil is counted; what arriving soil brings along or hides comes from or goes to the depth.
    float damp = (g.moisture[i] * (0.05f + before) + moist * eq) / (0.05f + before + eq);
    if (const float dry = (g.moisture[i] - damp) * kSoilStorage; dry > 0.f && g.water[i] > dry + 0.01f)
    {
        g.water[i] -= dry; // falls into water: soaked at once
        waterLost += double(dry) * g.cell * g.cell;
        damp = g.moisture[i];
    }
    waterLost -= (double(damp) - g.moisture[i]) * kSoilStorage * g.cell * g.cell;
    g.moisture[i] = damp;
    WearGrass(i, eq * 1700.f); // 15 cm bury the grass
}

// Stochastic rounding: most changes in one step are far smaller than one grey level.
void Terrain::WearGrass(int i, float amount)
{
    if (g.grass[i] == 0 || amount <= 0.f) return;
    g.grass[i] = static_cast<uint8_t>(Clamp(g.grass[i] - amount + Random(), 0.f, 255.f));
}

void Terrain::AddLoose(int i, const Mix& m, float moist)
{
    for (int s = 0; s < kSoilCount; ++s) AddLooseOne(i, s, m.eq[s], moist);
}

EdgeResult Terrain::CutEdge(const EdgeStroke& st)
{
    EdgeResult r;
    const float ex = st.currB.x - st.currA.x, ey = st.currB.y - st.currA.y;
    const float len = std::sqrt(ex * ex + ey * ey);
    if (len < 0.05f || !(st.faceHeight > 0.f)) return r;
    const float ux = ex / len, uy = ey / len;
    const Vec3 travel = ((st.currA + st.currB) - (st.prevA + st.prevB)) * 0.5f;
    // Horizontal push direction: the edge normal on the side the face looks at.
    float fx = -uy, fy = ux;
    float side = fx * st.facing.x + fy * st.facing.y;
    if (std::fabs(side) < 0.1f) side = fx * travel.x + fy * travel.y; // face pointing straight down
    if (side < 0.f) { fx = -fx; fy = -fy; }
    const float advance = travel.x * fx + travel.y * fy;
    const bool backward = advance < -1e-5f;
    const float area = g.cell * g.cell;
    const SoilTable& t = Soils();

    // The blade body occupies a strip behind the edge. It is wider than a cell diagonal, so no cell
    // is missed between substeps and the heap cannot leak back through the blade.
    const float band = 1.45f * g.cell + std::min(std::fabs(advance), 3.f);
    const float minX = std::min(st.currA.x, st.currB.x) - std::fabs(fx) * band, maxX = std::max(st.currA.x, st.currB.x) + std::fabs(fx) * band;
    const float minY = std::min(st.currA.y, st.currB.y) - std::fabs(fy) * band, maxY = std::max(st.currA.y, st.currB.y) + std::fabs(fy) * band;
    const int x0 = static_cast<int>(Clamp(std::ceil((minX - g.origin.x) / g.cell), 0.f, float(g.nx)));
    const int x1 = static_cast<int>(Clamp(std::floor((maxX - g.origin.x) / g.cell), -1.f, float(g.nx - 1)));
    const int y0 = static_cast<int>(Clamp(std::ceil((minY - g.origin.y) / g.cell), 0.f, float(g.ny)));
    const int y1 = static_cast<int>(Clamp(std::floor((maxY - g.origin.y) / g.cell), -1.f, float(g.ny - 1)));

    const uint8_t mark = MarkAngle(travel.x, travel.y);
    float room = backward ? 0.f : std::max(0.f, st.capacity);
    float pickedMoist = 0.f, pickedTotal = 0.f;
    Vec3 toolVel = travel / kToolDt;
    const float toolSpeed = std::min(Length(toolVel), 6.f);
    toolVel = Normalize(toolVel, Vec3()) * toolSpeed;
    if (!backward)
    {
        const float before = room;
        SweepClods(st, Vec3(fx, fy, 0.f), band, toolVel, room, r.picked, pickedMoist);
        pickedTotal += before - room;
        if (grains && room > 0.f)
        {
            SoilLoad got;
            const float v = grains->Scoop(st, Vec3(fx, fy, 0.f), band, room, got);
            for (int s = 0; s < kSoilCount; ++s) r.picked.volume[s] += got.volume[s];
            room -= v;
            pickedTotal += v;
            pickedMoist += got.moisture * v;
        }
    }
    if (grains && !backward && advance > 0.f && room <= 0.f) grains->LoosenAhead(st, Vec3(fx, fy, 0.f));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            const float px = g.origin.x + x * g.cell, py = g.origin.y + y * g.cell;
            const float dx = px - st.currA.x, dy = py - st.currA.y;
            const float sd = dx * fx + dy * fy, along = (dx * ux + dy * uy) / len;
            if (sd > 0.f || sd < -band || along < 0.f || along > 1.f) continue;
            const int i = y * g.nx + x;
            const float z = Lerp(st.currA.z, st.currB.z, along);
            if (z < g.h[i] + 0.1f && !blocked[i]) { blocked[i] = 1; blockedCells.push_back(i); }
            float above = g.h[i] - z;
            // Drawn back a little, as a stalled machine rocks: what the edge has not crossed yet stays where it is.
            if (backward && grains && st.capacity <= 0.f && -sd < g.cell) continue;
            if (above >= 0.002f && grains && !backward && room <= 0.f)
            {
                // A cell comes loose while the edge crosses it, not all at once: evenly over the width of the cell.
                const float gone = -sd / g.cell, before = gone - std::max(advance, 0.f) / g.cell;
                if (gone < 1.f) above *= 1.f - (1.f - gone) / (1.f - std::max(before, 0.f));
                if (above < 0.002f) continue;
            }
            if (above < 0.002f)
            {
                if (grains && !backward && above < -0.001f && above > -0.15f) grains->Smear(i, z, Vec3(fx, fy, 0.f));
                continue;
            }

            Mix m;
            const float moist = g.moisture[i];
            const float bankBefore = BankTop(g.col[i]);
            const float removed = TakeTop(i, std::min(above, st.faceHeight), st.canCutRock, m, r.blockedByRock);
            if (removed <= 0.f) continue;
            g.dir[i] = mark;
            const float bankCut = bankBefore - BankTop(g.col[i]);

            const int stone = static_cast<int>(ESoil::Gravel);
            if (g.stony[i] && bankCut > 0.f && m.eq[stone] > 0.f)
            {
                // Stony ground: part of its stones comes out whole. The tool picks them up like any other piece.
                static const GrainMix kWhole = {1.f, 0.f, 0.f, 0.f};
                Mix whole;
                whole.Add(stone, m.eq[stone] * area);
                Shed(whole, 0.4f, &kWhole, Vec3(px + fx * 0.3f, py + fy * 0.3f, std::max(HeightAt(px + fx * 0.3f, py + fy * 0.3f), z)),
                     Vec3(toolVel.x, toolVel.y, 0.5f), 0.5f * g.cell, moist);
                m.eq[stone] = whole.eq[stone] / area;
            }
            if (room > 0.f)
            {
                float loose = 0.f;
                for (int s = 0; s < kSoilCount; ++s) loose += m.eq[s] * area * t.swell[s];
                const float f = loose > room ? room / loose : 1.f;
                for (int s = 0; s < kSoilCount; ++s)
                {
                    r.picked.volume[s] += m.eq[s] * area * t.swell[s] * f;
                    m.eq[s] = f >= 1.f ? 0.f : m.eq[s] * (1.f - f);
                }
                room -= loose * f;
                pickedTotal += loose * f;
                pickedMoist += moist * loose * f;
            }
            // Undisturbed ground breaks up at the edge; a heap that is pushed along only churns.
            const float bankPart = Clamp(bankCut / removed, 0.f, 1.f);
            const float share = 0.45f * bankPart + 0.05f * (1.f - bankPart);
            float moved = 0.f;
            for (int s = 0; s < kSoilCount; ++s) { m.eq[s] *= area; moved += m.eq[s]; }
            if (moved > 0.f)
            {
                // Pieces ride up the face with the tool's motion and tumble forward off the heap.
                const float hAhead = HeightAt(px + fx * 0.35f, py + fy * 0.35f);
                const Vec3 at(px + fx * 0.35f, py + fy * 0.35f, std::max(hAhead, z));
                const float lift = 0.5f + 0.5f * toolSpeed;
                const Vec3 out(toolVel.x + fx * 0.4f, toolVel.y + fy * 0.4f, std::max(0.f, toolVel.z) + lift);
                Report(SoilEvent::Cut, at, out, 0.5f * g.cell, moved * (0.25f + 0.75f * bankPart), Dominant(m), moist);
                if (grains && grains->HasRoom())
                {
                    // Loose in front of the face, where the ground was.
                    const float s = backward ? -1.f : 1.f, off = (backward ? -sd - band : -sd) + 0.08f, half = 0.5f * std::max(std::fabs(ux), std::fabs(uy)) * g.cell;
                    const Vec3 c(px + fx * s * std::fabs(off), py + fy * s * std::fabs(off), z);
                    const Vec3 d(0.08f * std::fabs(fx) + half * std::fabs(ux), 0.08f * std::fabs(fy) + half * std::fabs(uy), 0.f);
                    grains->Loosen(m, moist, c - d + Vec3(0.f, 0.f, 0.02f), c + d + Vec3(0.f, 0.f, std::max(removed, 0.12f)), Vec3(toolVel.x, toolVel.y, std::max(0.f, toolVel.z)) * 0.8f);
                }
                else Shed(m, share, nullptr, at, out, 0.5f * g.cell, moist);
            }
            for (float& e : m.eq) e /= area;
            // Heap just in front of the face, further out once the face is covered.
            const float sign = backward ? -1.f : 1.f;
            float reach = backward ? sd + band + 0.75f * g.cell : -sd + 0.9f * g.cell;
            int dest = CellAt(px + sign * fx * reach, py + sign * fy * reach);
            for (int k = 0; k < 6 && g.h[dest] > z + st.faceHeight; ++k)
            {
                reach += g.cell;
                dest = CellAt(px + sign * fx * reach, py + sign * fy * reach);
            }
            // No grains left for it: a thick bite runs down to the lowest places around, a little at a time, instead of
            // standing up as a tower.
            float bite = 0.f;
            for (const float e : m.eq) bite += e;
            const int parts = grains || st.capacity > 0.f ? std::min(40, 1 + static_cast<int>(bite / 0.04f)) : 1;
            for (float& e : m.eq) e /= float(parts);
            const Vec3 near(px + sign * fx * reach, py + sign * fy * reach, 0.f);
            for (int part = 0; part < parts; ++part)
            {
                // The lowest one that has not had its share in this step, then any other, a place under a machine last.
                const auto rank = [&](int j) { return RoomUnder(j) <= 0.f ? 2 : Raised(j) < kRaise ? 0 : 1; };
                int best = rank(dest);
                if (parts > 1) ForDisc(near, 1.8f, [&](int j, float)
                {
                    const float jx = g.origin.x + (j % g.nx) * g.cell - st.currA.x, jy = g.origin.y + (j / g.nx) * g.cell - st.currA.y;
                    if (blocked[j] || sign * (jx * fx + jy * fy) <= (backward ? band : 0.f)) return;
                    if (best == 0 && g.h[j] >= g.h[dest]) return; // cannot win: spares the look at every machine
                    const int own = rank(j);
                    if (own < best || (own == best && g.h[j] < g.h[dest])) { dest = j; best = own; }
                });
                AddLoose(dest, m, moist);
                Refresh(dest);
            }
            Refresh(i);
            Refresh(dest);
            WakeFar(i);
        }
    if (grains && !backward && advance > 0.f) grains->Scrape(st, Vec3(fx, fy, 0.f), advance + 0.05f, Vec3(toolVel.x, toolVel.y, 0.f));
    if (pickedTotal > 0.f) r.picked.moisture = pickedMoist / pickedTotal;

    // Loads on the tool, measured just ahead of the edge so they vary smoothly between substeps.
    const float dirSign = backward ? -1.f : 1.f;
    const float start = backward ? band + 0.5f * g.cell : 0.6f * g.cell;
    const int n = std::max(1, static_cast<int>(len / g.cell + 0.5f));
    float moist = 0.f;
    int bankVotes[kSoilCount] = {};
    for (int k = 0; k < n; ++k)
    {
        const float a = (k + 0.5f) / n;
        const Vec3 p = st.currA + (st.currB - st.currA) * a;
        // Loose soil resists like ground as far as it is shut in: up to the level it still has beyond any heap.
        // Without this an edge a metre deep in fill or in a long heap met no more than a heap sliding on a floor.
        float level = -1e9f;
        if (!backward && st.capacity <= 0.f)
        {
            constexpr float kBeyond = 3.f; // m, further than the heap of a full blade reaches
            level = 1e9f;
            for (float d = start; d < kBeyond; d += g.cell)
            {
                const float px = p.x + fx * d, py = p.y + fy * d;
                level = std::min(level, HeightAt(px, py) + (grains ? grains->HeapAt(px, py) : 0.f));
            }
        }
        for (int j = 0; j < 9; ++j)
        {
            const float d = dirSign * (start + j * g.cell);
            const float px = p.x + fx * d, py = p.y + fy * d;
            const int i = CellAt(px, py);
            const float solid = BankTop(g.col[i]), bank = std::max(solid, level);
            const float above = grains ? grains->HeapAt(px, py) : 0.f; // the part of the heap that moves as grains
            const float heap = std::max(0.f, g.h[i] + above - std::max(bank, p.z));
            if (j == 0)
            {
                const float hs = HeightAt(px, py) + above, bs = std::min(hs, bank);
                const float cut = Clamp(bs - p.z, 0.f, st.faceHeight);
                r.cutDepth += cut / n;
                r.surcharge += Clamp(hs - std::max(bs, p.z), 0.f, st.faceHeight) / n;
                moist += g.moisture[i] / n;
                ++bankVotes[cut > 0.01f && solid > p.z + 0.01f ? TopBankSoil(g.col[i]) : SurfaceSoil(g.col[i])];
            }
            if (heap < 0.02f) break;
            r.pushedVolume += heap * g.cell * len / n;
        }
    }
    r.moisture = moist;
    int best = 0;
    for (int s = 1; s < kSoilCount; ++s) if (bankVotes[s] > bankVotes[best]) best = s;
    r.soil = static_cast<ESoil>(best);
    return r;
}

void Terrain::Spread(const Vec3& pos, float radius, const Mix& volumes, float moist)
{
    radius = std::max(radius, 0.05f);
    const float area = g.cell * g.cell;
    float sum = 0.f;
    const auto weight = [radius](float d) { return 1.f - 0.7f * d / radius; };
    ForDisc(pos, radius, [&](int, float d) { sum += weight(d); });
    ForDisc(pos, radius, [&](int i, float d)
    {
        const float f = weight(d) / (sum * area);
        for (int s = 0; s < kSoilCount; ++s) AddLooseOne(i, s, volumes.eq[s] * f, moist);
        Refresh(i);
    });
}

void Terrain::SpreadThin(const Vec3& pos, const Mix& volumes, float moist)
{
    // As wide as it takes to lie no thicker than a few centimetres.
    constexpr float kThick = 0.03f;
    float loose = 0.f;
    for (int s = 0; s < kSoilCount; ++s) loose += volumes.eq[s] * Soils().swell[s];
    if (loose > 0.f) Spread(pos, std::max(g.cell, std::sqrt(loose / (kPi * kThick))), volumes, moist);
}

void Terrain::Deposit(const Vec3& pos, float radius, const SoilLoad& load) { PourFrom(pos, radius, Vec3(), load); }

void Terrain::PourFrom(const Vec3& pos, float radius, const Vec3& vel, const SoilLoad& load)
{
    const SoilTable& t = Soils();
    Mix m;
    for (int s = 0; s < kSoilCount; ++s)
        if (load.volume[s] > 0.f) m.Add(s, load.volume[s] / t.swell[s]);
    if (!m.any) return;
    // Material falling from a bucket or bed: part of the stream is visible as clods.
    const float fall = pos.z - HeightAt(pos.x, pos.y);
    float total = 0.f;
    for (float e : m.eq) total += e;
    const Vec3 pour(0.f, 0.f, -0.5f);
    Report(SoilEvent::Dump, pos, pour, radius, total, Dominant(m), load.moisture);
    if (grains)
    {
        const float left = 1.f - grains->Dump(pos, radius * 0.7f, vel, m, load.moisture);
        if (left <= 0.f) return;
        for (float& e : m.eq) e *= left;
    }
    // The coarse part falls and rolls as pieces, the fine part builds the cone.
    Shed(m, fall > 0.3f ? 0.7f : 0.15f, nullptr, fall > 0.f ? pos : Vec3(pos.x, pos.y, pos.z - fall), pour, radius * 0.7f, load.moisture);    Spread(pos, radius, m, load.moisture);
}

float Terrain::Compact(const Vec3& pos, float radius, float pressurePa, float dt) { return Press(pos, radius, pressurePa, pressurePa, dt); }

float VibrateSoil(ITerrain& t, const Vec3& pos, float radius, float pressurePa, float blowPa, float dt)
{
    return static_cast<Terrain&>(t).Press(pos, radius, pressurePa, std::max(pressurePa, blowPa), dt);
}

// How high soil may be heaped beside a wheel: over the soil under it, and over the ground around. A machine that churns on one
// spot climbs its own heap: measured from the wheel alone, the heap grew with it.
static float RimTop(const Terrain& t, const Vec3& pos, float radius, float under, float rim)
{
    constexpr float kOver = 0.25f, kFar = 2.f; // m
    float around = 0.f;
    for (int k = 0; k < 8; ++k) around += 0.125f * t.HeightAt(pos.x + (radius + kFar) * std::cos(0.25f * kPi * k), pos.y + (radius + kFar) * std::sin(0.25f * kPi * k));
    return std::min(under + rim, around + kOver);
}

float Terrain::Press(const Vec3& pos, float radius, float pressurePa, float packPa, float dt)
{
    if (!(pressurePa > 0.f) || !(dt > 0.f)) return 0.f;
    if (!clods.empty()) PressClods(pos, radius);
    if (grains) grains->Press(pos, radius);
    int in[256], ring[256];
    int nIn = 0, nRing = 0;
    float meanIn = 0.f, meanRing = 0.f;
    ForDisc(pos, radius, [&](int i, float) { if (nIn < 256) { in[nIn++] = i; meanIn += g.h[i]; } });
    ForDisc(pos, radius + 2.f * g.cell, [&](int i, float d) { if (d > radius && nRing < 256) { ring[nRing++] = i; meanRing += g.h[i]; } });
    meanIn /= nIn;
    meanRing = nRing ? meanRing / nRing : meanIn;

    const SoilTable& t = Soils();
    const int centre = CellAt(pos.x, pos.y);
    const float kPaP = pressurePa * 0.001f;
    // One pass only flattens it; about ten passes of a loaded truck wear a bare track.
    const float dGrass = 255.f * dt * 0.05f * std::min(kPaP / 100.f, 3.f);
    const int soil = SurfaceSoil(g.col[centre]);
    const SoilMaterial& mat = GetSoilModel().material[soil];
    const float moist = g.moisture[centre], wet = Smooth01((moist - mat.plasticLimit) / (1.f - mat.plasticLimit));
    for (int k = 0; k < nIn; ++k) WearGrass(in[k], dGrass);
    if (t.hard[soil]) return 0.f;

    // Bekker: p = (kc/b + kphi) z^n. The rut depth relative to its surroundings is the memory.
    const SoilFast& f = t.Get(soil, moist);
    const float comp = g.comp[centre];
    const float stiff = 1.f + mat.rutDense * comp * comp * (1.f - mat.rutWet * wet);
    const float k = (f.kc / std::max(2.f * radius, 0.1f) + f.kphi) * stiff;
    const float zEq = std::min(std::pow(kPaP / k, f.invN), 0.6f);
    const float rut = std::max(0.f, meanRing - meanIn);
    float sink = std::max(0.f, zEq - rut) * (1.f - std::exp(-12.f * dt));
    // Every new pass adds permanent strain, less and less towards a limit; a parked wheel does not.
    // Ground compacted harder than this load can do (a rolled haul road) no longer gives way.
    Contact& load = contacts[centre % kContacts];
    if (load.cell != centre || time - load.last > 0.4) { load.cell = centre; load.held = 0.f; }
    load.last = time;
    load.held += dt;
    const float kRef = (f.kc / std::max(2.f * radius, 0.1f) + f.kphi) * (2.f - mat.rutWet * wet);
    const float limitDepth = std::min((3.f - wet) * std::pow(kPaP / kRef, f.invN), 0.6f) * Clamp((1.f - comp) / 0.2f, 0.f, 1.f);
    sink += std::max(0.f, limitDepth - std::max(rut, zEq)) * 0.6f * std::exp(-load.held / 0.25f) * dt;
    // Wet soil cannot expel its water in one pass, so it ruts instead of densifying.
    const float target = PackedCompaction(static_cast<ESoil>(soil), moist, packPa);
    // Shaken grains lose their friction for a moment and settle closer much sooner than under a dead weight.
    constexpr float kPackRate = 4.f, kShakenRate = 10.f; // 1/s
    const float pack = 1.f - std::exp(-(packPa > pressurePa ? kShakenRate : kPackRate) * dt);

    // Squeezed soil goes where it is free to rise, not onto what already stands high beside the wheel; with high ground all
    // around it has nowhere to go. Spread evenly, soaked clay that kept flowing back under a stuck wheel grew into pyramids.
    constexpr float kRim = 0.6f; // m above the soil under the wheel
    const float top = RimTop(*this, pos, radius, meanIn, kRim);
    float open[256], space = 0.f;
    for (int n = 0; n < nRing; ++n) space += open[n] = Clamp((top - g.h[ring[n]]) / 0.15f, 0.f, 1.f);
    const float give = std::min(1.f, 4.f * space / std::max(1, nRing));

    Mix moved;
    bool rockHit = false;
    float after = 0.f;

    for (int n = 0; n < nIn; ++n)
    {
        const int i = in[n];
        const float h0 = g.h[i];
        float c = g.comp[i];
        const float packed = c + std::max(0.f, target - c) * pack;
        if (static_cast<int>(packed * 20.f) != static_cast<int>(c * 20.f)) MarkDirty(i % g.nx, i / g.nx);
        g.comp[i] = packed;
        const float hPacked = ColumnHeight(g.col[i], packed);
        // High spots under the contact patch carry more load: the rut bottom ends up flat.
        const float want = nRing ? give * sink + 0.3f * pack * Clamp(h0 - meanIn, -0.1f, 0.1f) : 0.f;
        const float push = want - (h0 - hPacked);
        if (push > 5e-5f) { TakeTop(i, push, false, moved, rockHit); g.comp[i] = std::max(g.comp[i], packed); }
        const float h1 = ColumnHeight(g.col[i], g.comp[i]);
        after += h1;
        if (h0 - h1 > 2e-5f) Refresh(i); else g.h[i] = h1;
    }
    if (moved.any)
        for (int n = 0; n < nRing; ++n)
        {
            if (space > 0.f && open[n] <= 0.f) continue;
            const float part = space > 0.f ? open[n] / space : 1.f / nRing;
            // On bare rock the soil keeps the firmness it was pressed out with.
            const Column& to = g.col[ring[n]];
            bool bare = LooseSum(to) <= 0.f;
            for (float b : to.bank) bare = bare && b <= 0.f;
            const float had = g.comp[ring[n]];
            for (int s = 0; s < kSoilCount; ++s) AddLooseOne(ring[n], s, moved.eq[s] * part, moist);
            if (bare) g.comp[ring[n]] = g.comp[centre];
            // Soil squeezed aside leaves in one piece, nearly as firm as it was: only fresh soil is loose. Mud flows and keeps nothing.
            else if (had > 0.f) g.comp[ring[n]] += 0.95f * std::max(0.f, 1.f - 10.f * wet) * g.comp[centre] * std::max(0.f, 1.f - g.comp[ring[n]] / had);
            Refresh(ring[n]);
        }
    return std::max(0.f, meanIn - after / nIn);
}

void Terrain::Shear(const Vec3& pos, float radius, const Vec3& slip, float normalForce, float dt)
{
    const float v = std::sqrt(slip.x * slip.x + slip.y * slip.y);
    if (v < 0.05f || !(normalForce > 0.f) || !(dt > 0.f)) return;
    const SoilTable& t = Soils();
    const int centre = CellAt(pos.x, pos.y);
    const int soil = SurfaceSoil(g.col[centre]);
    const float moist = g.moisture[centre];
    if (t.hard[soil]) return;
    const uint8_t mark = MarkAngle(slip.x, slip.y);
    const SoilFast& f = t.Get(soil, moist);
    // Friction power against the specific energy of tearing the soil (2-20 MJ/m3 with lugs).
    const SoilGlobals& rules = GetSoilModel().globals;
    const float power = f.tanPhi * normalForce * v;
    const float c = g.comp[centre];
    const float specific = rules.tearEnergy * (1.f + rules.tearDense * c * c) * (0.5f + f.cohesion / rules.tearCohesion);
    int n = 0;
    ForDisc(pos, radius, [&](int i, float)
    {
        ++n;
        g.dir[i] = mark;
        WearGrass(i, 255.f * dt * std::min(v, 4.f)); // spinning wheels tear it out
        g.comp[i] = std::max(0.f, g.comp[i] - 0.15f * dt * std::min(v, 4.f) * (1.f - c));
        g.h[i] = ColumnHeight(g.col[i], g.comp[i]);
    });
    const float area = g.cell * g.cell;
    const float volume = std::min(power * dt / specific, 0.02f * area * n);
    const float tx = -slip.x / v, ty = -slip.y / v;

    // Only soil that holds together leaves as pieces: dry sand just sprays.
    const GrainMix mix = GetGrainMix(static_cast<ESoil>(soil), moist);
    const float coarse = mix.clods + mix.lumps;
    float radii[3];
    int nThrow = 0;
    float thrown = 0.f, budget = volume * 1.2f * coarse * Clamp(v / 2.5f, 0.f, 1.f);
    while (nThrow < 3 && budget > 0.f)
    {
        const float a = Random(), rad = 0.012f + 0.04f * a * a, vol = ClodVolume(rad);
        if (Random() * vol < budget) { radii[nThrow++] = rad; thrown += vol; }
        budget -= vol;
    }
    Mix m;
    bool rockHit = false;
    const float depth = (volume + thrown) / (area * n);
    ForDisc(pos, radius, [&](int i, float)
    {
        if (TakeTop(i, depth, false, m, rockHit) > 0.f) Refresh(i);
    });
    if (!m.any) return;
    for (float& e : m.eq) e *= area; // to bank m3
    const float ground = g.h[centre];
    for (int k = 0; k < nThrow; ++k)
    {
        const int s = Dominant(m);
        const float vol = ClodVolume(radii[k]);
        if (m.eq[s] < vol || clods.size() >= size_t(kMaxClods)) break;
        m.eq[s] -= vol;
        const float out = std::min(v, 14.f) * (0.45f + 0.5f * Random()), lat = (Random() - 0.5f) * 0.35f * out;
        AddClod(Vec3(pos.x + tx * radius, pos.y + ty * radius, ground + 0.08f),
              Vec3(tx * out - ty * lat, ty * out + tx * lat, 0.6f + out * (0.25f + 0.45f * Random())), radii[k], s, moist);
    }
    float moved = 0.f;
    for (float e : m.eq) moved += e;
    Report(SoilEvent::Spin, Vec3(pos.x + tx * radius, pos.y + ty * radius, ground), Vec3(tx * 0.7f * std::min(v, 14.f), ty * 0.7f * std::min(v, 14.f), 0.5f + 0.3f * std::min(v, 14.f)),
           radius, moved, soil, moist);
    // Against a bank that is high already the soil falls back under the wheel.
    const Vec3 to(pos.x + tx * (radius + 0.35f), pos.y + ty * (radius + 0.35f), ground);
    const float over = Clamp((RimTop(*this, pos, radius, ground, 0.4f) - HeightAt(to.x, to.y)) / 0.15f, 0.f, 1.f);
    Mix back = m;
    for (int s = 0; s < kSoilCount; ++s) { back.eq[s] *= 1.f - over; m.eq[s] *= over; }
    if (over < 1.f) Spread(Vec3(pos.x, pos.y, ground), radius, back, moist);
    if (over > 0.f) Spread(to, 0.3f, m, moist);
}

float Terrain::Fracture(const Vec3& pos, float radius, float energyJ)
{
    if (!(energyJ > 0.f)) return 0.f;
    const SoilTable& t = Soils();
    const float area = g.cell * g.cell;
    float sum = 0.f, broken = 0.f;
    const auto weight = [radius](float d) { return 1.f - 0.5f * d / std::max(radius, 0.05f); };
    ForDisc(pos, radius, [&](int, float d) { sum += weight(d); });
    ForDisc(pos, radius, [&](int i, float d)
    {
        Column& c = g.col[i];
        float cover = LooseHeight(c, g.comp[i]);
        int layer = -1;
        for (int k = 0; k < kBankLayers && layer < 0; ++k)
        {
            if (c.bank[k] <= 0.f) continue;
            if (t.hard[c.bankSoil[k]]) layer = k; else cover += c.bank[k];
        }
        if (cover > 0.6f) return; // rubble and soil absorb the blows: clear it first
        const int soil = layer >= 0 ? c.bankSoil[layer] : static_cast<int>(ESoil::Bedrock);
        const SoilModel& model = GetSoilModel();
        const SoilMaterial& mat = model.material[soil];
        float depth = energyJ * weight(d) / sum * (1.f - cover / 0.7f) / (model.globals.fractureEnergy * mat.hardness * area);
        const float moist = g.moisture[i];
        if (layer >= 0)
        {
            depth = std::min(depth, c.bank[layer]);
            c.bank[layer] -= depth;
            AddLooseOne(i, soil, depth, moist);
        }
        else
        {
            depth = std::min(depth, 0.5f);
            const int rubble = static_cast<int>(mat.breaksInto);
            c.rock -= depth;
            AddLooseOne(i, rubble, depth * t.density[soil] / t.density[rubble], moist);
        }
        g.grass[i] = 0;
        broken += depth * area;
        Refresh(i);
    });
    return broken;
}

void Terrain::AddWater(const Vec3& pos, float radius, float volume)
{
    int n = 0;
    double held = 0.0;
    ForDisc(pos, radius, [&](int i, float) { ++n; held += g.water[i]; });
    const float area = g.cell * g.cell;
    const float add = volume > 0.f ? volume / (n * area) : 0.f;
    // Pumping takes a share of every depth, so exactly `volume` leaves unless the disc runs dry.
    const float keep = volume < 0.f && held > 0.0 ? 1.f - static_cast<float>(std::min(1.0, -double(volume) / (held * area))) : 1.f;
    ForDisc(pos, radius, [&](int i, float)
    {
        g.water[i] = g.water[i] * keep + add;
        WakeWater(BlockOf(i));
        blocks[BlockOf(i)].maxWater = deepest = 10.f; // measured again at the next scan
        MarkDirty(i % g.nx, i / g.nx, true);
    });
}
} // namespace terra