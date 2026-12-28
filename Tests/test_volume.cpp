// The diggable volume: field, edits, meshes and saves. Prints the measured values; exits non-zero on failure.
#include "Volume/VolumeMesh.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <random>
#include <set>
#include <thread>
#include <unordered_map>

using namespace terra;

static int failures = 0;
static void Check(bool ok, const char* what) { if (!ok) ++failures; std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what); }
static double Ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static constexpr float kAny = 1e12f; // Pa, a tool nothing withstands

static VolumeConfig Site()
{
    VolumeConfig c;
    c.layers = {{ESoil::Topsoil, 0.6f, 0.2f, 0.3f, -1.f}, {ESoil::Sand, 1.f, 0.4f, 0.15f, -1.f}, {ESoil::Clay, 1.6f, 0.5f, 0.4f, -1.f}, {ESoil::Gravel, 1.f, 0.3f, 0.2f, -1.f}, {ESoil::Bedrock, 9.f, 0.f, 0.1f, -1.f}};
    c.lenses = {{ESoil::Bedrock, 6, 0.4f, 0.9f, 0.8f, 0.8f, 2.5f, 0.1f, -1.f}, {ESoil::IronOre, 5, 0.5f, 1.1f, 0.6f, 2.f, 4.f, 0.1f, -1.f}};
    return c;
}
static VolumeConfig Plain(ESoil soil, float moisture, float compaction)
{
    VolumeConfig c;
    c.relief = 0.f;
    c.layers = {{soil, 20.f, 0.f, moisture, compaction}};
    return c;
}

// The world as meshes, kept up to date with only the chunks an edit reports.
struct World
{
    VolumeField field;
    std::vector<VolumeMesh> mesh;
    explicit World(const VolumeConfig& c) : field(c), mesh(field.ChunkCount()) { for (int i = 0; i < field.ChunkCount(); ++i) Build(i); }
    void Build(int c) { BuildVolumeMesh(*field.Snapshot(c), mesh[c]); }
    void Update(const std::vector<int>& chunks) { for (int c : chunks) Build(c); }
};
// Bit by bit, but not the padding of the struct.
static bool Same(const VolumeVertex& a, const VolumeVertex& b)
{
    return std::memcmp(&a.pos, &b.pos, sizeof(Vec3)) == 0 && std::memcmp(&a.normal, &b.normal, sizeof(Vec3)) == 0 && std::memcmp(a.weight, b.weight, sizeof(a.weight)) == 0 &&
        a.moisture == b.moisture && a.compaction == b.compaction && a.touched == b.touched;
}
static bool Same(const VolumeMesh& a, const VolumeMesh& b)
{
    bool same = a.vertices.size() == b.vertices.size() && a.triangles == b.triangles;
    for (size_t i = 0; same && i < a.vertices.size(); ++i) same = Same(a.vertices[i], b.vertices[i]);
    return same;
}

struct PointKey { uint32_t v[3]; bool operator==(const PointKey& o) const { return std::memcmp(v, o.v, 12) == 0; } };
struct PointHash { size_t operator()(const PointKey& k) const { uint64_t h = 0; for (uint32_t v : k.v) { h = (h ^ v) * 0x9E3779B97F4A7C15ull; h ^= h >> 32; } return size_t(h); } };
struct Closed { long long open = 0; size_t edges = 0, triangles = 0, shared = 0, differing = 0; double volume = 0.0; };

// Joins vertices by the bits of their position: a border vertex that differed at all would leave open edges.
static Closed CheckClosed(const World& w)
{
    Closed r;
    std::unordered_map<PointKey, std::pair<int, const VolumeVertex*>, PointHash> points;
    std::unordered_map<uint64_t, int> edges;
    for (const VolumeMesh& m : w.mesh)
    {
        std::vector<int> id;
        for (const VolumeVertex& v : m.vertices)
        {
            PointKey k;
            std::memcpy(k.v, &v.pos, 12);
            const auto it = points.emplace(k, std::make_pair(int(points.size()), &v)).first;
            if (it->second.second != &v) { ++r.shared; if (!Same(*it->second.second, v)) ++r.differing; }
            id.push_back(it->second.first);
        }
        for (size_t t = 0; t < m.triangles.size(); t += 3)
        {
            const uint32_t* q = &m.triangles[t];
            for (int e = 0; e < 3; ++e)
            {
                const int a = id[q[e]], b = id[q[(e + 1) % 3]];
                edges[uint64_t(std::min(a, b)) << 32 | uint32_t(std::max(a, b))] += a < b ? 1 : -1;
            }
            const Vec3 &a = m.vertices[q[0]].pos, &b = m.vertices[q[1]].pos, &c = m.vertices[q[2]].pos;
            r.volume += double(Dot(a, Cross(b, c))) / 6.0;
            ++r.triangles;
        }
    }
    r.edges = edges.size();
    for (const auto& e : edges) r.open += std::abs(e.second);
    return r;
}

