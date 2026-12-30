// Where machines and grains meet: soil cut, carried, dumped or driven over while grains are switched on.
// Called between solves, on the calling thread; a solve that still runs is waited for.
#include "GrainSim.h"
#include "ToolSurfaces.h"

namespace terra
{
Terrain::~Terrain() { if (grains) grains->Detach(); }

void Terrain::OwnGrains(int capacity, int threads) { ownGrains.reset(); ownGrains = CreateGrainField(*this, capacity, threads); }

bool HasGrains(const ITerrain& terrain) { return static_cast<const Terrain&>(terrain).grains != nullptr; }
float GrainRoom(const ITerrain& terrain)
{
    GrainSim* s = static_cast<const Terrain&>(terrain).grains;
    return s ? s->Room() : 0.f;
}
void PourSoil(ITerrain& terrain, const Vec3& pos, float radius, const Vec3& vel, const SoilLoad& load) { static_cast<Terrain&>(terrain).PourFrom(pos, radius, vel, load); }
void EnableGrains(ITerrain& terrain, int capacity, int threads) { static_cast<Terrain&>(terrain).OwnGrains(capacity, threads); }
void MoveTool(ITerrain& terrain, const void* owner, const ToolPart* parts, int count)
{
    if (GrainSim* s = static_cast<Terrain&>(terrain).grains) s->SetMachine(owner, parts, count);
}
float CatchSoil(ITerrain& terrain, const Transform& box, const Vec3& half, float room, SoilLoad& load)
{
    GrainSim* s = static_cast<Terrain&>(terrain).grains;
    return s ? s->Catch(box, half, room, load) : 0.f;
}

int ShellParts(const Transform& space, const Vec3* o, int points, float width, bool full, ToolPart* out)
{
    constexpr float kThick = 0.03f;
    points = std::min(points, kMaxShellParts - 2);
    if (points < 2) return 0;
    Vec3 lo = o[0], hi = o[0], mid;
    for (int i = 0; i < points; ++i)
    {
        lo.x = std::min(lo.x, o[i].x); lo.z = std::min(lo.z, o[i].z);
        hi.x = std::max(hi.x, o[i].x); hi.z = std::max(hi.z, o[i].z);
        mid += o[i] / float(points);
    }
    int n = 0;
    for (int i = 0; i < (full ? points : points - 1); ++i)
    {
        const Vec3 a = o[i], b = o[(i + 1) % points], d = b - a;
        const float len = std::sqrt(d.x * d.x + d.z * d.z);
        if (len < 0.01f) continue;
        // Local X along the piece, local Z the normal, steel outside the outline.
        const float side = (mid.x - a.x) * -d.z + (mid.z - a.z) * d.x > 0.f ? 1.f : -1.f;
        const Vec3 in(-d.z / len * side, 0.f, d.x / len * side);
        ToolPart& p = out[n++];
        p.half = Vec3(0.5f * len, 0.5f * width, kThick);
        p.pose.pos = space.ToWorld((a + b) * 0.5f - in * kThick);
        p.pose.rot = space.rot * Quat::FromAxisAngle(Vec3(0.f, 1.f, 0.f), std::atan2(-d.z, d.x));
        p.inner = Vec3(0.f, 0.f, i == points - 1 ? 0.f : side);
    }
    for (float s = -1.f; s < 2.f; s += 2.f)
    {
        ToolPart& p = out[n++];
        p.half = Vec3(0.5f * (hi.x - lo.x), kThick, 0.5f * (hi.z - lo.z));
        p.pose.pos = space.ToWorld(Vec3(0.5f * (lo.x + hi.x), s * (0.5f * width + kThick), 0.5f * (lo.z + hi.z)));
        p.pose.rot = space.rot;
        p.inner = Vec3(0.f, -s, 0.f);
    }
    return n;
}

void GrainSim::SetMachine(const void* owner, const ToolPart* parts, int count)
{
    Machine* m = nullptr;
    for (Machine& k : machines) if (k.owner == owner) m = &k;
    if (!m) { machines.push_back({}); m = &machines.back(); m->owner = owner; }
    m->seen = true;
    const bool same = int(m->parts.size()) == count;
    m->parts.resize(count);
    m->tools = 0;
    while (m->tools < count && !parts[m->tools].body) ++m->tools;
    for (int k = 0; k < count; ++k)
    {
        GrainTool& g = m->parts[k];
        // Set down somewhere else: it did not sweep the way there.
        if (!same || LengthSq(parts[k].pose.pos - g.curr.pos) > 1.f) g.prev = parts[k].pose;
        g.half = parts[k].half;
        g.curr = parts[k].pose;
        g.inner = parts[k].inner;
        g.cuts = false;
    }
}

void GrainSim::AddMachines()
{
    size_t keep = 0;
    bodies.clear();
    for (size_t i = 0; i < machines.size(); ++i)
    {
        if (!machines[i].seen) continue;
        machines[i].seen = false;
        for (int k = 0; k < int(machines[i].parts.size()); ++k)
        {
            GrainTool& g = machines[i].parts[size_t(k)];
            (k < machines[i].tools ? pending : bodies).push_back(g);
            g.prev = g.curr;
        }
        if (keep != i) machines[keep] = std::move(machines[i]);
        ++keep;
    }
    machines.resize(keep);
}

float GrainSim::Under(float x, float y) const
{
    float lowest = 1e9f;
    for (const GrainTool& k : bodies)
    {
        // Where the upright line through (x, y) enters the box. Two cells wider: the ground between two columns is a slope,
        // and a grain that becomes ground is shared by the columns around it.
        const Vec3 o = k.curr.rot.Unrotate(Vec3(x, y, k.curr.pos.z) - k.curr.pos), d = k.curr.rot.Unrotate(Vec3(0.f, 0.f, 1.f));
        const float at[3] = {o.x, o.y, o.z}, dir[3] = {d.x, d.y, d.z}, half[3] = {k.half.x + 2.f * cell, k.half.y + 2.f * cell, k.half.z};
        float in = -1e9f, out = 1e9f;
        for (int e = 0; e < 3; ++e)
        {
            if (std::fabs(dir[e]) < 1e-5f) { if (std::fabs(at[e]) > half[e]) in = 1e9f; continue; }
            const float a = (-half[e] - at[e]) / dir[e], b = (half[e] - at[e]) / dir[e];
            in = std::max(in, std::min(a, b));
            out = std::min(out, std::max(a, b));
        }
        if (in < out) lowest = std::min(lowest, k.curr.pos.z + in);
    }
    return lowest;
}

void GrainSim::Drop(size_t i)
{
    node[i] = node.back(); body[i] = body.back(); grip[i] = grip.back();
    node.pop_back(); body.pop_back(); grip.pop_back();
    heapKnown = false;
}

bool GrainSim::HasRoom() const { return int(node.size()) < capacity - capacity / 10; }

void GrainSim::Loosen(Mix& m, float moist, const Vec3& lo, const Vec3& hi, const Vec3& vel)
{
    Finish();
    for (int s = 0; s < kSoilCount; ++s)
        if (m.eq[s] > 0.f) { Spawn(s, m.eq[s], moist, lo, hi, vel, nullptr, s == int(ESoil::Mud) ? 1.f : Coarse(), true); m.eq[s] = 0.f; }
    heapKnown = false;
}

float GrainSim::Coarse() const
{
    // The more soil is on the move, the bigger its grains: a full blade must fit into a third of the budget.
    return Clamp(std::cbrt(float(carried) / (0.3f * capacity)), 1.f, 2.1f);
}

void GrainSim::LoosenAhead(const EdgeStroke& st, const Vec3& f)
{
    // Soil that lies loose fails ahead of the blade along a slope, not at the steel: what is above that slope comes
    // loose where it is. Undisturbed ground is left to the edge. Soil put in front of the face instead would find
    // the place taken.
    constexpr float kSlope = 0.8f, kNear = 0.3f; // rise of the failure surface; m that is loose at once
    constexpr float kLayer = 0.3f; // m of a column in one step, from the top: a metre at once would swell like an explosion
    constexpr int kNewGrains = 600; // in one step: what is left follows in the next ones, or at the edge itself
    Finish();
    Grid& g = t.g;
    const Vec3 e(st.currB.x - st.currA.x, st.currB.y - st.currA.y, 0.f);
    const float len2 = std::max(1e-6f, e.x * e.x + e.y * e.y), most = kNear + st.faceHeight / kSlope;
    const float x0 = std::min(st.currA.x, st.currB.x) - most, x1 = std::max(st.currA.x, st.currB.x) + most, y0 = std::min(st.currA.y, st.currB.y) - most, y1 = std::max(st.currA.y, st.currB.y) + most;
    Work* mine = nullptr;
    for (Work& w : works) if (x0 < w.x1 && x1 > w.x0 && y0 < w.y1 && y1 > w.y0) mine = &w;
    if (!mine) { works.push_back({}); mine = &works.back(); }
    *mine = {x0, y0, x1, y1, time + 0.5};
    const int cx0 = std::max(0, int((x0 - g.origin.x) / cell)), cx1 = std::min(g.nx - 1, int((x1 - g.origin.x) / cell) + 1), cy0 = std::max(0, int((y0 - g.origin.y) / cell)), cy1 = std::min(g.ny - 1, int((y1 - g.origin.y) / cell) + 1);
    for (int y = cy0; y <= cy1; ++y)
        for (int x = cx0; x <= cx1; ++x)
        {
            const int i = y * g.nx + x;
            const Column& c = g.col[i];
            if (LooseSum(c) < 0.01f) continue;
            const float px = g.origin.x + x * cell, py = g.origin.y + y * cell, dx = px - st.currA.x, dy = py - st.currA.y;
            const float ahead = dx * f.x + dy * f.y, along = (dx * e.x + dy * e.y) / len2;
            if (ahead <= 0.f || ahead > most || along < 0.f || along > 1.f) continue;
            const float floor = std::max(g.h[i] - kLayer, std::max(BankTop(c), Lerp(st.currA.z, st.currB.z, along) + kSlope * std::max(0.f, ahead - kNear))), depth = g.h[i] - floor;
            if (depth < 0.03f || int(node.size()) >= capacity - capacity / 10 || stats.spawned > kNewGrains) continue;
            Mix m;
            bool rock = false;
            const float moist = g.moisture[i], half = 0.5f * cell;
            if (t.TakeTop(i, depth, false, m, rock) <= 0.f) continue;
            float loose = 0.f;
            for (int s = 0; s < kSoilCount; ++s) loose += m.eq[s] * Soils().swell[s];
            for (int s = 0; s < kSoilCount; ++s)
                if (m.eq[s] > 0.f) Spawn(s, m.eq[s] * cell * cell, moist, Vec3(px - half, py - half, floor + 0.02f), Vec3(px + half, py + half, floor + std::max(std::min(loose, depth), 0.06f)), Vec3(), nullptr, s == int(ESoil::Mud) ? 1.f : Coarse(), true);
            t.Refresh(i);
            t.WakeFar(i);
        }
    heapKnown = false;
}

float GrainSim::Room()
{
    Finish();
    // Counted with small grains, so that none is left waiting for a place.
    float room = std::max(0.f, float(capacity - capacity / 10) - float(node.size())) * Ball(kGrainMin) / kGrainPack;
    for (const Stream& k : streams) room -= k.loose;
    return std::max(0.f, room);
}

float GrainSim::Dump(const Vec3& pos, float radius, const Vec3& vel, const Mix& m, float moist)
{
    Finish();
    float loose = 0.f;
    for (int s = 0; s < kSoilCount; ++s) loose += m.eq[s] * Soils().swell[s];
    if (loose <= 0.f) return 0.f;
    Stream* to = nullptr;
    for (Stream& k : streams) if (LengthSq(k.pos - pos) < radius * radius) to = &k;
    const float share = Clamp(Room() / loose, 0.f, 1.f);
    if (share <= 0.f) return 0.f;
    if (!to) { streams.push_back({}); to = &streams.back(); }
    Landing* near = nullptr;
    for (Landing& k : landings) if (Sq(k.pos.x - pos.x) + Sq(k.pos.y - pos.y) < 0.25f) near = &k;
    if (!near) { landings.push_back({pos, 0.f, 0.0, 0.f}); near = &landings.back(); }
    near->reach = radius + 2.f;
    near->until = time + 1.5;
    near->loose += share * loose;
    const float part = share * loose / (to->loose + share * loose);
    to->pos = pos;
    to->vel += (vel - to->vel) * part;
    to->radius = radius;
    to->moisture = Lerp(to->moisture, moist, part);
    to->loose += share * loose;
    for (int s = 0; s < kSoilCount; ++s) if (m.eq[s] > 0.f) to->mix.Add(s, m.eq[s] * share);
    return share;
}

void GrainSim::RunStreams()
{
    // What was poured since the last step leaves as one slab, as thick as it falls in a step: the next one
    // starts right behind it, never inside it. A stream too strong for its opening is wider, not faster.
    constexpr float kRoomy = 1.5f, kFastest = 3.f; // space per loose volume, m/s
    // A heap of many m3 would take all the grains there are and turn into ground while it still grows, which
    // flattens it: it gets bigger ones.
    float placed = 0.f;
    for (const Landing& k : landings) placed += k.loose;
    const float size = 1.f + 1.3f * Smooth01((placed * 15000.f / capacity - 1.2f) / 3.f);
    for (Stream& k : streams)
    {
        const float flow = kRoomy * k.loose / step, side = std::max(2.f * k.radius, std::sqrt(flow / kFastest)), speed = std::max(std::max(0.5f, -k.vel.z), flow / (side * side));
        const float thick = kRoomy * k.loose / (side * side), bottom = std::max(k.pos.z - thick, t.HeightAt(k.pos.x, k.pos.y) + HeapAt(k.pos.x, k.pos.y) + 0.03f);
        const Vec3 half(0.5f * side, 0.5f * side, 0.f);
        // Once the heap reaches the opening nothing falls any more; it backs up instead of ploughing the top flat.
        const float slow = std::min(speed, 0.4f + std::sqrt(2.f * 9.81f * std::max(0.f, k.pos.z - bottom)));
        for (int s = 0; s < kSoilCount; ++s)
            if (k.mix.eq[s] > 0.f) Spawn(s, k.mix.eq[s], k.moisture, Vec3(k.pos.x, k.pos.y, bottom) - half, Vec3(k.pos.x, k.pos.y, bottom + thick) + half, Vec3(k.vel.x, k.vel.y, -slow), nullptr, s == int(ESoil::Mud) ? 1.f : size); // mud runs off by itself
    }
    streams.clear();
}
template <class F> float GrainSim::Take(F&& inside, float room, SoilLoad& load)
{
    float got = 0.f, wet = 0.f;
    for (size_t i = 0; i < node.size();)
    {
        const Body& b = body[i];
        const float v = b.eq * Soils().swell[b.soil];
        if (v > room - got || !inside(Vec3(node[i].p.x, node[i].p.y, node[i].p.z))) { ++i; continue; }
        load.volume[b.soil] += v;
        wet += b.moisture * v;
        got += v;
        Drop(i);
    }
    const float all = load.Total();
    if (got > 0.f) load.moisture = (load.moisture * (all - got) + wet) / all;
    return got;
}

float GrainSim::Scoop(const EdgeStroke& st, const Vec3& f, float band, float room, SoilLoad& picked)
{
    Finish();
    const Vec3 e(st.currB.x - st.currA.x, st.currB.y - st.currA.y, 0.f);
    const float len2 = std::max(1e-6f, e.x * e.x + e.y * e.y);
    return Take([&](const Vec3& p)
    {
        const float dx = p.x - st.currA.x, dy = p.y - st.currA.y, sd = dx * f.x + dy * f.y;
        if (sd > 0.f || sd < -band) return false;
        const float along = (dx * e.x + dy * e.y) / len2;
        if (along < 0.f || along > 1.f) return false;
        const float z = Lerp(st.currA.z, st.currB.z, along);
        return p.z > z - 0.03f && p.z < z + st.faceHeight;
    }, room, picked);
}

float GrainSim::Catch(const Transform& box, const Vec3& half, float room, SoilLoad& load)
{
    if (room <= 0.f || node.empty()) return 0.f;
    Finish();
    const float round = Sq(half.x) + Sq(half.y) + Sq(half.z);
    return Take([&](const Vec3& p)
    {
        if (LengthSq(p - box.pos) > round) return false;

        const Vec3 l = box.ToLocal(p);
        return std::fabs(l.x) < half.x && std::fabs(l.y) < half.y && std::fabs(l.z) < half.z;
    }, room, load);
}

void GrainSim::Press(const Vec3& pos, float radius)
{
    // Driven over: what lies under the tyre becomes ground, a centimetre at a time, so it rolls up on it.
    if (node.empty()) return;
    Finish();
    float left = 0.01f * kPi * radius * radius;
    for (size_t i = 0; i < node.size() && left > 0.f;)
    {
        const Point& p = node[i].p;
        if (Sq(p.x - pos.x) + Sq(p.y - pos.y) > radius * radius || p.z > pos.z + 0.12f || p.z < pos.z - 0.5f) { ++i; continue; }
        const Body b = body[i];
        left -= b.eq * Soils().swell[b.soil];
        PutBack(Vec3(p.x, p.y, p.z), b.soil, b.eq, b.moisture);
        Drop(i);
    }
}

void GrainSim::Smear(int i, float z, const Vec3& f)
{
    // A blade strikes a hollow off level: first what already lies in it, then the fine part of what it pushes.
    Finish();
    const float px = t.g.origin.x + float(i % t.g.nx) * cell, py = t.g.origin.y + float(i / t.g.nx) * cell, area = cell * cell;
    // Not all at once: a deep hollow filled in one step made the ground jump. Slower than this (6 cm) the tracks fell
    // into what was still open, and a machine with its blade held down in clay leant by 50 to 80 degrees.
    constexpr float kFill = 0.085f; // m a step
    const auto open = [&] { return std::min(z - t.g.h[i], kFill - t.Raised(i)); };
    float gap = open();
    for (size_t k = 0; k < node.size() && gap > 0.001f;)
    {
        const Point& p = node[k].p;
        const float dx = p.x - px, dy = p.y - py, ahead = dx * f.x + dy * f.y;
        if (ahead < (p.z < z + 0.02f ? -0.3f : 0.f) || ahead > 0.7f || std::fabs(dy * f.x - dx * f.y) > 0.2f || p.z > z + 0.5f) { ++k; continue; }
        const Body b = body[k];
        const float swell = Soils().swell[b.soil], left = 1.f - gap * area / (swell * b.eq);
        // What the hollow does not need stays a smaller grain. Kept in a store instead, it came out as a tower later.
        const float r = left > 0.f ? p.r * std::cbrt(left) : 0.f, use = r > 0.7f * kGrainMin ? b.eq * (1.f - left) : b.eq;
        t.AddLooseOne(i, b.soil, use / area, b.moisture);
        t.Refresh(i);
        gap = open();
        if (use < b.eq)
        {
            body[k].eq -= use;
            node[k].p.r = r;
            if (node[k].q.w > 0.f) node[k].q.w = 1.f / (r * r * r);
            grip[k] = GripOf(b.soil, b.moisture);
            heapKnown = false;
            break;
        }
        Drop(k);
    }
}

void GrainSim::Scrape(const EdgeStroke& st, const Vec3& f, float band, const Vec3& toolVel)
{
    // Where the edge has just been there is steel: soil that it went through is carried along. What lies lower than the
    // edge stays there, and the blade passes over it. Lifted in front of the blade it made hops of up to 0.4 m.
    Finish();
    const Vec3 e(st.currB.x - st.currA.x, st.currB.y - st.currA.y, 0.f);
    const float len2 = std::max(1e-6f, e.x * e.x + e.y * e.y);
    for (size_t i = 0; i < node.size(); ++i)
    {
        Point& p = node[i].p;
        const float dx = p.x - st.currA.x, dy = p.y - st.currA.y, sd = dx * f.x + dy * f.y, along = (dx * e.x + dy * e.y) / len2;
        if (sd >= 0.f || sd < -band || along < 0.f || along > 1.f) continue;
        const float z = Lerp(st.currA.z, st.currB.z, along);
        if (p.z > z + 0.08f || p.z < z) continue;
        p.x += f.x * (p.r - sd);
        p.y += f.y * (p.r - sd);
        p.z = std::max(p.z, t.HeightAt(p.x, p.y) + 0.7f * p.r);
        node[i].q.x = p.x; node[i].q.y = p.y; node[i].q.z = p.z;
        body[i].vel = toolVel;
        body[i].asleep = 0;
        body[i].still = 0.f;
        body[i].anchor = Vec3(p.x, p.y, p.z);
        heapKnown = false;
    }
}

void GrainSim::FindHeap()
{
    Finish();
    heapKnown = true;
    hnx = hny = 0;
    if (node.empty()) return;
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
    for (const Node& n : node) { x0 = std::min(x0, n.p.x); y0 = std::min(y0, n.p.y); x1 = std::max(x1, n.p.x); y1 = std::max(y1, n.p.y); }
    hx0 = static_cast<int>(std::floor((x0 - t.g.origin.x) / cell));
    hy0 = static_cast<int>(std::floor((y0 - t.g.origin.y) / cell));
    hnx = std::min(static_cast<int>((x1 - x0) / cell) + 3, 4096);
    hny = std::min(static_cast<int>((y1 - y0) / cell) + 3, 4096);
    heap.assign(size_t(hnx) * hny, 0.f);
    for (size_t i = 0; i < node.size(); ++i)
    {
        const float fx = (node[i].p.x - t.g.origin.x) / cell - hx0, fy = (node[i].p.y - t.g.origin.y) / cell - hy0;
        const int x = std::min(static_cast<int>(fx), hnx - 2), y = std::min(static_cast<int>(fy), hny - 2);
        const float u = std::min(fx - x, 1.f), v = std::min(fy - y, 1.f), depth = body[i].eq * Soils().swell[body[i].soil] / (cell * cell);
        float* h = &heap[size_t(y) * hnx + x];
        h[0] += depth * (1.f - u) * (1.f - v); h[1] += depth * u * (1.f - v);
        h[hnx] += depth * (1.f - u) * v; h[hnx + 1] += depth * u * v;
    }
}

float GrainSim::HeapAt(float px, float py)
{
    if (!heapKnown) FindHeap();
    const float fx = (px - t.g.origin.x) / cell - hx0, fy = (py - t.g.origin.y) / cell - hy0;
    if (hnx < 2 || !(fx >= 0.f) || !(fy >= 0.f) || fx >= float(hnx - 1) || fy >= float(hny - 1)) return 0.f;
    const int x = static_cast<int>(fx), y = static_cast<int>(fy);
    const float u = fx - x, v = fy - y;
    const float* h = &heap[size_t(y) * hnx + x];
    return Lerp(Lerp(h[0], h[1], u), Lerp(h[hnx], h[hnx + 1], u), v);
}
} // namespace terra