// Physical behaviour of Source/TerraCore/Physics. Run: Tools\test_core.ps1 -Test physics -Dirs Terrain,Physics
#include "IPhysics.h"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>

using namespace terra;

static int gFailures = 0;
static void Check(bool ok, const char* what)
{
    std::printf("  [%s] %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) ++gFailures;
}

// Analytic ground: exact slopes and steps, unaffected by erosion.
class FakeTerrain final : public ITerrain
{
public:
    std::function<float(float, float)> H = [](float, float) { return 0.f; };
    ESoil Soil = ESoil::Bedrock;
    float Water = 0.f;
    int CellsX() const override { return 401; }
    int CellsY() const override { return 401; }
    float CellSize() const override { return 0.25f; }
    Vec3 Origin() const override { return {-50.f, -50.f, 0.f}; }
    float HeightAt(float x, float y) const override { return H(x, y); }
    TerrainSample Sample(float x, float y) const override
    {
        TerrainSample s;
        s.height = H(x, y);
        s.normal = Normalize({H(x - 0.1f, y) - H(x + 0.1f, y), H(x, y - 0.1f) - H(x, y + 0.1f), 0.2f});
        s.soil = Soil;
        s.compaction = 0.5f;
        s.waterDepth = Water;
        return s;
    }
    TerrainHit Raycast(const Vec3& from, const Vec3& dir, float maxDistance) const override
    {
        TerrainHit h;
        for (float t = 0.f; t < maxDistance; t += 0.02f)
        {
            const Vec3 p = from + dir * t;
            if (p.z > H(p.x, p.y)) continue;
            h.hit = true; h.distance = t; h.point = p; h.normal = Sample(p.x, p.y).normal;
            break;
        }
        return h;
    }
    ESoil SoilAtDepth(float, float, float) const override { return Soil; }
    EdgeResult CutEdge(const EdgeStroke&) override { return {}; }
    void Deposit(const Vec3&, float, const SoilLoad&) override {}
    float Compact(const Vec3&, float, float, float) override { return 0.f; }
    void Shear(const Vec3&, float, const Vec3&, float, float) override {}
    float Fracture(const Vec3&, float, float) override { return 0.f; }
    void SetHeight(int, int, float) override {}
    void Step(float) override {}
    void SetRain(float) override {}
    float Rain() const override { return 0.f; }
    void AddWater(const Vec3&, float, float) override {}
    int ChunkCells() const override { return 64; }
    void ConsumeDirtyChunks(std::vector<int>& o) override { o.clear(); }
    const std::vector<Clod>& Clods() const override { return None; }
    double TotalMass() const override { return 0.0; }
    void Save(std::vector<uint8_t>&) const override {}
    bool Load(const uint8_t*, size_t) override { return false; }
private:
    std::vector<Clod> None;
};

static BodyDef BoxDef(const Vec3& pos, const Vec3& half, float mass)
{
    BodyDef d;
    d.mass = mass;
    d.inertia = Vec3(half.y * half.y + half.z * half.z, half.x * half.x + half.z * half.z, half.x * half.x + half.y * half.y) * (mass / 3.f);
    d.transform.pos = pos;
    Shape s;
    s.type = Shape::Box;
    s.halfExtents = half;
    d.shapes.push_back(s);
    return d;
}
static BodyDef SphereDef(const Vec3& pos, float r, float mass)
{
    BodyDef d;
    d.mass = mass;
    d.inertia = Vec3(1.f, 1.f, 1.f) * (0.4f * mass * r * r);
    d.transform.pos = pos;
    Shape s;
    s.radius = r;
    d.shapes.push_back(s);
    return d;
}
static void Run(IPhysics& p, float seconds) { for (int i = 0; i < int(seconds * 60.f + 0.5f); ++i) p.Tick(1.f / 60.f); }

static void FreeFall()
{
    std::printf("free fall\n");
    FakeTerrain t;
    t.H = [](float, float) { return -100.f; };
    auto p = CreatePhysics(t);
    BodyDef d = SphereDef({0.f, 0.f, 0.f}, 0.5f, 10.f);
    d.linearDamping = 0.f;
    const BodyId b = p->CreateBody(d);
    Run(*p, 1.f);
    const BodyState s = p->GetState(b);
    std::printf("  z %.4f (exact -4.905), v %.4f (exact -9.81)\n", s.transform.pos.z, s.vel.z);
    Check(std::fabs(s.transform.pos.z + 4.905f) < 0.05f && std::fabs(s.vel.z + 9.81f) < 0.01f, "free fall");
    // Torque-free asymmetric body: angular momentum and energy must not grow.
    BodyDef g = BoxDef({5.f, 0.f, 0.f}, {1.f, 0.3f, 0.1f}, 50.f);
    g.angularDamping = 0.f;
    const BodyId b2 = p->CreateBody(g);
    p->SetVelocity(b2, {}, {0.1f, 8.f, 0.1f});
    const float e0 = g.inertia.y * 64.f;
    Run(*p, 2.f);
    const BodyState q = p->GetState(b2);
    const Vec3 w = q.transform.rot.Unrotate(q.angVel);
    const float e1 = g.inertia.x * w.x * w.x + g.inertia.y * w.y * w.y + g.inertia.z * w.z * w.z;
    std::printf("  tumbling energy ratio after 2 s: %.3f\n", e1 / e0);
    Check(e1 / e0 < 1.02f && e1 / e0 > 0.7f, "gyroscopic term is stable");
}

static void RestingBox()
{
    std::printf("resting box\n");
    FakeTerrain t;
    auto p = CreatePhysics(t);
    const BodyId b = p->CreateBody(BoxDef({0.f, 0.f, 1.f}, {0.5f, 0.4f, 0.3f}, 500.f));
    Run(*p, 0.8f);
    const Vec3 a = p->GetState(b).transform.pos;
    float vmax = 0.f;
    for (int i = 0; i < 300; ++i) { p->Tick(1.f / 60.f); vmax = std::max(vmax, Length(p->GetState(b).vel)); }
    const BodyState s = p->GetState(b);
    std::printf("  drift %.6f m, max speed %.6f, z %.4f, sleeping %d\n", Length(s.transform.pos - a), vmax, s.transform.pos.z, s.sleeping);
    Check(Length(s.transform.pos - a) < 0.005f && vmax < 0.05f && std::fabs(s.transform.pos.z - 0.3f) < 0.01f && s.sleeping, "rests, sleeps, no drift");
    float imp = 0.f;
    p->AddForce(b, {1.f, 0.f, 0.f}, s.transform.pos);
    p->Tick(1.f / 60.f);
    for (const ContactEvent& e : p->Contacts()) if (e.a == b && e.b == 0) imp = e.impulse;
    std::printf("  support impulse %.2f (exact %.2f)\n", imp, 500.f * 9.81f / 120.f);
    Check(std::fabs(imp / (500.f * 9.81f / 120.f) - 1.f) < 0.05f, "contact impulse carries the weight");
}

static float SlideSpeed(float slopeDeg, float mu)
{
    FakeTerrain t;
    const float k = std::tan(slopeDeg * kPi / 180.f);
    t.H = [k](float x, float) { return -k * x; };
    auto p = CreatePhysics(t);
    BodyDef d = BoxDef({0.f, 0.f, 0.f}, {0.5f, 0.5f, 0.25f}, 200.f);
    d.friction = mu;
    d.linearDamping = 0.f;
    d.transform.rot = Quat::FromAxisAngle({0.f, 1.f, 0.f}, slopeDeg * kPi / 180.f);
    d.transform.pos = d.transform.rot.Rotate({0.f, 0.f, 0.255f});
    const BodyId b = p->CreateBody(d);
    if (p->GetState(b).transform.rot.Rotate({1.f, 0.f, 0.f}).z > 0.f) std::printf("  wrong tilt\n");
    Run(*p, 2.f);
    return Length(p->GetState(b).vel);
}
static void FrictionSlope()
{
    std::printf("friction on a slope, mu 0.5 (threshold 26.57 deg)\n");
    const float below = SlideSpeed(25.5f, 0.5f), above = SlideSpeed(28.f, 0.5f);
    const float a = 28.f * kPi / 180.f, exact = 2.f * 9.81f * (std::sin(a) - 0.5f * std::cos(a));
    std::printf("  25.5 deg: %.4f m/s, 28 deg: %.3f m/s (exact %.3f)\n", below, above, exact);
    Check(below < 0.01f, "sticks below the threshold");
    Check(std::fabs(above - exact) < 0.15f * exact, "slides above it with the right acceleration");
}

static void Stack()
{
    std::printf("stack of 5 boxes, 10 s\n");
    FakeTerrain t;
    auto p = CreatePhysics(t);
    BodyId b[5];
    for (int i = 0; i < 5; ++i) b[i] = p->CreateBody(BoxDef({0.02f * float(i % 2), 0.f, 0.505f + 1.01f * float(i)}, {0.5f, 0.5f, 0.5f}, 300.f));
    Run(*p, 10.f);
    const BodyState s = p->GetState(b[4]);
    std::printf("  top at (%.3f, %.3f, %.3f), sleeping %d\n", s.transform.pos.x, s.transform.pos.y, s.transform.pos.z, s.sleeping);
    Check(std::fabs(s.transform.pos.z - 4.5f) < 0.05f && std::fabs(s.transform.pos.x) < 0.05f && s.sleeping, "stack stands");
    p->DestroyBody(b[0]);
    Run(*p, 2.f);
    std::printf("  after removing the bottom box: top z %.3f\n", p->GetState(b[4]).transform.pos.z);
    Check(p->GetState(b[4]).transform.pos.z < 3.6f, "stack falls when its base is removed");
}

static void Hinge()
{
    std::printf("hinge\n");
    FakeTerrain t;
    t.H = [](float, float) { return -100.f; };
    auto p = CreatePhysics(t);
    BodyDef base = BoxDef({0.f, 0.f, 0.f}, {0.2f, 0.2f, 0.2f}, 100.f);
    base.flags = BodyKinematic;
    const BodyId a = p->CreateBody(base);
    const BodyId b = p->CreateBody(BoxDef({1.f, 0.f, 0.f}, {0.8f, 0.1f, 0.1f}, 50.f));
    JointDef j;
    j.type = JointDef::Hinge;
    j.a = a; j.b = b;
    j.localB = {-1.f, 0.f, 0.f};
    j.axis = {0.f, 1.f, 0.f};
    j.hasLimits = true;
    j.minAngle = -0.6f; j.maxAngle = 0.5f;
    const JointId id = p->CreateJoint(j);
    Run(*p, 3.f);
    const float rest = p->HingeAngle(id);
    p->SetHingeMotor(id, true, rest > 0.f ? -0.5f : 0.5f, 5000.f);
    Run(*p, 0.5f);
    const float moved = p->HingeAngle(id);
    Run(*p, 4.f);
    const float end = p->HingeAngle(id);
    const BodyState s = p->GetState(b);
    const float gap = Length(s.transform.ToWorld(j.localB));
    p->SetHingeMotor(id, true, rest > 0.f ? -0.5f : 0.5f, 50.f); // weaker than gravity (490 Nm)
    Run(*p, 3.f);
    std::printf("  hangs at %.3f, motor 0.5 s -> %.3f, end %.3f, weak motor -> %.3f, pivot gap %.5f m\n", rest, moved, end, p->HingeAngle(id), gap);
    Check(std::fabs(std::fabs(rest) - (rest > 0.f ? 0.5f : 0.6f)) < 0.01f, "stops at the limit under gravity");
    Check(std::fabs(std::fabs(moved - rest) - 0.25f) < 0.02f, "motor reaches its speed");
    Check(std::fabs(std::fabs(end) - (rest > 0.f ? 0.6f : 0.5f)) < 0.01f, "motor stops at the other limit");
    Check(std::fabs(p->HingeAngle(id) - rest) < 0.01f, "motor torque is limited");
    Check(gap < 0.002f, "pivot stays together");
}

static void Rope()
{
    std::printf("rope\n");
    FakeTerrain t;
    t.H = [](float, float) { return -100.f; };
    auto hang = [&](float mass, float& len, float& force)
    {
        auto p = CreatePhysics(t);
        const BodyId b = p->CreateBody(SphereDef({0.f, 0.f, -4.f}, 0.5f, mass));
        JointDef j;
        j.type = JointDef::Rope;
        j.a = b; j.localB = {0.f, 0.f, 0.f};
        j.length = 4.f; j.breakForce = 20000.f;
        const JointId id = p->CreateJoint(j);
        Run(*p, 3.f);
        len = -p->GetState(b).transform.pos.z;
        force = p->JointForce(id);
        return p->IsJointValid(id);
    };
    float len = 0.f, force = 0.f;
    const bool holds = hang(1000.f, len, force);
    std::printf("  1 t on a 20 kN chain: holds %d, length %.3f m, force %.0f N (exact 9810)\n", holds, len, force);
    Check(holds && len > 4.f && len < 4.12f && std::fabs(force - 9810.f) < 200.f, "holds the load");
    const bool heavy = hang(3000.f, len, force);
    std::printf("  3 t: holds %d, z %.1f\n", heavy, -len);
    Check(!heavy && len > 10.f, "breaks when overloaded");
}

// `lead` is pulled along +X; the other body follows through a joint.
static void Tow(float leadMass, float towedMass, JointDef::Type type, const char* what)
{
    FakeTerrain t;
    auto p = CreatePhysics(t);
    auto half = [](float m) { const float s = 0.5f * std::cbrt(m / 700.f); return Vec3(s, s, s * 0.7f); };
    const Vec3 ha = half(leadMass), hb = half(towedMass);
    BodyDef da = BoxDef({0.f, 0.f, ha.z}, ha, leadMass), db = BoxDef({-ha.x - hb.x - 1.f, 0.f, hb.z}, hb, towedMass);
    da.friction = db.friction = 0.05f;
    const BodyId a = p->CreateBody(da), b = p->CreateBody(db);
    JointDef j;
    j.type = type;
    j.a = a; j.b = b;
    const float z = std::min(ha.z, hb.z);
    j.localA = {-ha.x - (type == JointDef::Ball ? 0.5f : 0.f), 0.f, z - ha.z};
    j.localB = {hb.x + (type == JointDef::Ball ? 0.5f : 0.f), 0.f, z - hb.z};
    j.length = 1.2f;
    const JointId id = p->CreateJoint(j);
    const float force = 0.1f * (leadMass + towedMass) * 9.81f;
    struct Pull : ISubstepListener
    {
        IPhysics* P = nullptr; BodyId B = 0; float F = 0.f; float Low = 0.f;
        void PreSubstep(float) override
        {
            Vec3 at = P->GetState(B).transform.pos; // pulled at hitch height, so nothing tips over
            at.z = Low;
            P->AddForce(B, {F, 0.f, 0.f}, at);
        }
    } pull;
    pull.P = p.get(); pull.B = a; pull.F = force; pull.Low = z;
    p->AddListener(&pull);
    float worst = 0.f;
    for (int i = 0; i < 480; ++i)
    {
        p->Tick(1.f / 60.f);
        const float d = Length(p->GetState(a).transform.ToWorld(j.localA) - p->GetState(b).transform.ToWorld(j.localB));
        worst = std::max(worst, type == JointDef::Ball ? d : d - j.length);
    }
    const BodyState sa = p->GetState(a), sb = p->GetState(b);
    const float exact = 8.f * 0.05f * 9.81f, tension = towedMass * 0.1f * 9.81f;
    std::printf("  %s: speeds %.2f / %.2f (about %.2f), joint error %.4f m, force %.0f N (exact %.0f), lateral %.3f\n", what,
                sa.vel.x, sb.vel.x, exact, worst, p->JointForce(id), tension, sb.transform.pos.y);
    Check(std::fabs(sa.vel.x - sb.vel.x) < 0.1f && std::fabs(sa.vel.x - exact) < 0.15f * exact, "moves together");
    Check(worst < 0.05f && std::fabs(sb.transform.pos.y) < 0.2f && std::fabs(sb.transform.pos.z - hb.z) < 0.05f, "joint tight, no wobble");
    Check(std::fabs(p->JointForce(id) - tension) < 0.15f * tension + 50.f, "force is right");
}

static void WakeOnDig()
{
    std::printf("ground dug away under sleeping bodies\n");
    FakeTerrain t;
    auto p = CreatePhysics(t);
    const BodyId b = p->CreateBody(BoxDef({0.f, 0.f, 0.5f}, {0.5f, 0.5f, 0.5f}, 400.f));
    const BodyId c = p->CreateBody(BoxDef({0.f, 0.f, 1.5f}, {0.4f, 0.4f, 0.5f}, 300.f));
    Run(*p, 3.f);
    const bool slept = p->GetState(b).sleeping && p->GetState(c).sleeping;
    t.H = [](float, float) { return -1.f; };
    Run(*p, 2.f);
    std::printf("  slept %d, z now %.3f and %.3f\n", slept, p->GetState(b).transform.pos.z, p->GetState(c).transform.pos.z);
    Check(slept && std::fabs(p->GetState(b).transform.pos.z + 0.5f) < 0.02f && std::fabs(p->GetState(c).transform.pos.z - 0.5f) < 0.03f, "both fall to the new ground");
}

static void Shapes()
{
    std::printf("logs, rocks, ridge, water, queries\n");
    FakeTerrain t;
    auto p = CreatePhysics(t);
    BodyDef log;
    log.mass = 400.f;
    log.inertia = {12.f, 850.f, 850.f};
    Shape s;
    s.type = Shape::Capsule;
    s.radius = 0.2f; s.halfHeight = 2.3f;
    log.shapes.push_back(s);
    log.transform.pos = {0.f, 0.f, 0.2f};
    const BodyId l1 = p->CreateBody(log);
    log.transform.pos = {0.f, 0.4f, 0.2f};
    p->CreateBody(log);
    log.transform.pos = {0.f, 0.2f, 1.2f};
    const BodyId l3 = p->CreateBody(log); // lands in the notch
    const BodyId box = p->CreateBody(BoxDef({10.f, 0.f, 0.5f}, {0.5f, 0.5f, 0.5f}, 500.f));
    log.transform.pos = {10.f, 0.f, 1.5f};
    const BodyId l4 = p->CreateBody(log); // lies across the box
    Run(*p, 5.f);
    std::printf("  logs z %.3f %.3f, log on box z %.3f sleeping %d\n", p->GetState(l1).transform.pos.z,
                p->GetState(l3).transform.pos.z, p->GetState(l4).transform.pos.z, p->GetState(l4).sleeping);
    Check(std::fabs(p->GetState(l4).transform.pos.z - 1.2f) < 0.02f, "log balances across a box");
    Check(std::fabs(p->GetState(l1).transform.pos.z - 0.2f) < 0.02f && p->GetState(l3).transform.pos.z > 0.18f, "logs do not sink into each other");

    const BodyHit h = p->Raycast({10.f, 0.4f, 5.f}, {0.f, 0.f, -1.f}, 10.f);
    const BodyHit g = p->Raycast({30.f, 0.f, 5.f}, {0.f, 0.f, -1.f}, 10.f);
    Check(h.hit && h.body == box && std::fabs(h.distance - 4.f) < 0.02f && h.normal.z > 0.99f, "ray hits the box");
    Check(g.hit && g.body == 0 && std::fabs(g.distance - 5.f) < 0.03f, "ray hits the ground");
    Vec3 n;
    BodyId on = 0;
    bool grounded = false;
    const Vec3 fix = p->ResolveCapsule({10.f, 0.42f, 1.2f}, {10.f, 0.42f, 2.2f}, 0.3f, n, on, grounded, l4);
    std::printf("  capsule on box: lift %.3f, grounded %d\n", fix.z, grounded);
    Check(grounded && on == box && std::fabs(fix.z - 0.1f) < 0.02f, "capsule stands on a body");
    // Box face at x = 9.5; the capsule reaches 9.6, so it must move back 0.1.
    const Vec3 wall = p->ResolveCapsule({9.3f, 0.f, 0.3f}, {9.3f, 0.f, 0.9f}, 0.3f, n, on, grounded, l4);
    std::printf("  capsule against the box side: x %.3f z %.3f\n", wall.x, wall.z);
    Check(std::fabs(wall.x + 0.1f) < 0.02f && std::fabs(wall.z) < 0.01f, "capsule is stopped by a wall");

    // A narrow ridge under the middle of a long box: corners hang in the air.
    FakeTerrain r;
    r.H = [](float x, float) { return std::max(0.f, 0.5f - std::fabs(x) * 2.f); };
    auto q = CreatePhysics(r);
    const BodyId b = q->CreateBody(BoxDef({0.f, 0.f, 1.f}, {2.f, 1.f, 0.3f}, 1000.f));
    float low = 10.f;
    for (int i = 0; i < 60; ++i) { q->Tick(1.f / 60.f); low = std::min(low, q->GetState(b).transform.pos.z); }
    std::printf("  box over a 0.5 m ridge: lowest centre %.3f\n", low);
    Check(low > 0.7f, "ridge between the corners supports the box");

    FakeTerrain w;
    w.H = [](float, float) { return -3.f; };
    w.Water = 3.f;
    auto f = CreatePhysics(w);
    log.transform.pos = {0.f, 0.f, 1.f};
    log.transform.rot = Quat::FromAxisAngle({0.f, 1.f, 0.f}, 0.5f);
    const BodyId fl = f->CreateBody(log);
    const BodyId rock = f->CreateBody(SphereDef({8.f, 0.f, 1.f}, 0.4f, 700.f));
    Run(*f, 12.f);
    const BodyState fs = f->GetState(fl);
    std::printf("  in 3 m of water: log z %.2f tilt %.3f, rock z %.2f\n", fs.transform.pos.z, fs.transform.rot.Rotate({1.f, 0.f, 0.f}).z, f->GetState(rock).transform.pos.z);
    Check(std::fabs(fs.transform.pos.z) < 0.25f && f->GetState(rock).transform.pos.z < -2.5f, "wood floats, rock sinks");
}

static void Determinism()
{
    std::printf("determinism\n");
    auto run = []()
    {
        FakeTerrain t;
        t.H = [](float x, float y) { return 0.3f * std::sin(x * 0.7f) * std::cos(y * 0.5f); };
        auto p = CreatePhysics(t);
        std::vector<BodyId> ids;
        for (int i = 0; i < 40; ++i)
        {
            const Vec3 pos(float(i % 5) * 0.9f, float(i / 5 % 4) * 0.9f, 1.f + float(i / 20) * 1.2f);
            ids.push_back(p->CreateBody(i % 3 ? BoxDef(pos, {0.4f, 0.3f, 0.35f}, 200.f) : SphereDef(pos, 0.4f, 300.f)));
        }
        Run(*p, 4.f);
        std::vector<float> out;
        for (BodyId id : ids)
        {
            const BodyState s = p->GetState(id);
            for (float v : {s.transform.pos.x, s.transform.pos.y, s.transform.pos.z, s.transform.rot.x, s.transform.rot.w, s.vel.x, s.angVel.z}) out.push_back(v);
        }
        return out;
    };
    const std::vector<float> a = run(), b = run();
    Check(a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0, "two runs match bit for bit");
}

static float Drawbar(ESoil soil, float moisture, float compaction, float lug, float slip, TractionOutput* full = nullptr)
{
    TractionInput in;
    in.ground.soil = soil;
    in.ground.moisture = moisture;
    in.ground.compaction = compaction;
    in.normalLoad = 40000.f; // 4 t on a loader tyre
    in.width = 0.6f; in.length = 0.6f;
    in.surfaceSpeed = 2.f;
    in.forwardSpeed = 2.f * (1.f - slip);
    in.lugFactor = lug;
    const TractionOutput o = ComputeTraction(in);
    if (full) *full = o;
    return (o.longitudinal - o.rolling) / in.normalLoad;
}
static void Traction()
{
    std::printf("traction, 40 kN on 0.6 x 0.6 m, drawbar / weight\n");
    struct Row { const char* name; ESoil s; float m, c; } rows[] = {{"compacted gravel", ESoil::Gravel, 0.1f, 0.9f}, {"dry topsoil", ESoil::Topsoil, 0.15f, 0.35f},
        {"dry sand", ESoil::Sand, 0.02f, 0.2f}, {"wet clay", ESoil::Clay, 0.8f, 0.3f}, {"mud", ESoil::Mud, 0.9f, 0.1f}, {"bedrock", ESoil::Bedrock, 0.f, 1.f}};
    float d[6][2];
    for (int i = 0; i < 6; ++i)
    {
        TractionOutput o;
        const float s10 = Drawbar(rows[i].s, rows[i].m, rows[i].c, 1.2f, 0.1f);
        d[i][0] = Drawbar(rows[i].s, rows[i].m, rows[i].c, 1.2f, 0.25f, &o);
        d[i][1] = Drawbar(rows[i].s, rows[i].m, rows[i].c, 1.8f, 0.25f);
        std::printf("  %-17s slip 10%%: %6.3f  25%%: %6.3f  grousers %6.3f  | rolling %.3f sinkage %.3f m\n", rows[i].name, s10, d[i][0], d[i][1], o.rolling / 40000.f, o.sinkage);
    }
    Check(d[0][0] > d[1][0] && d[1][0] > d[3][0] && d[3][0] > d[4][0], "gravel > topsoil > wet clay > mud");
    bool lugs = true;
    for (int i = 0; i < 4; ++i) lugs = lugs && d[i][1] > d[i][0];
    Check(lugs, "steel grousers beat the tyre on soil");
    Check(d[0][0] > 0.5f && d[0][0] < 0.95f && d[1][0] > 0.3f && d[1][0] < 0.75f && d[3][0] < 0.35f && d[4][0] < 0.1f, "plausible magnitudes");
    TractionInput in;
    in.ground.soil = ESoil::Clay;
    in.normalLoad = 40000.f; in.width = 0.6f; in.length = 0.6f;
    TractionOutput o = ComputeTraction(in);
    Check(o.longitudinal == 0.f && o.lateral == 0.f && o.rolling == 0.f, "no force at rest");
    in.surfaceSpeed = 1.f; in.forwardSpeed = 0.8f; in.lateralSpeed = 0.5f;
    const TractionOutput mix = ComputeTraction(in);
    in.lateralSpeed = 0.f;
    Check(mix.lateral < 0.f && mix.longitudinal < ComputeTraction(in).longitudinal, "side slip takes from forward grip");
    // Stability at rest: a locked wheel carrying its own mass, pushed at 0.05 m/s, must settle without flipping sign.
    float v = 0.05f;
    bool flip = false;
    for (int i = 0; i < 240; ++i)
    {
        in.surfaceSpeed = 0.f; in.forwardSpeed = v; in.lateralSpeed = 0.f;
        const float before = v;
        v += ComputeTraction(in).longitudinal / (40000.f / 9.81f) / 120.f;
        flip = flip || v * before < 0.f;
    }
    Check(!flip && std::fabs(v) < 1e-3f, "locked wheel settles without oscillation");
}

static void Cutting()
{
    std::printf("cutting force, 3 m blade, 55 deg, 1 m/s\n");
    auto f = [](ESoil s, float depth, float surcharge, float speed)
    {
        EdgeResult c;
        c.cutDepth = depth; c.surcharge = surcharge; c.soil = s; c.moisture = 0.2f;
        return ComputeCuttingForce(c, 3.f, 55.f * kPi / 180.f, speed);
    };
    float prev = 0.f;
    bool rising = true;
    for (float d : {0.05f, 0.1f, 0.2f, 0.4f})
    {
        const float s = f(ESoil::Sand, d, 0.f, 1.f), t = f(ESoil::Topsoil, d, 0.f, 1.f), c = f(ESoil::Clay, d, 0.f, 1.f);
        std::printf("  depth %.2f m: sand %6.1f kN, topsoil %6.1f kN, clay %6.1f kN\n", d, s / 1000.f, t / 1000.f, c / 1000.f);
        rising = rising && t > prev && s < t && t < c;
        prev = t;
    }
    std::printf("  topsoil 0.1 m + 1 m heap %.1f kN; at 3 m/s %.1f kN; iron ore 0.1 m %.0f kN\n", f(ESoil::Topsoil, 0.1f, 1.f, 1.f) / 1000.f, f(ESoil::Topsoil, 0.1f, 0.f, 3.f) / 1000.f, f(ESoil::IronOre, 0.1f, 0.f, 1.f) / 1000.f);
    Check(rising, "rises with depth and cohesion");
    Check(f(ESoil::Topsoil, 0.1f, 1.f, 1.f) > f(ESoil::Topsoil, 0.1f, 0.f, 1.f) && f(ESoil::Topsoil, 0.1f, 0.f, 3.f) > f(ESoil::Topsoil, 0.1f, 0.f, 1.f), "rises with surcharge and speed");
    const float typical = f(ESoil::Topsoil, 0.2f, 0.f, 1.f);
    Check(typical > 15000.f && typical < 150000.f, "within what a real dozer can push");
}

static void Cost()
{
    std::printf("cost with 200 bodies\n");
    FakeTerrain t;
    t.H = [](float x, float y) { return 0.2f * std::sin(x * 0.5f) * std::cos(y * 0.6f); };
    auto p = CreatePhysics(t);
    for (int i = 0; i < 200; ++i)
    {
        const Vec3 pos(float(i % 10) * 1.1f, float(i / 10 % 10) * 1.1f, 1.f + float(i / 100) * 1.2f);
        p->CreateBody(i % 2 ? BoxDef(pos, {0.45f, 0.4f, 0.35f}, 400.f) : SphereDef(pos, 0.45f, 700.f));
    }
    auto ms = [&](int frames)
    {
        const auto a = std::chrono::steady_clock::now();
        for (int i = 0; i < frames; ++i) p->Tick(1.f / 60.f);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count() / frames;
    };
    const double busy = ms(60);
    Run(*p, 12.f);
    const double rest = ms(60);
    std::printf("  Tick(1/60), all awake in contact: %.3f ms; after settling: %.3f ms\n", busy, rest);
    Check(busy < 4.0, "affordable");
}

static void RealTerrain()
{
    std::printf("real terrain\n");
    TerrainConfig cfg;
    cfg.cellsX = cfg.cellsY = 257;
    cfg.flat = true;
    auto t = CreateTerrain(cfg);
    auto p = CreatePhysics(*t);
    const Vec3 o = t->Origin();
    const float x = o.x + 32.f, y = o.y + 32.f, z = t->HeightAt(x, y);
    const BodyId rock = p->CreateBody(SphereDef({x, y, z + 3.f}, 0.8f, 5500.f));
    const BodyId box = p->CreateBody(BoxDef({x + 6.f, y, z + 0.5f}, {0.5f, 0.5f, 0.5f}, 400.f));
    Run(*p, 5.f);
    const float dent = z - t->HeightAt(x, y);
    std::printf("  5.5 t rock dropped from 3 m: dent %.3f m, rock sleeping %d; box centre above ground %.3f, sleeping %d\n", dent,
                p->GetState(rock).sleeping, p->GetState(box).transform.pos.z - z, p->GetState(box).sleeping);
    Check(dent > 0.005f && dent < 0.6f, "a heavy rock dents the soil");
    Check(p->GetState(rock).sleeping && p->GetState(box).sleeping, "bodies come to rest on it");
    const float before = p->GetState(box).transform.pos.z;
    const int cx = int((x + 6.f - o.x) / cfg.cellSize), cy = int((y - o.y) / cfg.cellSize);
    for (int j = -8; j <= 8; ++j)
        for (int i = -8; i <= 8; ++i) t->SetHeight(cx + i, cy + j, z - 0.8f);
    Run(*p, 2.f);
    Check(p->GetState(box).transform.pos.z < before - 0.4f, "box falls into a hole dug below it");
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    FreeFall();
    RestingBox();
    FrictionSlope();
    Stack();
    Hinge();
    Rope();
    std::printf("towing\n");
    Tow(30000.f, 200.f, JointDef::Ball, "30 t tows 200 kg, ball ");
    Tow(200.f, 30000.f, JointDef::Ball, "200 kg tows 30 t, ball ");
    Tow(30000.f, 200.f, JointDef::Rope, "30 t tows 200 kg, chain");
    Tow(200.f, 30000.f, JointDef::Rope, "200 kg tows 30 t, chain");
    WakeOnDig();
    Shapes();
    Determinism();
    Traction();
    Cutting();
    Cost();
    RealTerrain();
    std::printf("%s (%d failures)\n", gFailures ? "FAILED" : "PASSED", gFailures);
    return gFailures ? 1 : 0;
}