static void TestTable()
{
    std::printf("Marching Cubes table\n");
    int most = 0, flat = 0, bad = 0;
    for (int s = 0; s < 256; ++s)
    {
        const VolumeCase& c = GetVolumeCase(s);
        most = std::max(most, c.count / 3);
        // Every edge whose corners differ is used, no other is.
        std::set<int> used(c.edge, c.edge + c.count), want;
        for (int e = 0; e < 12; ++e)
        {
            const int axis = e / 4, u = (axis + 1) % 3, v = (axis + 2) % 3, a = ((e & 1) << u) | ((e >> 1 & 1) << v), b = a | 1 << axis;
            if ((s >> a & 1) != (s >> b & 1)) want.insert(e);
        }
        bad += used != want;
        for (int t = 0; t < c.count; t += 3)
            for (int axis = 0; axis < 3; ++axis)
                for (int side = 0; side < 2; ++side)
                {
                    bool on = true;
                    for (int k = 0; k < 3; ++k)
                    {
                        const int e = c.edge[t + k], x = e / 4, u = (x + 1) % 3, v = (x + 2) % 3, low = ((e & 1) << u) | ((e >> 1 & 1) << v);
                        on = on && axis != x && (low >> axis & 1) == side;
                    }
                    flat += on;
                }
    }
    std::printf("  at most %d triangles a cell, %d lying on a cell face\n", most, flat);
    Check(bad == 0, "each case uses exactly the edges the surface crosses");
    Check(flat == 0, "no triangle lies on the face of a cell");
}

static void TestGround()
{
    std::printf("Generated ground, 24 x 24 x 12 m at 0.25 m\n");
    const double t0 = Ms();
    World w(Site());
    std::printf("  field and %d meshes in %.0f ms\n", w.field.ChunkCount(), Ms() - t0);
    const Closed c = CheckClosed(w);
    const double v = w.field.Volume();
    std::printf("  %zu triangles, %zu edges, %lld open; mesh volume %.2f m3, field %.2f m3\n", c.triangles, c.edges, c.open, c.volume, v);
    Check(c.open == 0, "closed");
    Check(c.volume > 0.0 && std::fabs(c.volume / v - 1.0) < 0.002, "faces look outwards; mesh and field agree on the volume within 0.2 %");
    Check(c.shared > 1000 && c.differing == 0, "border vertices, normals and soils identical in both chunks");

    // Layers from top to bottom under several places, lenses aside.
    int wrong = 0, seen = 0;
    const VolumeConfig site = Site();
    VolumeConfig bare = site;
    bare.lenses.clear();
    VolumeField f(bare);
    for (float x = -10.f; x <= 10.f; x += 2.5f)
        for (float y = -10.f; y <= 10.f; y += 2.5f)
        {
            const TerrainHit h = f.Raycast(Vec3(x, y, 3.5f), Vec3(0, 0, -1), 20.f);
            size_t layer = 0;
            float from = 0.f;
            for (float d = 0.15f; d < 6.f; d += 0.05f)
            {
                const int soil = f.Nearest(h.point - Vec3(0, 0, d)).soil;
                if (soil == int(bare.layers[layer].soil)) continue;
                if (layer + 1 >= bare.layers.size() || soil != int(bare.layers[layer + 1].soil)) { ++wrong; break; }
                if (std::fabs(d - from - bare.layers[layer].thickness) > bare.layers[layer].undulation + 0.4f) ++wrong;
                from = d;
                ++layer;
            }
            seen += layer + 1 == bare.layers.size();
        }
    std::printf("  81 bores, %d through all five layers\n", seen);
    Check(wrong == 0 && seen == 81, "layers in the configured order and thickness");
    double kg[kSoilCount], bareKg[kSoilCount];
    w.field.MassBySoil(kg);
    f.MassBySoil(bareKg);
    Check(kg[int(ESoil::IronOre)] > 1000.0 && bareKg[int(ESoil::IronOre)] == 0.0, "ore lies in lenses");
    VolumeField again(site);
    bool same = true;
    for (int i = 0; i < again.ChunkCount(); ++i) { VolumeMesh m; BuildVolumeMesh(*again.Snapshot(i), m); same = same && Same(m, w.mesh[i]); }
    Check(same, "the same seed gives the same ground");
}

