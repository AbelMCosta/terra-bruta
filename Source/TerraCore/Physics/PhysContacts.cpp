// External forces, broadphase grid, contact generation, soil reaction, sleeping.
#include "PhysWorld.h"

namespace terra
{
namespace phys
{
constexpr float kCell = 4.f;
constexpr int kMaxCells = 64; // bodies covering more cells are tested against everything
constexpr uint32_t kPointBits = 12;

static int CellOf(float v) { return int(std::floor(v / kCell)); }

float World::SoilGrip(ESoil soil, float moisture) const
{
    const float f = Clamp(moisture, 0.f, 1.f) * float(kSoilSteps - 1);
    const int i = std::min(int(f), kSoilSteps - 2);
    const float* g = Grip[int(soil) < kSoilCount ? int(soil) : 0];
    return Lerp(g[i], g[i + 1], f - float(i));
}

void World::ApplyExternalForces(float h)
{
    for (Body& b : Bodies)
    {
        if (!b.used) continue;
        if (b.Kinematic() || b.sleeping) { b.force = {}; b.torque = {}; continue; }
        b.force.z -= b.mass * kGravity;
        float drag = 0.f;
        b.inWater = false;
        if (!(b.flags & BodyNoTerrain))
        {
            const TerrainSample s = Ground.Sample(b.xf.pos.x, b.xf.pos.y);
            const float surface = s.height + s.waterDepth;
            if (s.waterDepth > 0.02f && b.lo.z < surface)
            {
                // Two half-volumes per shape along its longest axis: long logs level out.
                float submerged = 0.f;
                for (const WShape& w : b.world)
                {
                    Vec3 arm = w.ax[0] * (w.hh * 0.6f);
                    float vol = kPi * w.r * w.r * (4.f / 3.f * w.r + 2.f * w.hh);
                    if (w.type == Shape::Box)
                    {
                        vol = 8.f * w.he.x * w.he.y * w.he.z;
                        const int k = w.he.x >= w.he.y && w.he.x >= w.he.z ? 0 : (w.he.y >= w.he.z ? 1 : 2);
                        arm = w.ax[k] * (0.5f * (k == 0 ? w.he.x : (k == 1 ? w.he.y : w.he.z)));
                    }
                    const float half = std::max(0.02f, 0.5f * (w.hi.z - w.lo.z) - std::fabs(arm.z));
                    for (int e = -1; e <= 1; e += 2)
                    {
                        const Vec3 p = w.c + arm * float(e);
                        const float f = Clamp((surface - (p.z - half)) / (2.f * half), 0.f, 1.f) * vol * 0.5f;
                        submerged += f;
                        const Vec3 up(0.f, 0.f, 1000.f * kGravity * f);
                        b.force += up;
                        b.torque += Cross(p - b.xf.pos, up);
                    }
                }
                const float frac = b.volume > 0.f ? submerged / b.volume : 0.f;
                drag = 1.5f * frac * std::min(3.f, 1000.f * b.volume / b.mass);
                b.inWater = frac > 0.3f;
            }
        }
        b.v += b.force * (b.invMass * h);
        // Gyroscopic term: one implicit Newton step in body space (stable for thin fast bodies).
        Vec3 w = b.xf.rot.Unrotate(b.w);
        const Vec3& I = b.inertia;
        const Vec3 Iw(I.x * w.x, I.y * w.y, I.z * w.z);
        const Vec3 f = Cross(w, Iw) * h;
        // J = I + h * (skew(w) * I - skew(I w))
        const Vec3 r0(I.x, h * (-w.z * I.y + Iw.z), h * (w.y * I.z - Iw.y));
        const Vec3 r1(h * (w.z * I.x - Iw.z), I.y, h * (-w.x * I.z + Iw.x));
        const Vec3 r2(h * (-w.y * I.x + Iw.y), h * (w.x * I.y - Iw.x), I.z);
        const Vec3 c12 = Cross(r1, r2);
        const float det = Dot(r0, c12);
        if (std::fabs(det) > 1e-20f)
            w -= (c12 * f.x + Cross(r2, r0) * f.y + Cross(r0, r1) * f.z) / det;
        b.w = b.xf.rot.Rotate(w) + b.invI * (b.torque * h);
        b.v *= 1.f / (1.f + h * (b.linDamp + drag));
        b.w *= 1.f / (1.f + h * (b.angDamp + drag));
        const float vs = LengthSq(b.v), ws = LengthSq(b.w);
        if (vs > 150.f * 150.f) b.v *= 150.f / std::sqrt(vs);
        if (ws > 60.f * 60.f) b.w *= 60.f / std::sqrt(ws);
        b.force = {};
        b.torque = {};
    }
}

// ---- broadphase ----

void World::FindPairs()
{
    Pairs.clear();
    Cells.clear();
    Large.clear();
    auto test = [this](int i, int j)
    {
        const Body& a = Bodies[size_t(i)];
        const Body& b = Bodies[size_t(j)];
        if ((a.Kinematic() || a.sleeping) && (b.Kinematic() || b.sleeping)) return;
        if (a.group != 0 && a.group == b.group) return;
        if (!Overlap(a.lo, a.hi, b.lo, b.hi, kMargin)) return;
        Pairs.push_back((uint64_t(std::min(i, j)) << 32) | uint64_t(std::max(i, j)));
    };
    auto fill = [this]()
    {
        for (size_t i = 0; i < Bodies.size(); ++i)
        {
            const Body& b = Bodies[i];
            if (!b.used || b.shapes.empty()) continue;
            const int x0 = CellOf(b.lo.x - kMargin), x1 = CellOf(b.hi.x), y0 = CellOf(b.lo.y - kMargin), y1 = CellOf(b.hi.y);
            if (int64_t(x1 - x0 + 1) * int64_t(y1 - y0 + 1) > kMaxCells) { Large.push_back(int(i)); continue; }
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) Cells.push_back({x, y, int(i)});
        }
    };
    fill();
    std::sort(Cells.begin(), Cells.end(), [](const CellEntry& l, const CellEntry& r)
    { return l.cx != r.cx ? l.cx < r.cx : (l.cy != r.cy ? l.cy < r.cy : l.body < r.body); });

