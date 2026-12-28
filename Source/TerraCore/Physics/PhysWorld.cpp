// Body and joint management, queries and the fixed-step loop.
#include "PhysWorld.h"

namespace terra
{
namespace phys
{
World::World(ITerrain& t) : Ground(t)
{
    // Friction cannot exceed what the soil below carries in shear: tan(phi) plus cohesion at a
    // typical 20 kPa of contact pressure.
    for (int s = 0; s < kSoilCount; ++s)
        for (int m = 0; m < kSoilSteps; ++m)
        {
            const SoilProps p = GetSoilProps(static_cast<ESoil>(s), float(m) / float(kSoilSteps - 1));
            Grip[s][m] = Clamp(std::tan(p.frictionAngle) + p.cohesion / 20000.f, 0.05f, 2.f);
        }
}

int World::Find(BodyId id) const
{
    const uint32_t i = (id & 0xFFFFu);
    if (id == 0 || i == 0 || i > Bodies.size()) return -1;
    const Body& b = Bodies[i - 1];
    return b.used && b.id == id ? int(i - 1) : -1;
}

int World::FindJoint(JointId id) const
{
    const uint32_t i = (id & 0xFFFFu);
    if (id == 0 || i == 0 || i > Joints.size()) return -1;
    const Joint& j = Joints[i - 1];
    return j.used && j.gen == (id >> 16) ? int(i - 1) : -1;
}

void World::UpdateMass(Body& b, float mass, const Vec3& inertia)
{
    b.mass = std::max(mass, 1e-3f);
    b.inertia = {std::max(inertia.x, 1e-5f), std::max(inertia.y, 1e-5f), std::max(inertia.z, 1e-5f)};
    if (b.Kinematic())
    {
        b.invMass = 0.f;
        b.invInertia = {};
    }
    else
    {
        b.invMass = 1.f / b.mass;
        b.invInertia = {1.f / b.inertia.x, 1.f / b.inertia.y, 1.f / b.inertia.z};
    }
}

void World::UpdateWorld(Body& b)
{
    const Vec3 x = b.xf.rot.Rotate({1.f, 0.f, 0.f}), y = b.xf.rot.Rotate({0.f, 1.f, 0.f}),
               z = b.xf.rot.Rotate({0.f, 0.f, 1.f});
    const Vec3 xi = x * b.invInertia.x, yi = y * b.invInertia.y, zi = z * b.invInertia.z;
    b.invI.c0 = xi * x.x + yi * y.x + zi * z.x;
    b.invI.c1 = xi * x.y + yi * y.y + zi * z.y;
    b.invI.c2 = xi * x.z + yi * y.z + zi * z.z;
    b.world.resize(b.shapes.size());
    b.lo = b.hi = b.xf.pos;
    for (size_t i = 0; i < b.shapes.size(); ++i)
    {
        const WShape& w = b.world[i] = MakeWShape(b.shapes[i], b.xf);
        if (i == 0) { b.lo = w.lo; b.hi = w.hi; continue; }
        b.lo = {std::min(b.lo.x, w.lo.x), std::min(b.lo.y, w.lo.y), std::min(b.lo.z, w.lo.z)};
        b.hi = {std::max(b.hi.x, w.hi.x), std::max(b.hi.y, w.hi.y), std::max(b.hi.z, w.hi.z)};
    }
}

static float ShapesVolume(const std::vector<Shape>& shapes)
{
    float v = 0.f;
    for (const Shape& s : shapes)
    {
        if (s.type == Shape::Box) v += 8.f * s.halfExtents.x * s.halfExtents.y * s.halfExtents.z;
        else v += kPi * s.radius * s.radius * (4.f / 3.f * s.radius + (s.type == Shape::Capsule ? 2.f * s.halfHeight : 0.f));
    }
    return v;
}

BodyId World::CreateBody(const BodyDef& def)
{
    int i;
    if (!FreeBodies.empty()) { i = FreeBodies.back(); FreeBodies.pop_back(); }
    else
    {
        if (Bodies.size() >= 0xFFFEu) return 0;
        i = int(Bodies.size());
        Bodies.emplace_back();
    }
    Body& b = Bodies[size_t(i)];
    const uint16_t gen = uint16_t(b.gen + 1);
    b = Body();
    b.used = true;
    b.gen = gen;
    b.id = (uint32_t(gen) << 16) | uint32_t(i + 1);
    b.xf = def.transform;
    b.xf.rot.Renormalize();
    b.shapes = def.shapes;
    b.volume = ShapesVolume(b.shapes);
    b.friction = def.friction;
    b.restitution = def.restitution;
    b.linDamp = def.linearDamping;
    b.angDamp = def.angularDamping;
    b.flags = def.flags;
    b.group = def.group;
    b.tag = def.userTag;
    UpdateMass(b, def.mass, def.inertia);
    UpdateWorld(b);
    return b.id;
}

void World::DestroyBody(BodyId id)
{
    const int i = Find(id);
    if (i < 0) return;
    for (size_t k = 0; k < Joints.size(); ++k)
        if (Joints[k].used && (Joints[k].a == i || Joints[k].b == i))
            DestroyJoint((uint32_t(Joints[k].gen) << 16) | uint32_t(k + 1));
    Wake(i);
    Body& b = Bodies[size_t(i)];
    b.used = false;
    WakeTouching(b.lo, b.hi);
    // The slot may be reused: its cached impulses must not reach the next owner.
    b.groundCount = 0;
    for (Contact& c : PairPrev)
        if (c.a == i || c.b == i) c.feature = ~0u;
    for (Contact& c : PairC)
        if (c.a == i || c.b == i) c.feature = ~0u;
    FreeBodies.push_back(i);
}

BodyState World::GetState(BodyId id) const
{
    BodyState s;
    const int i = Find(id);
    if (i < 0) return s;
    const Body& b = Bodies[size_t(i)];
    s.transform = b.xf;
    s.vel = b.v;
    s.angVel = b.w;
    s.mass = b.mass;
    s.inertia = b.inertia;
    s.userTag = b.tag;
    s.sleeping = b.sleeping;
    return s;
}

void World::Wake(int index)
{
    Body& b = Bodies[size_t(index)];
    b.still = 0.f;
    if (!b.sleeping) return;
    const uint32_t island = b.island;
    for (Body& o : Bodies)
        if (o.used && o.sleeping && o.island == island) { o.sleeping = false; o.still = 0.f; }
}

void World::WakeTouching(const Vec3& lo, const Vec3& hi)
{
    for (size_t i = 0; i < Bodies.size(); ++i)
        if (Bodies[i].used && Bodies[i].sleeping && Overlap(lo, hi, Bodies[i].lo, Bodies[i].hi, 0.1f)) Wake(int(i));
}

void World::SetTransform(BodyId id, const Transform& t, bool resetVelocity)
{
    const int i = Find(id);
    if (i < 0) return;
    Body& b = Bodies[size_t(i)];
    if (resetVelocity) { b.v = {}; b.w = {}; }
    if (b.Kinematic())
    {
        const Quat& q = b.xf.rot;
        const float turn = std::fabs(q.x * t.rot.x + q.y * t.rot.y + q.z * t.rot.z + q.w * t.rot.w);
        if (LengthSq(t.pos - b.xf.pos) < 1e-10f && turn > 0.9999999f) return; // not moved: let neighbours sleep
    }
    Wake(i);
    WakeTouching(b.lo, b.hi);
    b.xf = t;
    b.xf.rot.Renormalize();
    UpdateWorld(b);
    WakeTouching(b.lo, b.hi);
}

void World::SetVelocity(BodyId id, const Vec3& vel, const Vec3& angVel)
{
    const int i = Find(id);
    if (i < 0) return;
    Body& b = Bodies[size_t(i)];
    if (LengthSq(vel) + LengthSq(angVel) > 1e-8f) Wake(i);
    b.v = vel;
    b.w = angVel;
}

void World::SetMass(BodyId id, float mass, const Vec3& inertia)
{
    const int i = Find(id);
    if (i < 0) return;
    Body& b = Bodies[size_t(i)];
    if (std::fabs(b.mass - mass) > 0.01f * b.mass) Wake(i);
    UpdateMass(b, mass, inertia);
    UpdateWorld(b);
}

void World::SetShapes(BodyId id, const std::vector<Shape>& shapes)
{
    const int i = Find(id);
    if (i < 0) return;
    Body& b = Bodies[size_t(i)];
    b.shapes = shapes;
    b.volume = ShapesVolume(b.shapes);
    UpdateWorld(b);
}

Vec3 World::PointVelocity(BodyId id, const Vec3& worldPoint) const
{
    const int i = Find(id);
    if (i < 0) return {};
    const Body& b = Bodies[size_t(i)];
    return b.VelAt(worldPoint - b.xf.pos);
}

void World::AddForce(BodyId id, const Vec3& force, const Vec3& worldPoint)
{
    const int i = Find(id);
    if (i < 0 || !std::isfinite(LengthSq(force)) || LengthSq(force) == 0.f) return;
    Body& b = Bodies[size_t(i)];
    if (b.sleeping) Wake(i);
    b.force += force;
    b.torque += Cross(worldPoint - b.xf.pos, force);
}

void World::AddTorque(BodyId id, const Vec3& torque)
{
    const int i = Find(id);
    if (i < 0 || !std::isfinite(LengthSq(torque)) || LengthSq(torque) == 0.f) return;
    Body& b = Bodies[size_t(i)];
    if (b.sleeping) Wake(i);
    b.torque += torque;
}

// ---- joints ----

JointId World::CreateJoint(const JointDef& def)
{
    const int a = Find(def.a), b = Find(def.b);
    if (a < 0 || (def.b != 0 && b < 0) || a == b) return 0;
    int i;
    if (!FreeJoints.empty()) { i = FreeJoints.back(); FreeJoints.pop_back(); }
    else
    {
        if (Joints.size() >= 0xFFFEu) return 0;
        i = int(Joints.size());
        Joints.emplace_back();
    }
    Joint& j = Joints[size_t(i)];
    const uint16_t gen = uint16_t(j.gen + 1);
    j = Joint();
    j.used = true;
    j.gen = gen;
    j.def = def;
    j.def.axis = Normalize(def.axis);
    j.def.length = std::max(def.length, 0.05f);
    j.a = a;
    j.b = b;
    const Quat qa = Bodies[size_t(a)].xf.rot, qb = b >= 0 ? Bodies[size_t(b)].xf.rot : Quat();
    j.ref = qa.Conjugate() * qb;
    j.axisB = qb.Unrotate(qa.Rotate(j.def.axis));
    Wake(a);
    if (b >= 0) Wake(b);
    RebuildNoCollide();
    return (uint32_t(gen) << 16) | uint32_t(i + 1);
}

void World::DestroyJoint(JointId id)
{
    const int i = FindJoint(id);
    if (i < 0) return;
    Joint& j = Joints[size_t(i)];
    Wake(j.a);
    if (j.b >= 0) Wake(j.b);
    j.used = false;
    FreeJoints.push_back(i);
    RebuildNoCollide();
}

void World::RebuildNoCollide()
{
    NoCollide.clear();
    for (const Joint& j : Joints)
        if (j.used && j.b >= 0 && j.def.type != JointDef::Rope)
            NoCollide.push_back((uint64_t(std::min(j.a, j.b)) << 32) | uint64_t(std::max(j.a, j.b)));
    std::sort(NoCollide.begin(), NoCollide.end());
}

void World::SetHingeMotor(JointId id, bool enabled, float targetVelocity, float maxTorque)
{
    const int i = FindJoint(id);
    if (i < 0) return;
    Joint& j = Joints[size_t(i)];
    if (enabled != j.motor || targetVelocity != j.motorSpeed || maxTorque != j.motorTorque)
    {
        Wake(j.a);
        if (j.b >= 0) Wake(j.b);
    }
    j.motor = enabled;
    j.motorSpeed = targetVelocity;
    j.motorTorque = std::max(maxTorque, 0.f);
}

float World::HingeAngle(JointId id) const
{
    const int i = FindJoint(id);
    if (i < 0) return 0.f;
    const Joint& j = Joints[size_t(i)];
    const Quat qa = Bodies[size_t(j.a)].xf.rot, qb = j.b >= 0 ? Bodies[size_t(j.b)].xf.rot : Quat();
    const Quat r = (qa.Conjugate() * qb) * j.ref.Conjugate();
    float angle = 2.f * std::atan2(Dot(Vec3(r.x, r.y, r.z), j.def.axis), r.w);
    if (angle > kPi) angle -= 2.f * kPi;
    if (angle < -kPi) angle += 2.f * kPi;
    return angle;
}

void World::SetRopeLength(JointId id, float length)
{
    const int i = FindJoint(id);
    if (i < 0) return;
    Joint& j = Joints[size_t(i)];
    length = std::max(length, 0.05f);
    if (length == j.def.length) return;
    j.def.length = length;
    Wake(j.a);
    if (j.b >= 0) Wake(j.b);
}

float World::JointForce(JointId id) const
{
    const int i = FindJoint(id);
    return i < 0 ? 0.f : Joints[size_t(i)].force;
}

// ---- queries ----

BodyHit World::Raycast(const Vec3& from, const Vec3& dir, float maxDistance, BodyId ignore) const
{
    BodyHit best;
    const Vec3 d = Normalize(dir);
    const TerrainHit th = Ground.Raycast(from, d, maxDistance);
    if (th.hit)
    {
        best.hit = true;
        best.distance = th.distance;
        best.point = th.point;
        best.normal = th.normal;
    }
    float reach = best.hit ? best.distance : maxDistance;
    for (const Body& b : Bodies)
    {
        if (!b.used || b.id == ignore) continue;
        const Vec3 to = from + d * reach;
        const Vec3 lo(std::min(from.x, to.x), std::min(from.y, to.y), std::min(from.z, to.z));
        const Vec3 hi(std::max(from.x, to.x), std::max(from.y, to.y), std::max(from.z, to.z));
        if (!Overlap(lo, hi, b.lo, b.hi, 0.f)) continue;
        for (const WShape& s : b.world)
        {
            float t = 0.f;
            Vec3 n;
            if (!RayShape(s, from, d, reach, t, n)) continue;
            reach = t;
            best.hit = true;
            best.body = b.id;
            best.distance = t;
            best.point = from + d * t;
            best.normal = n;
        }
    }
    return best;
}

Vec3 World::ResolveCapsule(const Vec3& p0, const Vec3& p1, float radius, Vec3& outGroundNormal,
                           BodyId& outGroundBody, bool& outGrounded, BodyId ignore) const
{
    constexpr float kSkin = 0.03f; // still counts as standing
    WShape cap;
    cap.type = Shape::Capsule;
    const Vec3 seg = p1 - p0;
    cap.hh = 0.5f * Length(seg);
    cap.r = radius;
    cap.ax[0] = Normalize(seg);
    const Vec3 start = (p0 + p1) * 0.5f;
    cap.c = start;
    const Vec3 ext(std::fabs(seg.x) * 0.5f + radius, std::fabs(seg.y) * 0.5f + radius, std::fabs(seg.z) * 0.5f + radius);
    outGroundNormal = {0.f, 0.f, 1.f};
    outGroundBody = 0;
    outGrounded = false;
    float bestUp = 0.5f; // steeper than 60 degrees is a wall
    auto ground = [&](const Vec3& n, BodyId body)
    {
        if (n.z <= bestUp) return;
        bestUp = n.z;
        outGrounded = true;
        outGroundNormal = n;
        outGroundBody = body;
    };
    for (int iter = 0; iter < 4; ++iter)
    {
        bool moved = false;
        for (int k = 0; k < 3; ++k)
        {
            ManifoldPoint m;
            const Vec3 c = cap.c + cap.ax[0] * (cap.hh * float(k - 1));
            if (!SphereTerrain(Ground, c, radius, kSkin, m)) continue;
            ground(m.n, 0);
            if (m.sep >= 0.f) continue;
            // On walkable ground lift straight up, otherwise standing on a slope would slide.
            cap.c += m.n.z > 0.5f ? Vec3(0.f, 0.f, -m.sep / m.n.z) : m.n * -m.sep;
            moved = moved || m.sep < -1e-4f;
        }
        for (const Body& b : Bodies)
        {
            if (!b.used || b.id == ignore) continue;
            cap.lo = cap.c - ext;
            cap.hi = cap.c + ext;
            if (!Overlap(cap.lo, cap.hi, b.lo, b.hi, kSkin)) continue;
            for (const WShape& s : b.world)
            {
                cap.lo = cap.c - ext;
                cap.hi = cap.c + ext;
                ManifoldPoint m[kMaxManifold];
                const int n = Collide(cap, s, kSkin, m);
                int deepest = -1;
                for (int i = 0; i < n; ++i)
                {
                    ground(m[i].n, b.id);
                    if (m[i].sep < (deepest < 0 ? 0.f : m[deepest].sep)) deepest = i;
                }
                if (deepest < 0) continue;
                const ManifoldPoint& d = m[deepest];
                cap.c += d.n.z > 0.7f ? Vec3(0.f, 0.f, -d.sep / d.n.z) : d.n * -d.sep;
                moved = moved || d.sep < -1e-4f;
            }
        }
        if (!moved) break;
    }
    return cap.c - start;
}

// ---- stepping ----

void World::AddListener(ISubstepListener* l)
{
    if (l && std::find(Listeners.begin(), Listeners.end(), l) == Listeners.end()) Listeners.push_back(l);
}

void World::RemoveListener(ISubstepListener* l)
{
    Listeners.erase(std::remove(Listeners.begin(), Listeners.end(), l), Listeners.end());
}

void World::Tick(float frameDt)
{
    Events.clear();
    Accumulator += std::max(0.f, std::isfinite(frameDt) ? frameDt : 0.f);
    int steps = int((Accumulator + 1e-5) / double(kStep));
    if (steps > kMaxSubsteps)
    {
        steps = kMaxSubsteps; // slow frame: the game slows down instead of spiralling
        Accumulator = 0.0;
    }
    else Accumulator -= double(steps) * double(kStep);
    for (int i = 0; i < steps; ++i) Substep(kStep);

    // One event per pair: the strongest of the frame.
    std::stable_sort(Events.begin(), Events.end(), [](const ContactEvent& l, const ContactEvent& r)
    { return l.a != r.a ? l.a < r.a : (l.b != r.b ? l.b < r.b : l.impulse > r.impulse); });
    Events.erase(std::unique(Events.begin(), Events.end(), [](const ContactEvent& l, const ContactEvent& r)
    { return l.a == r.a && l.b == r.b; }), Events.end());
}

void World::Substep(float h)
{
    for (size_t i = 0; i < Listeners.size(); ++i) Listeners[i]->PreSubstep(h);
    if (++StepCount % kTerrainEvery == 0)
    {
        Ground.Step(h * float(kTerrainEvery));
        CheckSupports();
    }
    for (Body& b : Bodies)
        if (b.used && !b.sleeping) UpdateWorld(b);
    GroundPrev.swap(GroundC);
    PairPrev.swap(PairC);
    FindPairs();        // may wake bodies, so it comes first
    ApplyExternalForces(h);
    FindGroundContacts();
    FindBodyContacts();
    Solve(h);
    FinishJoints(h);
    EmitEvents();
    PressSoil(h);
    UpdateSleep(h);
}
} // namespace phys

std::unique_ptr<IPhysics> CreatePhysics(ITerrain& terrain)
{
    return std::unique_ptr<IPhysics>(new phys::World(terrain));
}
} // namespace terra