static void TestManyDigs()
{
    std::printf("400 random digs, dumps and presses\n");
    World w(Site());
    std::mt19937 rng(7);
    const auto roll = [&](float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.f; };
    double worst[3] = {}, dug = 0.0, poured = 0.0;
    long long open = 0;
    size_t rebuilt = 0;
    int stale = 0, blocked = 0, edits = 0;
    double editMs = 0.0;
    for (int i = 0; i < 400; ++i)
    {
        const Vec3 p(roll(-11.5f, 11.5f), roll(-11.5f, 11.5f), roll(-6.5f, 1.f));
        const double before = w.field.TotalMass();
        std::vector<int> chunks;
        int kind = 0;
        double err;
        const double t0 = Ms();
        if (i % 4 == 3)
        {
            kind = 1;
            SoilLoad l;
            l.volume[rng() % 5] = roll(0.02f, 1.2f);
            l.volume[rng() % 5] += roll(0.02f, 0.6f);
            l.moisture = roll(0.f, 0.8f);
            const VolumeDump r = w.field.Deposit(Vec3(p.x, p.y, roll(-3.f, 3.f)), l);
            chunks = r.chunks;
            editMs += Ms() - t0;
            err = w.field.TotalMass() - before - (double(l.Mass()) - double(r.left.Mass()));
            poured += r.mass;
        }
        else if (i % 4 == 2)
        {
            kind = 2;
            const VolumePress r = w.field.Compact(Vec3(p.x, p.y, 0.5f), roll(0.2f, 1.f), roll(5e4f, 1e6f));
            chunks = r.chunks;
            editMs += Ms() - t0;
            err = w.field.TotalMass() - before;
        }
        else
        {
            const VolumeBrush b = i % 3 == 0 ? VolumeBrush::MakeSphere(p, roll(0.15f, 1.4f)) :
                i % 3 == 1 ? VolumeBrush::MakeCapsule(p, p + Vec3(roll(-3.f, 3.f), roll(-3.f, 3.f), roll(-1.f, 1.f)), roll(0.2f, 0.7f)) :
                VolumeBrush::MakeBox(p, Quat::FromAxisAngle(Vec3(roll(-1, 1), roll(-1, 1), roll(-1, 1)), roll(0.f, 3.f)), Vec3(roll(0.2f, 1.2f), roll(0.2f, 1.2f), roll(0.1f, 0.6f)));
            const VolumeDig r = w.field.Excavate(b, i % 8 == 0 ? 1e6f : kAny, i % 5 == 0 ? 0.3f : 0.f);
            chunks = r.chunks;
            editMs += Ms() - t0;
            err = w.field.TotalMass() - before + r.mass;
            dug += r.mass;
            blocked += r.blocked;
            if (std::fabs(r.load.Mass() - r.mass) > 1e-4 * r.mass + 1e-3) err = 1e9;
            if (i % 5 == 0 && r.load.Total() > 0.33f) err = 1e9;
        }
        ++edits;
        worst[kind] = std::max(worst[kind], std::fabs(err));
        rebuilt += chunks.size();
        w.Update(chunks);
        if (i % 20 == 19) open += CheckClosed(w).open;
        // Nothing outside the reported chunks may have changed.
        if (i % 40 == 39) for (int c = 0; c < w.field.ChunkCount(); ++c) { VolumeMesh m; BuildVolumeMesh(*w.field.Snapshot(c), m); stale += !Same(m, w.mesh[c]); }
    }
    const Closed c = CheckClosed(w);
    std::printf("  dug %.1f t, poured %.1f t; largest mass error dig %.4f, dump %.4f, press %.4f kg\n", dug / 1000, poured / 1000, worst[0], worst[1], worst[2]);
    std::printf("  %.1f chunks rebuilt per edit of %d; %.2f ms per edit; %d digs met something too hard\n", double(rebuilt) / edits, w.field.ChunkCount(), editMs / edits, blocked);
    std::printf("  now %zu triangles, mesh volume %.2f m3, field %.2f m3\n", c.triangles, c.volume, w.field.Volume());
    Check(open == 0 && c.open == 0, "every edge closed after every 20 edits");
    Check(c.differing == 0 && c.shared > 1000, "border vertices identical");
    Check(worst[0] < 0.01, "mass before = mass after + load, within 10 g per dig");
    Check(worst[1] < 0.05, "mass after = mass before + poured, within 50 g per dump");
    Check(worst[2] < 0.05, "pressing keeps the mass within 50 g");
    Check(stale == 0, "chunks not reported have not changed");
    Check(double(rebuilt) / edits < 0.25 * w.field.ChunkCount(), "only the chunks around an edit are rebuilt");
    Check(std::fabs(c.volume / w.field.Volume() - 1.0) < 0.01, "mesh and field still agree on the volume within 1 %");

    // The surface drawn against the field asked.
    double far = 0.0, sum = 0.0;
    size_t count = 0, flipped = 0;
    std::vector<float> all;
    for (const VolumeMesh& m : w.mesh)
        for (size_t t = 0; t < m.triangles.size(); t += 3)
        {
            const Vec3 a = m.vertices[m.triangles[t]].pos, b = m.vertices[m.triangles[t + 1]].pos, q = m.vertices[m.triangles[t + 2]].pos;
            const float d = std::fabs(w.field.Distance((a + b + q) / 3.f));
            all.push_back(d);
            far = std::max<double>(far, d);
            sum += d;
            ++count;
            const Vec3 nrm = Cross(b - a, q - a);
            if (Length(nrm) > 1e-4f) { const Vec3 u = Normalize(nrm); flipped += w.field.Distance((a + b + q) / 3.f + u * 0.06f) < w.field.Distance((a + b + q) / 3.f - u * 0.06f); }
        }
    std::sort(all.begin(), all.end());
    std::printf("  middle of the triangles from the surface of the field: mean %.1f mm, 99 %% under %.1f mm, worst %.1f mm; %zu of %zu look into the ground\n",
        sum / count * 1000, all[all.size() * 99 / 100] * 1000, far * 1000, flipped, count);
    Check(sum / count < 0.01 && far < 0.5 * 0.25, "mesh follows the field: mean under 10 mm, never half a voxel");
    Check(double(flipped) / count < 0.002, "faces look into the air");
    double vertexFar = 0.0;
    for (const VolumeMesh& m : w.mesh) for (const VolumeVertex& v : m.vertices) vertexFar = std::max<double>(vertexFar, std::fabs(w.field.Distance(v.pos)));
    std::printf("  vertices at most %.2f mm from it\n", vertexFar * 1000);
    Check(vertexFar < 0.01, "vertices lie on the surface");
}