    // A body woken by a touch may touch others in turn; whole islands wake at once, so few rounds do.
    for (int round = 0; round < 6; ++round)
    {
        Pairs.clear();
        for (size_t s = 0; s < Cells.size();)
        {
            size_t e = s + 1;
            while (e < Cells.size() && Cells[e].cx == Cells[s].cx && Cells[e].cy == Cells[s].cy) ++e;
            for (size_t i = s; i < e; ++i)
                for (size_t j = i + 1; j < e; ++j) test(Cells[i].body, Cells[j].body);
            s = e;
        }
        for (size_t i = 0; i < Large.size(); ++i)
            for (size_t k = 0; k < Bodies.size(); ++k)
                if (Bodies[k].used && int(k) != Large[i] && !Bodies[k].shapes.empty()) test(Large[i], int(k));
        std::sort(Pairs.begin(), Pairs.end());
        Pairs.erase(std::unique(Pairs.begin(), Pairs.end()), Pairs.end());
        if (!NoCollide.empty())
            Pairs.erase(std::remove_if(Pairs.begin(), Pairs.end(), [this](uint64_t k)
            { return std::binary_search(NoCollide.begin(), NoCollide.end(), k); }), Pairs.end());

        bool woke = false;
        for (uint64_t k : Pairs)
        {
            const int i = int(k >> 32), j = int(k & 0xFFFFFFFFu);
            if (Bodies[size_t(i)].sleeping == Bodies[size_t(j)].sleeping) continue;
            bool touch = false;
            for (const WShape& a : Bodies[size_t(i)].world)
                for (const WShape& b : Bodies[size_t(j)].world)
                {
                    ManifoldPoint m[kMaxManifold];
                    if (!touch && Collide(a, b, 0.f, m) > 0) touch = true;
                }
            if (!touch) continue;
            Wake(Bodies[size_t(i)].sleeping ? i : j);
            woke = true;
        }
        if (!woke) break;
    }
    // Pairs still half asleep are close but not touching.
    Pairs.erase(std::remove_if(Pairs.begin(), Pairs.end(), [this](uint64_t k)
    { return Bodies[size_t(k >> 32)].sleeping || Bodies[size_t(k & 0xFFFFFFFFu)].sleeping; }), Pairs.end());
}

// ---- contacts ----

void World::AddContact(int a, int b, const ManifoldPoint& m, uint32_t feature)
{
    std::vector<Contact>& list = b < 0 ? GroundC : PairC;
    list.emplace_back();
    Contact& c = list.back();
    const Body& A = Bodies[size_t(a)];
    c.a = a;
    c.b = b;
    c.feature = feature;
    c.p = m.p;
    c.n = m.n;
    c.sep = m.sep;
    c.localA = A.xf.ToLocal(m.p);
    if (b < 0)
    {
        const TerrainSample s = Ground.Sample(m.p.x, m.p.y);
        c.mu = std::min(A.friction, SoilGrip(s.soil, s.moisture));
        c.rest = A.restitution * Lerp(0.3f, 1.f, s.soil == ESoil::Bedrock ? 1.f : s.compaction);
        const WShape& w = A.world[feature >> kPointBits];
        if (w.type != Shape::Box) c.roll = w.r * Lerp(0.12f, 0.02f, Clamp(s.compaction, 0.f, 1.f));
        for (int i = A.groundFirst; i < A.groundFirst + A.groundCount && i < int(GroundPrev.size()); ++i)
        {
            const Contact& o = GroundPrev[size_t(i)];
            if (o.a != a || o.feature != feature) continue;
            c.jn = o.jn;
            // Tangent impulse is carried over as a world vector (the tangents may have turned).
            const Vec3 t = o.dir[1] * o.jt[0] + o.dir[2] * o.jt[1];
            c.dir[1] = t;
            break;
        }
        return;
    }
    const Body& B = Bodies[size_t(b)];
    c.key = (uint64_t(a) << 32) | uint64_t(b);
    c.mu = std::sqrt(std::max(0.f, A.friction * B.friction));
    c.rest = std::max(A.restitution, B.restitution);
    const WShape& wa = A.world[feature >> 16];
    const WShape& wb = B.world[feature & 0xFFFFu];
    c.roll = 0.03f * std::max(wa.type == Shape::Box ? 0.f : wa.r, wb.type == Shape::Box ? 0.f : wb.r);
    auto it = std::lower_bound(PairPrev.begin(), PairPrev.end(), c.key,
                               [](const Contact& l, uint64_t k) { return l.key < k; });
    float best = 0.06f * 0.06f;
    Contact* match = nullptr;
    for (; it != PairPrev.end() && it->key == c.key; ++it)
    {
        if (it->feature != feature) continue;
        const float d = LengthSq(it->localA - c.localA);
        if (d < best) { best = d; match = &*it; }
    }
    if (match)
    {
        c.jn = match->jn;
        c.dir[1] = match->dir[1] * match->jt[0] + match->dir[2] * match->jt[1];
        match->feature = ~0u; // used once
    }
}

void World::GroundBox(int index, uint32_t shape)
{
    const WShape w = Bodies[size_t(index)].world[shape];
    const Vec3 ex = w.ax[0] * w.he.x, ey = w.ax[1] * w.he.y, ez = w.ax[2] * w.he.z;
    float gap[8]; // vertical distance corner - ground
    auto add = [&](const Vec3& p, float vertical, uint32_t point)
    {
        if (vertical > 3.f * kMargin) return;
        ManifoldPoint m;
        m.n = Ground.Sample(p.x, p.y).normal;
        m.sep = vertical * m.n.z;
        m.p = p;
        if (m.sep <= kMargin) AddContact(index, -1, m, (shape << kPointBits) | point);
    };
    for (uint32_t i = 0; i < 8; ++i)
    {
        const Vec3 p = w.c + ex * (i & 1 ? 1.f : -1.f) + ey * (i & 2 ? 1.f : -1.f) + ez * (i & 4 ? 1.f : -1.f);
        gap[i] = p.z - Ground.HeightAt(p.x, p.y);
        add(p, gap[i], i);
    }
    // Points inside the downward faces catch ridges and stones between the corners. They only
    // count when the ground there is higher than the corners suggest.
    const float spacing = std::max(0.3f, 1.5f * Ground.CellSize());
    for (int f = 0; f < 3; ++f)
    {
        if (std::fabs(w.ax[f].z) < 0.2f) continue;
        const float side = w.ax[f].z > 0.f ? -1.f : 1.f;
        const int u = (f + 1) % 3, v = (f + 2) % 3;
        const float hu = u == 0 ? w.he.x : (u == 1 ? w.he.y : w.he.z), hv = v == 0 ? w.he.x : (v == 1 ? w.he.y : w.he.z);
        const float hf = f == 0 ? w.he.x : (f == 1 ? w.he.y : w.he.z);
        const int nu = std::min(8, std::max(1, int(2.f * hu / spacing))), nv = std::min(8, std::max(1, int(2.f * hv / spacing)));
        const uint32_t base = side > 0.f ? 1u << f : 0u;
        for (int i = 0; i <= nu; ++i)
            for (int j = 0; j <= nv; ++j)
            {
                if ((i == 0 || i == nu) && (j == 0 || j == nv)) continue;
                const float a = float(i) / float(nu), b = float(j) / float(nv);
                const float g0 = Lerp(gap[base], gap[base | (1u << u)], a);
                const float g1 = Lerp(gap[base | (1u << v)], gap[base | (1u << u) | (1u << v)], a);
                const float expected = Lerp(g0, g1, b);
                const Vec3 p = w.c + w.ax[f] * (side * hf) + w.ax[u] * (hu * (2.f * a - 1.f)) + w.ax[v] * (hv * (2.f * b - 1.f));
                const float g = p.z - Ground.HeightAt(p.x, p.y);
                if (g < expected - 0.01f) add(p, g, 8u + uint32_t(f) * 81u + uint32_t(i * 9 + j));
            }
    }
}

void World::GroundRound(int index, uint32_t shape)
{
    const WShape w = Bodies[size_t(index)].world[shape];
    ManifoldPoint m;
    if (w.type == Shape::Sphere)
    {
        if (SphereTerrain(Ground, w.c, w.r, kMargin, m)) AddContact(index, -1, m, shape << kPointBits);
        return;
    }
    const int n = std::min(16, std::max(1, int(2.f * w.hh / std::max(0.5f, w.r))));
    float ends[2] = {1.f, 1.f};
    for (int e = 0; e < 2; ++e)
        if (SphereTerrain(Ground, w.c + w.ax[0] * (e ? w.hh : -w.hh), w.r, kMargin, m) || m.sep != 0.f)
        {
            ends[e] = m.sep;
            if (m.sep <= kMargin) AddContact(index, -1, m, (shape << kPointBits) | uint32_t(e));
            m = ManifoldPoint();
        }
    for (int i = 1; i < n; ++i)
    {
        const float t = float(i) / float(n);
        if (!SphereTerrain(Ground, w.c + w.ax[0] * (w.hh * (2.f * t - 1.f)), w.r, kMargin, m)) continue;
        if (m.sep < Lerp(ends[0], ends[1], t) - 0.01f) AddContact(index, -1, m, (shape << kPointBits) | uint32_t(1 + i));
    }
}

void World::FindGroundContacts()
{
    GroundC.clear();
    for (size_t i = 0; i < Bodies.size(); ++i)
    {
        Body& b = Bodies[i];
        if (!b.used || b.sleeping) continue;
        const int first = int(GroundC.size());
        if (b.Dynamic() && !(b.flags & BodyNoTerrain))
            for (size_t s = 0; s < b.world.size(); ++s)
            {
                const WShape& w = b.world[s];
                // Quick reject: even a 3:1 slope cannot reach up to the shape.
                const float half = 0.5f * std::max(w.hi.x - w.lo.x, w.hi.y - w.lo.y);
                if (w.lo.z - Ground.HeightAt(w.c.x, w.c.y) > 4.f * half + 1.f) continue;
                if (w.type == Shape::Box) GroundBox(int(i), uint32_t(s));
                else GroundRound(int(i), uint32_t(s));
            }
        b.groundFirst = first;
        b.groundCount = int(GroundC.size()) - first;
    }
}

void World::FindBodyContacts()
{
    PairC.clear();
    for (uint64_t k : Pairs)
    {
        const int i = int(k >> 32), j = int(k & 0xFFFFFFFFu);
        const std::vector<WShape>& sa = Bodies[size_t(i)].world;
        const std::vector<WShape>& sb = Bodies[size_t(j)].world;
        for (size_t x = 0; x < sa.size(); ++x)
            for (size_t y = 0; y < sb.size(); ++y)
            {
                ManifoldPoint m[kMaxManifold];
                const int n = Collide(sa[x], sb[y], kMargin, m);
                for (int q = 0; q < n; ++q) AddContact(i, j, m[q], uint32_t(x << 16) | uint32_t(y));
            }
    }
}

// ---- after solving ----

void World::EmitEvents()
{
    auto emit = [this](const std::vector<Contact>& list)
    {
        for (size_t i = 0; i < list.size();)
        {
            ContactEvent e;
            Vec3 n;
            const int a = list[i].a, b = list[i].b;
            for (; i < list.size() && list[i].a == a && list[i].b == b; ++i)
            {
                e.impulse += list[i].jn;
                e.point += list[i].p * list[i].jn;
                n += list[i].n * list[i].jn;
            }
            if (e.impulse <= 0.f) continue;
            e.a = Bodies[size_t(a)].id;
            e.b = b < 0 ? 0 : Bodies[size_t(b)].id;
            e.point = e.point / e.impulse;
            e.normal = Normalize(n);
            Events.push_back(e);
        }
    };
    emit(GroundC);
    emit(PairC);
}

void World::PressSoil(float h)
{
    // Heavy props dent and compact the soil. Vehicles and characters do it themselves.
    for (const Contact& c : GroundC)
    {
        const Body& b = Bodies[size_t(c.a)];
        if (c.jn <= 0.f || b.tag == TagVehicle || b.tag == TagTrailer || b.tag == TagCharacter) continue;
        const WShape& w = b.world[c.feature >> kPointBits];
        const float size = w.type == Shape::Box ? std::min(w.he.x, std::min(w.he.y, w.he.z)) : w.r;
        const float r = Clamp(size * 0.4f, 0.08f, 0.5f);
        const float pressure = c.jn / (h * kPi * r * r);
        if (pressure > 40000.f) Ground.Compact(c.p, r, std::min(pressure, 2.0e6f), h);
    }
}

void World::CheckSupports()
{
    for (size_t i = 0; i < Bodies.size(); ++i)
    {
        const Body& b = Bodies[i];
        if (!b.used || !b.sleeping) continue;
        for (const Support& s : b.supports)
            if (std::fabs(Ground.HeightAt(s.x, s.y) - s.h) > 0.004f) { Wake(int(i)); break; }
    }
}

void World::UpdateSleep(float h)
{
    const size_t n = Bodies.size();
    Parent.resize(n);
    for (size_t i = 0; i < n; ++i) Parent[i] = int(i);
    auto root = [this](int i)
    {
        while (Parent[size_t(i)] != i) i = Parent[size_t(i)] = Parent[size_t(Parent[size_t(i)])];
        return i;
    };
    auto join = [&](int a, int b)
    {
        if (b < 0 || Bodies[size_t(a)].Kinematic() || Bodies[size_t(b)].Kinematic()) return;
        a = root(a);
        b = root(b);
        if (a != b) Parent[size_t(std::max(a, b))] = std::min(a, b);
    };
    for (const Contact& c : PairC) join(c.a, c.b);
    for (const Joint& j : Joints)
        if (j.used) join(j.a, j.b);

    IslandStill.assign(n, 1e9f);
    for (size_t i = 0; i < n; ++i)
    {
        Body& b = Bodies[i];
        if (!b.used || b.sleeping || b.Kinematic()) continue;
        const float reach = 0.5f * Length(b.hi - b.lo);
        const float speed = Length(b.v) + Length(b.w) * std::min(reach, 2.f);
        b.still = speed < 0.04f && !b.inWater && !(b.flags & BodyNoTerrain) ? b.still + h : 0.f;
        float& s = IslandStill[size_t(root(int(i)))];
        s = std::min(s, b.still);
    }
    // A moving kinematic body keeps what it touches awake.
    for (const Contact& c : PairC)
        for (int k = 0; k < 2; ++k)
        {
            const Body& kin = Bodies[size_t(k ? c.b : c.a)];
            if (kin.Kinematic() && LengthSq(kin.v) + LengthSq(kin.w) > 1e-6f) IslandStill[size_t(root(k ? c.a : c.b))] = 0.f;
        }
    const uint32_t base = NextIsland;
    for (size_t i = 0; i < n; ++i)
    {
        Body& b = Bodies[i];
        if (!b.used || b.sleeping || b.Kinematic()) continue;
        const int r = root(int(i));
        if (IslandStill[size_t(r)] < kSleepTime || IslandStill[size_t(r)] > 1e8f) continue;
        b.sleeping = true;
        b.v = {};
        b.w = {};
        b.island = base + uint32_t(r);
        NextIsland = std::max(NextIsland, b.island + 1);
        b.supports.clear();
        for (int k = b.groundFirst; k < b.groundFirst + b.groundCount; ++k)
        {
            const Vec3& p = GroundC[size_t(k)].p;
            b.supports.push_back({p.x, p.y, Ground.HeightAt(p.x, p.y)});
        }
        b.groundCount = 0;
        UpdateWorld(b); // queries see the final pose
    }
}
} // namespace phys
} // namespace terra
