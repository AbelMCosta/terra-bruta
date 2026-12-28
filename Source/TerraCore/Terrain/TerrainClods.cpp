// Broken soil: grain-size mix, clods that fly, bounce, split, roll and settle back as terrain.
// Clods and lumps carry real mass. Crumbs and fines stay in the height field and are reported as
// events with their measured volume, for the renderer.
#include "TerrainImpl.h"

namespace terra
{
namespace
{
float Volume(float r) { return 4.f / 3.f * kPi * r * r * r; }

// Values at moisture 0, 0.4 and 1.
float Curve(const float (&v)[3], float m) { return m < 0.4f ? Lerp(v[0], v[1], m / 0.4f) : Lerp(v[1], v[2], (m - 0.4f) / 0.6f); }
} // namespace

GrainMix GetGrainMix(ESoil soil, float moisture)
{
    const SoilMaterial& mat = GetSoilModel().material[static_cast<int>(soil) < kSoilCount ? static_cast<int>(soil) : 0];
    const auto& r = mat.grain;
    float m = Clamp(moisture, 0.f, 1.f);
    if (m < 0.4f) m = std::max(0.f, m - mat.grainFilm) * (0.4f / (0.4f - mat.grainFilm)); // needs water films to stick
    const auto& a = m < 0.4f ? r[0] : r[1];
    const auto& b = m < 0.4f ? r[1] : r[2];
    const float t = m < 0.4f ? m / 0.4f : (m - 0.4f) / 0.6f;
    return {Lerp(a[0], b[0], t), Lerp(a[1], b[1], t), Lerp(a[2], b[2], t), Lerp(a[3], b[3], t)};
}

float ClodSplitSpeed(ESoil soil, float moisture, float radius)
{
    // Bigger pieces hold more flaws.
    return Curve(GetSoilModel().material[static_cast<int>(soil)].splitSpeed, Clamp(moisture, 0.f, 1.f)) * std::pow(0.1f / std::max(radius, 0.01f), 0.3f);
}

void Terrain::AddClod(const Vec3& pos, const Vec3& vel, float radius, int soil, float moist)
{
    Clod c;
    c.pos = pos;
    c.vel = vel;
    c.radius = radius;
    c.soil = static_cast<ESoil>(soil);
    c.moisture = moist;
    c.age = 0.f;
    clods.push_back(c);
    ClodMotion m;
    m.id = ++clodId;
    m.rot = Quat::FromAxisAngle(Vec3(Random() - 0.5f, Random() - 0.5f, Random() - 0.5f), 6.28f * Random());
    m.spin = Vec3(Random() - 0.5f, Random() - 0.5f, Random() - 0.5f) * (6.f + 2.f * Length(vel));
    motion.push_back(m);
}

void Terrain::Report(SoilEvent::Kind kind, const Vec3& pos, const Vec3& vel, float spread, float volume, int soil, float moist)
{
    if (volume < 1e-6f || events.size() >= 4096) return; // nobody listens in tests and on servers
    events.push_back({kind, static_cast<ESoil>(soil), moist, volume, spread, pos, vel});
}

void Terrain::Shed(Mix& m, float share, const GrainMix* mix, const Vec3& pos, const Vec3& vel, float spread, float moist)
{
    // Takes `share` of the clod and lump fractions out of m (bank m3) and releases it as pieces.
    // What is not yet enough for a whole piece waits in a pocket, which counts as terrain mass.
    const float crowd = 1.f - Smooth01((float(clods.size()) - 0.6f * kMaxClods) / (0.4f * kMaxClods));
    share *= crowd;
    if (share <= 0.f) return;
    for (int s = 0; s < kSoilCount; ++s)
    {
        if (m.eq[s] <= 0.f) continue;
        const GrainMix g0 = mix ? *mix : GetGrainMix(static_cast<ESoil>(s), moist);
        const float part[2] = {g0.clods * share, g0.lumps * share};
        const float total = m.eq[s];
        for (int k = 0; k < 2; ++k)
        {
            const float take = total * part[k];
            if (take <= 0.f || clods.size() >= size_t(kMaxClods)) continue; // no piece can come of it: it stays with the rest
            Pocket& p = pockets[s][k];
            m.eq[s] -= take;
            p.volume += take;
            p.pos = pos;
            p.moisture = moist;
            p.last = time;
            for (int guard = 0; guard < 64 && clods.size() < size_t(kMaxClods); ++guard)
            {
                if (p.next <= 0.f)
                {
                    // Radii 5-20 cm and 1.5-5 cm; number density per octave ~ r^-a, so small ones are
                    // the most numerous while each size keeps a visible share of the mass.
                    const float lo = k == 0 ? 0.05f : 0.015f, hi = k == 0 ? 0.20f : 0.05f, a = k == 0 ? 2.f : 0.5f;
                    p.next = std::pow(Lerp(std::pow(lo, -a), std::pow(hi, -a), Random()), -1.f / a);
                }
                const float v = Volume(p.next);
                if (p.volume < v) break;
                p.volume -= v;
                const float a = 2.f * kPi * Random(), d = spread * std::sqrt(Random());
                const float jitter = 0.15f + 0.12f * Length(vel);
                AddClod(pos + Vec3(std::cos(a) * d, std::sin(a) * d, p.next + 0.1f * Random()),
                        vel * (0.75f + 0.5f * Random()) + Vec3(Random() - 0.5f, Random() - 0.5f, Random()) * jitter, p.next, s, moist);
                p.next = 0.f;
            }
        }
    }
}

void Terrain::FlushPockets(bool all)
{
    for (int s = 0; s < kSoilCount; ++s)
        for (Pocket& p : pockets[s])
        {
            if (p.volume <= 0.f || (!all && time - p.last < 0.5)) continue;
            Mix m;
            m.Add(s, p.volume);
            p.volume = 0.f;
            SpreadThin(p.pos, m, p.moisture);
        }
}

void Terrain::SettleClod(size_t k)
{
    Clod& c = clods[k];
    if (c.radius <= 0.f) return;
    const float vol = Volume(c.radius);
    if (c.radius < 0.06f)
    {
        const int i = CellAt(c.pos.x, c.pos.y);
        AddLooseOne(i, static_cast<int>(c.soil), vol / (g.cell * g.cell), c.moisture);
        Refresh(i);
    }
    else
    {
        Mix m;
        m.Add(static_cast<int>(c.soil), vol);
        Spread(c.pos, c.radius + 0.15f, m, c.moisture);
    }
    c.radius = 0.f; // removed at the end of the next step
}

// A resting piece falls apart bit by bit. All at once it would lift the ground over the pieces beside it, those would
// count as buried and follow in the same step: a pit full of them became a tower.
void Terrain::CrumbleClod(size_t k)
{
    constexpr float kRise = 0.03f; // m that a cell may rise in a step
    Clod& c = clods[k];
    const int cell = CellAt(c.pos.x, c.pos.y), s = static_cast<int>(c.soil);
    if (crumbs.size() != g.h.size()) { crumbs.assign(g.h.size(), 0.f); crumbled.clear(); }
    const float room = kRise - crumbs[cell];
    if (room < 0.2f * kRise) return; // its turn comes in a later step
    const float before = g.h[cell], whole = Volume(c.radius), swell = Soils().swell[s];
    float eat = room * g.cell * g.cell / swell; // into one cell
    const float wide = c.radius + 0.15f;
    if (c.radius >= 0.06f) eat = room * 0.5f * kPi * wide * wide / swell; // Spread puts about twice the mean in the middle
    if (eat >= 0.8f * whole) SettleClod(k);
    else
    {
        Mix m;
        m.Add(s, eat);
        if (c.radius >= 0.06f) Spread(c.pos, wide, m, c.moisture);
        else { AddLooseOne(cell, s, eat / (g.cell * g.cell), c.moisture); Refresh(cell); }
        c.radius = std::cbrt((whole - eat) * 3.f / (4.f * kPi));
    }
    if (crumbs[cell] <= 0.f) crumbled.push_back(cell);
    crumbs[cell] += std::max(g.h[cell] - before, 1e-4f);
}

template <class F> void Terrain::ForClods(const Vec3& p, float r, F&& fn)
{
    if (clodHead.empty()) return;
    const float side = kTileCells * g.cell;
    const int x0 = std::max(0, static_cast<int>(std::floor((p.x - r - g.origin.x) / side))), x1 = std::min(tilesX - 1, static_cast<int>(std::floor((p.x + r - g.origin.x) / side)));
    const int y0 = std::max(0, static_cast<int>(std::floor((p.y - r - g.origin.y) / side))), y1 = std::min(tilesY - 1, static_cast<int>(std::floor((p.y + r - g.origin.y) / side)));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (int k = clodHead[size_t(y) * tilesX + x]; k >= 0; k = clodNext[k])
                if (clods[k].radius > 0.f) fn(size_t(k));
}

void Terrain::PressClods(const Vec3& pos, float radius)
{
    // A tyre, track or roller grinds the pieces under it into the ground.
    ForClods(pos, radius, [&](size_t k)
    {
        const Clod& c = clods[k];
        const float dx = c.pos.x - pos.x, dy = c.pos.y - pos.y;
        if (dx * dx + dy * dy < radius * radius && c.pos.z < HeightAt(c.pos.x, c.pos.y) + 1.5f * c.radius) SettleClod(k);
    });
}

void Terrain::SweepClods(const EdgeStroke& st, const Vec3& f, float band, const Vec3& toolVel, float& room, SoilLoad& picked, float& moistSum)
{
    // Pieces lying in the way go into the tool while it has room, otherwise they roll ahead of it.
    const Vec3 mid = (st.currA + st.currB) * 0.5f, e = st.currB - st.currA;
    const float len = std::sqrt(e.x * e.x + e.y * e.y);
    const float ux = e.x / len, uy = e.y / len;
    ForClods(mid, 0.5f * len + band + 0.3f, [&](size_t k)
    {
        Clod& c = clods[k];
        const float dx = c.pos.x - st.currA.x, dy = c.pos.y - st.currA.y;
        const float sd = dx * f.x + dy * f.y, along = (dx * ux + dy * uy) / len;
        if (along < 0.f || along > 1.f || sd > c.radius || sd < -band) return;
        const float z = Lerp(st.currA.z, st.currB.z, along);
        if (c.pos.z < z - c.radius || c.pos.z > z + st.faceHeight) return;
        const int s = static_cast<int>(c.soil);
        const float loose = Volume(c.radius) * Soils().swell[s];
        if (room >= loose)
        {
            picked.volume[s] += loose;
            moistSum += loose * c.moisture;
            room -= loose;
            c.radius = 0.f;
            return;
        }
        const float ahead = c.radius + 0.02f - sd;
        c.pos.x += f.x * ahead;
        c.pos.y += f.y * ahead;
        c.pos.z = std::max(c.pos.z, HeightAt(c.pos.x, c.pos.y) + 0.8f * c.radius);
        const float rel = Dot(toolVel - c.vel, f);
        if (rel > 0.f) c.vel += f * (1.1f * rel);
        motion[k].rest = 0.f;
    });
}

void Terrain::StepClods(float dt)
{
    FlushPockets(false);
    if (clods.empty())
    {
        if (!clodHead.empty()) for (int t : usedTiles) clodHead[t] = -1;
        usedTiles.clear();
        return;
    }
    const SoilTable& t = Soils();
    const float maxX = g.origin.x + (g.nx - 1) * g.cell, maxY = g.origin.y + (g.ny - 1) * g.cell;
    // Resting pieces stay visible while there is room, then sink into the terrain.
    const float crowd = Clamp(float(clods.size()) / (0.6f * kMaxClods), 0.f, 1.f);
    for (int i : crumbled) crumbs[i] = 0.f;
    crumbled.clear();
    const size_t count = clods.size(); // pieces split off now start moving next step
    for (size_t k = 0; k < count; ++k)
    {
        if (clods[k].radius <= 0.f) continue;
        Clod c = clods[k];
        ClodMotion& mo = motion[k];
        const int s = static_cast<int>(c.soil);
        c.age += dt;
        if (mo.rest > 0.25f) // asleep: only watch the ground
        {
            const float gap = c.pos.z - HeightAt(c.pos.x, c.pos.y) - 0.8f * c.radius;
            clods[k].age = c.age;
            mo.rest += dt;
            const float stay = Lerp(30.f, 0.6f, crowd) * Clamp(c.radius / 0.08f, 0.15f, 1.5f);
            if (gap < -1.2f * c.radius || mo.rest > stay) { CrumbleClod(k); continue; } // buried, or long enough
            if (gap < 0.03f) continue;
            mo.rest = 0.f; // the ground went away
        }
        // Quadratic air drag of a rough sphere, Cd 0.9.
        const float drag = 0.5f * 1.2f * 0.9f * 0.75f / (c.radius * t.density[s]) * Length(c.vel);
        c.vel = c.vel / (1.f + drag * dt);
        c.vel.z -= kGravity * dt;
        c.pos += c.vel * dt;
        c.pos.x = Clamp(c.pos.x, g.origin.x, maxX);
        c.pos.y = Clamp(c.pos.y, g.origin.y, maxY);

        const float ground = HeightAt(c.pos.x, c.pos.y), sit = 0.8f * c.radius; // lumps are not round
        if (c.pos.z > ground + sit)
        {
            const float w = Length(mo.spin);
            if (w > 1e-3f) { mo.rot = Quat::FromAxisAngle(mo.spin, w * dt) * mo.rot; mo.rot.Renormalize(); }
            clods[k] = c;
            continue;
        }
        const int cell = CellAt(c.pos.x, c.pos.y);
        const float d = 0.5f * g.cell + c.radius; // big pieces average over the roughness they bridge
        const Vec3 n = Normalize(Vec3(HeightAt(c.pos.x - d, c.pos.y) - HeightAt(c.pos.x + d, c.pos.y),
                                      HeightAt(c.pos.x, c.pos.y - d) - HeightAt(c.pos.x, c.pos.y + d), 2.f * d));
        c.pos.z = ground + sit;
        const float vn = Dot(c.vel, n), hit = -vn;
        const bool sticky = c.moisture > 0.55f && (c.soil == ESoil::Clay || c.soil == ESoil::Topsoil || c.soil == ESoil::Mud);
        const Column& col = g.col[cell];
        const float soft = Clamp(LooseSum(col) * 5.f, 0.f, 1.f) * (1.f - g.comp[cell]); // a loose bed cushions
        if (vn < 0.f)
        {
            const float breaks = ClodSplitSpeed(c.soil, c.moisture, c.radius) * (1.f + 0.6f * soft);
            const Vec3 slide = c.vel - n * vn;
            if (hit > 1.5f) Report(SoilEvent::Impact, c.pos, slide * 0.5f, c.radius, Volume(c.radius) * Clamp(hit / breaks, 0.f, 1.f) * 0.15f, s, c.moisture);
            if (c.soil == ESoil::Mud && c.moisture > 0.5f && hit > 1.f) { clods[k] = c; SettleClod(k); continue; } // splat
            const float restitution = Curve(GetSoilModel().material[s].bounce, c.moisture) * (1.f - 0.7f * soft);
            c.vel = slide * (sticky ? 0.7f : 0.88f) + n * (hit > 0.8f ? restitution * hit : 0.f);
            if (hit > breaks && c.radius > 0.02f && clods.size() + 4 < size_t(kMaxClods))
            {
                // Harder hits make more and smaller pieces; a tenth turns to fines on the spot.
                const int pieces = 2 + std::min(3, static_cast<int>((hit / breaks - 1.f) * 2.f));
                const float whole = Volume(c.radius);
                float weight[5], sum = 0.f;
                for (int q = 0; q < pieces; ++q) { weight[q] = 0.35f + Random(); sum += weight[q]; }
                float fines = whole * 0.1f;
                for (int q = 0; q < pieces; ++q)
                {
                    const float v = whole * 0.9f * weight[q] / sum, r = std::cbrt(v * 3.f / (4.f * kPi));
                    if (r < 0.013f) { fines += v; continue; }
                    const float a = 2.f * kPi * (q + Random()) / pieces, out = 0.15f * hit + 0.3f;
                    AddClod(c.pos + Vec3(std::cos(a), std::sin(a), 0.3f) * (0.6f * c.radius),
                            c.vel + Vec3(std::cos(a) * out, std::sin(a) * out, 0.35f * out), r, s, c.moisture);
                    // AddClod may move the array: mo and clods[k] are not used after this point.
                }
                AddLooseOne(cell, s, fines / (g.cell * g.cell), c.moisture);
                Refresh(cell);
                Report(SoilEvent::Impact, c.pos, c.vel, c.radius, fines, s, c.moisture);
                clods[k].radius = 0.f;
                continue;
            }
        }
        // Rolling. Big pieces ride over the roughness that stops small ones, so they reach the foot
        // of a slope that small pieces already rest on; sticky ones hardly roll.
        const float tanRest = t.Get(s, c.moisture).tanRepose;
        const float roll = std::max(tanRest, 0.35f) * (0.52f + 0.5f * std::exp(-c.radius / 0.035f)) + (sticky ? 0.25f : 0.f);
        const float speed = Length(c.vel), brake = roll * kGravity * n.z * dt;
        c.vel = speed > brake ? c.vel * (1.f - brake / speed) : Vec3();
        const Vec3 axis = Cross(n, c.vel);
        const float turn = Length(axis) / c.radius;
        mo.spin = axis / c.radius;
        if (turn > 0.01f) { mo.rot = Quat::FromAxisAngle(axis, turn * dt) * mo.rot; mo.rot.Renormalize(); }
        mo.rest = Length(c.vel) < 0.12f ? mo.rest + dt : 0.f;
        if (c.age > 40.f && mo.rest <= 0.f) mo.rest = 0.3f; // never roll for ever
        clods[k] = c;
    }
    // Drop the settled ones, keeping the order, and index the rest for the tools.
    size_t keep = 0;
    for (size_t k = 0; k < clods.size(); ++k)
        if (clods[k].radius > 0.f) { if (keep != k) { clods[keep] = clods[k]; motion[keep] = motion[k]; } ++keep; }
    clods.resize(keep, Clod());
    motion.resize(keep);
    IndexClods();
}

void Terrain::IndexClods()
{
    if (clodHead.empty())
    {
        tilesX = (g.nx - 1) / kTileCells + 1;
        tilesY = (g.ny - 1) / kTileCells + 1;
        clodHead.assign(size_t(tilesX) * tilesY, -1);
    }
    for (int t : usedTiles) clodHead[t] = -1;
    usedTiles.clear();
    clodNext.assign(clods.size(), -1);
    for (size_t k = 0; k < clods.size(); ++k)
    {
        const int i = CellAt(clods[k].pos.x, clods[k].pos.y);
        const int tile = (i / g.nx / kTileCells) * tilesX + (i % g.nx) / kTileCells;
        if (clodHead[tile] < 0) usedTiles.push_back(tile);
        clodNext[k] = clodHead[tile];
        clodHead[tile] = static_cast<int>(k);
    }
}

const std::vector<ClodMotion>& TerrainClodMotion(const ITerrain& t) { return static_cast<const Terrain&>(t).Motion(); }
void ConsumeSoilEvents(ITerrain& t, std::vector<SoilEvent>& out) { static_cast<Terrain&>(t).TakeEvents(out); }
} // namespace terra