static void TestTool()
{
    std::printf("Tool pressure\n");
    VolumeField f(Site());
    const float clay = EvaluateSoil(ESoil::Clay, 0.4f, NaturalCompaction(ESoil::Clay)).Penetration(0.f), rock = EvaluateSoil(ESoil::Bedrock, 0.1f, NaturalCompaction(ESoil::Bedrock)).Penetration(0.f);
    std::printf("  clay needs %.0f kPa, bedrock %.0f kPa\n", clay / 1000, rock / 1000);
    // A shaft with a tool that stops at bedrock.
    VolumeDig last;
    for (int i = 0; i < 60; ++i)
    {
        const VolumeDig d = f.Excavate(VolumeBrush::MakeSphere(Vec3(3.f, 3.f, 1.5f - 0.15f * i), 0.6f), rock * 0.5f);
        if (d.blockedPa > 0.f) last = d;
    }
    TerrainHit h = f.Raycast(Vec3(3.f, 3.f, 3.5f), Vec3(0, 0, -1), 20.f);
    std::printf("  shaft ends at %.2f m on soil %d; blocked by soil %d at %.1f MPa, %.3f m3\n", h.point.z, f.Nearest(h.point - Vec3(0, 0, 0.15f)).soil, int(last.blockedBy), last.blockedPa / 1e6, last.blockedVolume);
    Check(last.blocked && last.blockedBy == ESoil::Bedrock && last.blockedPa > rock * 0.99f && last.load.Total() == 0.f, "a tool too weak for bedrock stops there and says why");
    Check(f.Nearest(h.point - Vec3(0, 0, 0.15f)).soil == int(ESoil::Bedrock), "the shaft ends on the bedrock");
    const VolumeDig hammer = f.Excavate(VolumeBrush::MakeSphere(h.point, 0.6f), kAny);
    const int into = int(GetSoilModel().material[int(ESoil::Bedrock)].breaksInto);
    Check(hammer.load.volume[into] > 0.1f && hammer.load.volume[int(ESoil::Bedrock)] == 0.f, "a strong tool breaks it, and it comes out as broken rock");
    for (int i = 0; i < 60; ++i) f.Excavate(VolumeBrush::MakeSphere(Vec3(3.f, 3.f, 0.f - 0.2f * i), 0.8f), kAny);
    h = f.Raycast(Vec3(3.f, 3.f, 3.5f), Vec3(0, 0, -1), 20.f);
    std::printf("  strongest tool: bottom at %.2f m, floor from %.2f m\n", h.point.z, f.Origin().z + f.Config().floor);
    Check(h.hit && h.point.z > f.Origin().z + f.Config().floor - 0.3f && h.point.z < f.Origin().z + f.Config().floor + 0.6f, "nothing digs through the floor");
}

static void TestHeap()
{
    std::printf("Heaps\n");
    struct Row { ESoil soil; float wet; const char* name; };
    for (const Row& r : {Row{ESoil::Topsoil, 0.2f, "topsoil"}, Row{ESoil::Sand, 0.05f, "dry sand"}, Row{ESoil::Clay, 0.3f, "clay"}, Row{ESoil::Gravel, 0.1f, "gravel"}, Row{ESoil::Mud, 0.7f, "mud"}})
    {
        VolumeField f(Plain(ESoil::Clay, 0.3f, -1.f));
        SoilLoad l;
        l.volume[int(r.soil)] = 6.f;
        l.moisture = r.wet;
        const double before = f.TotalMass(), v0 = f.Volume();
        const VolumeDump d = f.Deposit(Vec3(0.1f, -0.1f, 2.5f), l);
        // Slope between a fifth and four fifths of the height, eight ways.
        const float top = f.Raycast(Vec3(0.1f, -0.1f, 3.8f), Vec3(0, 0, -1), 9.f).point.z;
        float tan = 0.f;
        for (int a = 0; a < 8; ++a)
        {
            const Vec3 u(std::cos(a * 0.7854f + 0.2f), std::sin(a * 0.7854f + 0.2f), 0.f);
            float at[2] = {};
            for (int k = 0; k < 2; ++k)
                for (float x = 0.f; x < 9.f; x += 0.02f)
                    if (f.Raycast(Vec3(0.1f, -0.1f, 3.8f) + u * x, Vec3(0, 0, -1), 9.f).point.z < top * (k == 0 ? 0.8f : 0.2f)) { at[k] = x; break; }
            tan += top * 0.6f / (at[1] - at[0]) / 8.f;
        }
        const float deg = std::atan(tan) * 180.f / kPi, want = EvaluateSoil(r.soil, r.wet, 0.f).repose * 180.f / kPi;
        std::printf("  %-8s %.2f m high, %.1f deg (soil model %.1f), volume %.3f of 6 m3, mass error %.4f kg\n", r.name, top, deg, want, f.Volume() - v0, f.TotalMass() - before - l.Mass());
        int hollow = 0;
        for (float z = -0.6f; z < top - 0.4f; z += 0.05f) hollow += f.Distance(Vec3(0.1f, -0.1f, z)) > -0.1f;
        Check(hollow == 0, "no hollow where the old surface was");
        Check(std::fabs(deg - want) < 2.f, "lies at the angle of repose within 2 degrees");
        Check(std::fabs(f.Volume() - v0 - 6.0) < 0.06 && std::fabs(f.TotalMass() - before - l.Mass()) < 0.05 && d.left.Total() == 0.f, "volume and mass are those of the load");
    }
    // Several soils in one load.
    VolumeField f(Plain(ESoil::Clay, 0.3f, -1.f));
    double kg0[kSoilCount], kg1[kSoilCount];
    f.MassBySoil(kg0);
    SoilLoad l;
    l.volume[int(ESoil::Sand)] = 1.5f; l.volume[int(ESoil::Gravel)] = 1.f; l.volume[int(ESoil::Topsoil)] = 2.f; l.moisture = 0.1f;
    f.Deposit(Vec3(1.f, 1.f, 2.f), l);
    f.MassBySoil(kg1);
    double worst = 0.0;
    for (ESoil s : {ESoil::Sand, ESoil::Gravel, ESoil::Topsoil}) { SoilLoad one; one.volume[int(s)] = l.volume[int(s)]; worst = std::max(worst, std::fabs((kg1[int(s)] - kg0[int(s)]) / one.Mass() - 1.0)); }
    std::printf("  mixed load: largest error of one soil %.2f %%\n", worst * 100);
    Check(worst < 0.1, "a mixed load keeps each soil within 10 % (a sample holds one soil)");
}

static void TestCaves()
{
    std::printf("Tunnels, overhangs and caves\n");
    World w(Plain(ESoil::Clay, 0.3f, -1.f));
    // A tunnel 2 m down, and a shaft into it.
    std::vector<int> all = w.field.Excavate(VolumeBrush::MakeCapsule(Vec3(-8.f, 0.f, -2.5f), Vec3(8.f, 0.f, -2.5f), 0.9f), kAny).chunks;
    w.Update(all);
    Check(w.field.Distance(Vec3(0.f, 0.f, -2.5f)) > 0.8f && w.field.Distance(Vec3(0.f, 0.f, -0.8f)) < -0.6f, "open below, ground above");
    const TerrainHit roof = w.field.Raycast(Vec3(0.f, 0.f, -2.5f), Vec3(0, 0, 1), 5.f);
    Check(roof.hit && std::fabs(roof.point.z + 1.6f) < 0.02f && roof.normal.z < -0.95f, "the roof is where the tool left it and looks down");
    Closed c = CheckClosed(w);
    Check(c.open == 0, "closed with a tunnel");
    const double air = w.field.Volume();
    SoilLoad l;
    l.volume[int(ESoil::Sand)] = 5.f;
    w.Update(w.field.Deposit(Vec3(3.f, 0.f, 2.f), l).chunks);
    Check(std::fabs(w.field.Volume() - air - 5.0) < 0.05 && w.field.Distance(Vec3(3.f, 0.f, -2.5f)) > 0.8f, "a heap on top leaves the tunnel open");
    // Pour down a shaft: the soil lands in the tunnel and runs along it, under the roof.
    w.Update(w.field.Excavate(VolumeBrush::MakeCapsule(Vec3(-4.f, 0.f, 1.f), Vec3(-4.f, 0.f, -2.5f), 0.7f), kAny).chunks);
    const double m0 = w.field.TotalMass();
    const VolumeDump d = w.field.Deposit(Vec3(-4.f, 0.f, 1.f), l);
    w.Update(d.chunks);
    const float inTunnel = w.field.Raycast(Vec3(-4.f, 0.f, -0.5f), Vec3(0, 0, -1), 9.f).point.z, beside = w.field.Raycast(Vec3(-5.5f, 0.f, -2.f), Vec3(0, 0, -1), 9.f).point.z;
    std::printf("  poured down a shaft: heap to %.2f m in it, %.2f m 1.5 m along the tunnel; %.4f kg error, %.3f m3 left\n", inTunnel, beside, w.field.TotalMass() - m0 - (l.Mass() - d.left.Mass()), d.left.Total());
    Check(inTunnel > -3.2f && beside > -3.3f && beside < inTunnel - 0.4f, "the heap lies in the tunnel and falls away along it");
    Check(std::fabs(w.field.TotalMass() - m0 - (double(l.Mass()) - d.left.Mass())) < 0.05, "with all its mass");
    // Over an edge: from the rim of a pit the soil falls to its bottom.
    VolumeField pit(Plain(ESoil::Clay, 0.3f, -1.f));
    pit.Excavate(VolumeBrush::MakeBox(Vec3(4.f, 0.f, -1.f), Quat(), Vec3(3.f, 3.f, 3.f)), kAny);
    const double p0 = pit.TotalMass();
    const VolumeDump over = pit.Deposit(Vec3(0.7f, 0.f, 1.f), l);
    const float foot = pit.Raycast(Vec3(1.6f, 0.f, 1.f), Vec3(0, 0, -1), 9.f).point.z, rim = pit.Raycast(Vec3(0.6f, 0.f, 3.f), Vec3(0, 0, -1), 9.f).point.z;
    std::printf("  poured at the rim of a 4 m pit: %.2f m high at the rim, %.2f m at the foot of the wall\n", rim, foot);
    Check(foot > -3.7f && foot < -1.f && rim < 1.2f && std::fabs(pit.TotalMass() - p0 - l.Mass() + over.left.Mass()) < 0.05, "most of it falls into the pit; the mass is right");
    // Everything around a closed pocket is full.
    VolumeField pocket(Plain(ESoil::Clay, 0.3f, -1.f));
    pocket.Excavate(VolumeBrush::MakeSphere(Vec3(0.f, 0.f, -3.f), 0.8f), kAny);
    const double q0 = pocket.TotalMass();
    const VolumeDump full = pocket.Deposit(Vec3(0.f, 0.f, -3.f), l);
    std::printf("  5 m3 into a closed pocket of %.2f m3: %.2f m3 did not fit\n", 4.18879 * 0.512, full.left.Total());
    Check(full.left.Total() > 2.5f && std::fabs(pocket.TotalMass() - q0 - full.mass) < 0.05 && std::fabs(full.mass + full.left.Mass() - l.Mass()) < 0.05, "what does not fit is given back");
    c = CheckClosed(w);
    Check(c.open == 0 && c.differing == 0, "closed after all of it");
    Vec3 inside(0.f, 0.f, -0.8f);
    const bool pushed = w.field.PushOut(inside, 0.3f);
    std::printf("  a ball inside the roof is pushed to %.2f %.2f %.2f\n", inside.x, inside.y, inside.z);
    Check(pushed && w.field.Distance(inside) > 0.28f, "a ball in the ground is pushed into the open");
}

static void TestEdges()
{
    std::printf("The rim of the volume, and beyond\n");
    World w(Site());
    std::mt19937 rng(11);
    const auto roll = [&](float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.f; };
    double worst = 0.0;
    long long open = 0;
    SoilLoad l;
    l.volume[int(ESoil::Sand)] = 1.5f;
    l.volume[int(ESoil::Rubble)] = 0.5f;
    l.moisture = 0.1f;
    // Every side, every corner, below the bottom, above the top and far outside.
    for (int i = 0; i < 120; ++i)
    {
        const float far = i % 5 == 4 ? 60.f : 12.6f;
        const Vec3 p(i % 3 == 1 ? roll(-12.f, 12.f) : (i & 1 ? far : -far), i % 3 == 0 ? roll(-12.f, 12.f) : (i & 2 ? far : -far), roll(-9.f, 5.f));
        const double before = w.field.TotalMass();
        const VolumeDig d = w.field.Excavate(i % 4 < 2 ? VolumeBrush::MakeSphere(p, roll(0.3f, 2.f)) : VolumeBrush::MakeCapsule(p, p * 0.7f, 0.6f), kAny);
        w.Update(d.chunks);
        const VolumeDump u = w.field.Deposit(p, l);
        w.Update(u.chunks);
        w.Update(w.field.Compact(p, 0.8f, 3e5f).chunks);
        worst = std::max(worst, std::fabs(w.field.TotalMass() - before + d.mass - (double(l.Mass()) - u.left.Mass())));
        if (i % 10 == 9) open += CheckClosed(w).open;
    }
    int out = 0;
    for (int z = 0; z < w.field.CellsZ(); ++z) for (int y = 0; y < w.field.CellsY(); ++y) for (int x = 0; x < w.field.CellsX(); ++x)
        if (x < 2 || y < 2 || z < 2 || x > w.field.CellsX() - 3 || y > w.field.CellsY() - 3 || z > w.field.CellsZ() - 3) out += w.field.At(x, y, z).distance < 0;
    std::printf("  120 digs, dumps and presses: largest mass error %.4f kg, %d samples of ground outside\n", worst, out);
    Check(worst < 0.06 && open == 0 && out == 0, "mass kept, mesh closed, nothing leaves the volume");
    // Nonsense must do nothing.
    const float nan = std::nanf(""), inf = INFINITY;
    const double m0 = w.field.TotalMass();
    for (const Vec3& p : {Vec3(nan, 0, 0), Vec3(0, inf, 0), Vec3(1e30f, -1e30f, 1e30f)})
    {
        w.field.Excavate(VolumeBrush::MakeSphere(p, 1.f), kAny);
        const VolumeDump u = w.field.Deposit(p, SoilLoad());
        w.field.Compact(p, 1.f, 1e5f);
        w.field.Distance(p.x == p.x ? p : Vec3());
        (void)u;
    }
    Check(w.field.TotalMass() == m0, "impossible places change nothing");
}

static void TestCompact()
{
    std::printf("Pressing loose soil\n");
    for (ESoil s : {ESoil::Topsoil, ESoil::Sand, ESoil::Clay})
    {
        VolumeField f(Plain(s, 0.2f, 0.05f));
        const double m0 = f.TotalMass(), v0 = f.Volume();
        const float was = EvaluateSoil(s, 0.2f, f.Nearest(Vec3(0, 0, -0.2f)).compaction / 255.f).Penetration(0.f);
        float sink = 0.f;
        double worst = 0.0;
        for (int i = 0; i < 6; ++i) { const VolumePress p = f.Compact(Vec3(0.f, 0.f, 0.2f), 0.8f, 4e5f); sink += p.sinkage; worst = std::max(worst, std::fabs(p.massError)); }
        const float z = f.Raycast(Vec3(0.f, 0.f, 2.f), Vec3(0, 0, -1), 5.f).point.z, now = EvaluateSoil(s, 0.2f, f.Nearest(Vec3(0, 0, z - 0.2f)).compaction / 255.f).Penetration(0.f);
        const VolumePress more = f.Compact(Vec3(0.f, 0.f, 0.2f), 0.8f, 4e5f);
        std::printf("  soil %d: sinks %.3f m, volume %.3f m3 less, mass error %.4f kg, resistance %.0f -> %.0f kPa\n", int(s), -z, v0 - f.Volume(), f.TotalMass() - m0, was / 1000, now / 1000);
        Check(z < -0.03f && v0 - f.Volume() > 0.05 && std::fabs(f.TotalMass() - m0) < 0.1 && worst < 0.05, "sinks, takes less room, keeps its mass");
        Check(now > was * 1.2f && more.sinkage < 0.002f, "gets harder, and stops when the pressure is carried");
    }
}

static void TestSave()
{
    std::printf("Saving\n");
    World w(Site());
    std::mt19937 rng(3);
    const auto roll = [&](float a, float b) { return a + (b - a) * float(rng() >> 8) / 16777216.f; };
    for (int i = 0; i < 40; ++i)
    {
        const Vec3 p(roll(-6.f, 6.f), roll(-6.f, 6.f), roll(-3.f, 0.5f));
        const VolumeDig d = w.field.Excavate(VolumeBrush::MakeSphere(p, roll(0.3f, 1.f)), kAny);
        w.Update(d.chunks);
        if (i % 4 == 0) w.Update(w.field.Deposit(p + Vec3(2.f, 0.f, 3.f), d.load).chunks);
    }
    std::vector<uint8_t> file, again;
    double t0 = Ms();
    w.field.Save(file);
    const double saveMs = Ms() - t0;
    int modified = 0;
    for (int c = 0; c < w.field.ChunkCount(); ++c) modified += w.field.ChunkModified(c);
    World other(Site());
    other.Update(other.field.Excavate(VolumeBrush::MakeSphere(Vec3(9.f, 9.f, 0.f), 2.f), kAny).chunks); // must go away
    std::vector<int> changed;
    std::string why;
    t0 = Ms();
    const bool ok = other.field.Load(file.data(), file.size(), changed, &why);
    std::printf("  %d of %d chunks, %.1f KB (%.1f KB raw), saved in %.1f ms, loaded in %.1f ms %s\n", modified, w.field.ChunkCount(), file.size() / 1024.0, modified * 4096 * 6 / 1024.0, saveMs, Ms() - t0, why.c_str());
    other.Update(changed);
    bool same = ok;
    for (int c = 0; c < w.field.ChunkCount(); ++c) same = same && Same(w.mesh[c], other.mesh[c]);
    other.field.Save(again);
    Check(same && again == file && other.field.TotalMass() == w.field.TotalMass(), "loaded world is identical: samples, meshes, mass");
    Check(modified < w.field.ChunkCount() / 2, "untouched chunks are not saved");

    // Damaged files. After each refusal the world must be as before.
    int accepted = 0, tried = 0, touched = 0;
    const auto attempt = [&](std::vector<uint8_t> bad)
    {
        ++tried;
        accepted += other.field.Load(bad.data(), bad.size(), changed, &why);
        if (tried % 25 == 0) { other.field.Save(again); touched += again != file; }
    };
    const auto resign = [](std::vector<uint8_t>& f) // a forger can write a right checksum
    {
        uint64_t h = 14695981039346656037ull, n = f.size() - 40;
        for (size_t i = 40; i < f.size(); ++i) h = (h ^ f[i]) * 1099511628211ull;
        std::memcpy(&f[16], &n, 8);
        std::memcpy(&f[24], &h, 8);
    };
    attempt({});
    for (size_t cut : {size_t(1), size_t(39), size_t(40), file.size() / 2, file.size() - 1}) attempt(std::vector<uint8_t>(file.begin(), file.begin() + std::ptrdiff_t(cut)));
    for (int i = 0; i < 300; ++i) { auto b = file; b[rng() % b.size()] ^= uint8_t(1 + rng() % 255); attempt(b); }
    { auto b = file; b.push_back(0); attempt(b); resign(b); attempt(b); }
    Check(accepted == 0, "every shortened or changed file is refused");
    // With a correct checksum: the content itself is checked. A changed value may be legal, so count only that nothing breaks.
    int legal = 0;
    for (int i = 0; i < 300; ++i)
    {
        auto b = file;
        for (int k = 0; k < 3; ++k) b[40 + rng() % (b.size() - 40)] = uint8_t(rng());
        resign(b);
        World t(Site());
        if (i < 40)
        {
            if (!t.field.Load(b.data(), b.size(), changed, &why)) continue;
            ++legal;
            t.Update(changed);
            for (int c = 0; c < t.field.ChunkCount(); ++c) t.Build(c);
            touched += CheckClosed(t).open != 0;
        }
        else { std::vector<int> x; VolumeField probe(Plain(ESoil::Clay, 0.f, -1.f)); touched += probe.Load(b.data(), b.size(), x, &why); break; }
    }
    std::printf("  %d damaged files refused, %d of 40 forged ones legal and still closed\n", tried - accepted, legal);
    Check(touched == 0, "refusals change nothing, a forged file cannot open the mesh, another configuration is refused");
    VolumeConfig bad = Site();
    bad.voxel = 0.f;
    Check(!CheckVolumeConfig(bad, &why) && CheckVolumeConfig(Site()), "impossible configurations are refused");
}

static void TestThreads()
{
    std::printf("Threads and time\n");
    for (int cells : {16, 32})
    {
        VolumeConfig cfg = Site();
        if (cells == 32) { cfg.chunkCells = 32; cfg.chunksX = cfg.chunksY = 3; cfg.chunksZ = 2; }
        World w(cfg);
        for (int i = 0; i < 30; ++i) w.Update(w.field.Excavate(VolumeBrush::MakeSphere(Vec3(std::cos(float(i)) * 6.f, std::sin(float(i)) * 6.f, -0.1f * i), 1.f), kAny).chunks);
        std::vector<std::shared_ptr<const VolumeSnapshot>> in;
        double t0 = Ms();
        for (int c = 0; c < w.field.ChunkCount(); ++c) in.push_back(w.field.Snapshot(c));
        const double snap = (Ms() - t0) / in.size();
        std::vector<VolumeMesh> out(in.size());
        std::vector<std::thread> pool;
        for (int t = 0; t < 8; ++t) pool.emplace_back([&, t] { for (size_t c = t; c < in.size(); c += 8) BuildVolumeMesh(*in[c], out[c]); });
        for (auto& t : pool) t.join();
        bool same = true;
        double sum = 0.0, worst = 0.0;
        int full = 0;
        for (size_t c = 0; c < in.size(); ++c)
        {
            same = same && Same(out[c], w.mesh[c]);
            if (w.mesh[c].triangles.empty()) continue;
            VolumeMesh m;
            double best = 1e9;
            for (int k = 0; k < 5; ++k) { t0 = Ms(); BuildVolumeMesh(*in[c], m); best = std::min(best, Ms() - t0); }
            sum += best; worst = std::max(worst, best); ++full;
        }
        std::printf("  chunks of %d: snapshot %.3f ms, mesh %.3f ms mean, %.3f ms worst (%d with a surface)\n", cells, snap, sum / full, worst, full);
        Check(same, "eight threads give the same meshes as one");
        Check(sum / full < (cells == 16 ? 3.0 : 20.0), "a chunk meshes in a fraction of a frame");
    }
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    TestTable();
    TestGround();
    TestManyDigs();
    TestTool();
    TestHeap();
    TestCaves();
    TestEdges();
    TestCompact();
    TestSave();
    TestThreads();
    std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}