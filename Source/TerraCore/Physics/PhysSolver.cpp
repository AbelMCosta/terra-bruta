// Sequential impulses for contacts and joints.
#include "PhysWorld.h"

namespace terra
{
namespace phys
{
// Contacts are corrected as a stiff, overdamped spring (30 Hz, damping ratio 10): deep overlaps are
// pushed out smoothly instead of exploding.
constexpr float kOmega = 2.f * kPi * 30.f;
constexpr float kA1 = 2.f * 10.f + kStep * kOmega;
constexpr float kA2 = kStep * kOmega * kA1;
constexpr float kBiasRate = kOmega / kA1;
constexpr float kMassScale = kA2 / (1.f + kA2);
constexpr float kImpulseScale = 1.f / (1.f + kA2);
constexpr float kMaxPush = 3.f;        // m/s
constexpr float kJointBeta = 0.2f;
constexpr float kBounceSpeed = 1.f;

static Vec3 AnyPerp(const Vec3& n)
{
    return Normalize(std::fabs(n.x) < 0.6f ? Cross(n, {1.f, 0.f, 0.f}) : Cross(n, {0.f, 1.f, 0.f}));
}

static void Push(Body& a, Body* b, const Contact& c, int k, float j)
{
    a.v += c.dir[k] * (c.imA * j);
    a.w += c.ia[k] * j;
    if (b)
    {
        b->v -= c.dir[k] * (c.imB * j);
        b->w -= c.ib[k] * j;
    }
}

static float RelVel(const Body& a, const Body* b, const Contact& c, int k)
{
    float s = Dot(a.v, c.dir[k]) + Dot(a.w, c.ra[k]);
    if (b) s -= Dot(b->v, c.dir[k]) + Dot(b->w, c.rb[k]);
    return s;
}

void World::PrepareContact(Contact& c)
{
    Body& a = Bodies[size_t(c.a)];
    Body* b = c.b >= 0 ? &Bodies[size_t(c.b)] : nullptr;
    const Vec3 carried = c.dir[1]; // tangent impulse of the previous substep, world space
    c.dir[0] = c.n;
    c.dir[1] = AnyPerp(c.n);
    c.dir[2] = Cross(c.n, c.dir[1]);
    c.jt[0] = Dot(carried, c.dir[1]);
    c.jt[1] = Dot(carried, c.dir[2]);
    c.imA = a.invMass;
    c.imB = b ? b->invMass : 0.f;
    const Vec3 rA = c.p - a.xf.pos, rB = b ? c.p - b->xf.pos : Vec3();
    for (int k = 0; k < 3; ++k)
    {
        c.ra[k] = Cross(rA, c.dir[k]);
        c.ia[k] = a.invI * c.ra[k];
        float inv = c.imA + Dot(c.ra[k], c.ia[k]);
        if (b)
        {
            c.rb[k] = Cross(rB, c.dir[k]);
            c.ib[k] = b->invI * c.rb[k];
            inv += c.imB + Dot(c.rb[k], c.ib[k]);
        }
        c.m[k] = inv > 1e-12f ? 1.f / inv : 0.f;
    }
    c.vn0 = RelVel(a, b, c, 0);
    c.jnMax = c.jn;
}

void World::SolveContact(Contact& c, float h, bool correct)
{
    Body& a = Bodies[size_t(c.a)];
    Body* b = c.b >= 0 ? &Bodies[size_t(c.b)] : nullptr;
    // Coulomb cone: both tangents clamped together.
    const float limit = c.mu * c.jn;
    float t0 = c.jt[0] - c.m[1] * RelVel(a, b, c, 1), t1 = c.jt[1] - c.m[2] * RelVel(a, b, c, 2);
    const float len = std::sqrt(t0 * t0 + t1 * t1);
    if (len > limit)
    {
        const float s = len > 0.f ? limit / len : 0.f;
        t0 *= s;
        t1 *= s;
    }
    Push(a, b, c, 1, t0 - c.jt[0]);
    Push(a, b, c, 2, t1 - c.jt[1]);
    c.jt[0] = t0;
    c.jt[1] = t1;

    const float sep = correct ? c.sep : c.sepNow;
    float bias = 0.f, ms = 1.f, is = 0.f;
    if (sep > 0.f) bias = sep / h; // may still close this gap
    else if (correct && sep < -kSlop)
    {
        bias = std::max(kBiasRate * (sep + kSlop), -kMaxPush);
        ms = kMassScale;
        is = kImpulseScale;
    }
    const float jn = std::max(0.f, c.jn - c.m[0] * ms * (RelVel(a, b, c, 0) + bias) - is * c.jn);
    Push(a, b, c, 0, jn - c.jn);
    c.jn = jn;
    c.jnMax = std::max(c.jnMax, jn);
}

// ---- joints ----

static Mat3 Inverse(const Mat3& m)
{
    const Vec3 r0 = Cross(m.c1, m.c2), r1 = Cross(m.c2, m.c0), r2 = Cross(m.c0, m.c1);
    const float det = Dot(m.c0, r0);
    const float inv = std::fabs(det) > 1e-30f ? 1.f / det : 0.f;
    Mat3 o;
    o.c0 = Vec3(r0.x, r1.x, r2.x) * inv;
    o.c1 = Vec3(r0.y, r1.y, r2.y) * inv;
    o.c2 = Vec3(r0.z, r1.z, r2.z) * inv;
    return o;
}

// Column of K = (1/m) E - [r] I^-1 [r] for one body.
static Vec3 PointResponse(const Body& b, const Vec3& r, const Vec3& e)
{
    return e * b.invMass + Cross(b.invI * Cross(r, e), r);
}

static void Linear(Body& a, Body* b, const Vec3& ra, const Vec3& rb, const Vec3& j) // +j on b
{
    a.v -= j * a.invMass;
    a.w -= a.invI * Cross(ra, j);
    if (b)
    {
        b->v += j * b->invMass;
        b->w += b->invI * Cross(rb, j);
    }
}

static void Angular(Body& a, Body* b, const Vec3& j)
{
    a.w -= a.invI * j;
    if (b) b->w += b->invI * j;
}

static float AngResponse(const Body& a, const Body* b, const Vec3& l, const Vec3& r)
{
    return Dot(l, a.invI * r) + (b ? Dot(l, b->invI * r) : 0.f);
}

void World::PrepareJoint(Joint& j, float h)
{
    Body& a = Bodies[size_t(j.a)];
    Body* b = j.b >= 0 ? &Bodies[size_t(j.b)] : nullptr;
    j.ra = a.xf.rot.Rotate(j.def.localA);
    j.rb = b ? b->xf.rot.Rotate(j.def.localB) : Vec3();
    const Vec3 pa = a.xf.pos + j.ra, pb = b ? b->xf.pos + j.rb : j.def.localB;
    const Vec3 d = pb - pa;

    if (j.def.type == JointDef::Rope)
    {
        const float dist = Length(d), stretch = dist - j.def.length;
        j.active = stretch > 0.f && dist > 1e-4f;
        if (!j.active) { j.jrope = 0.f; return; }
        j.u = d / dist;
        const float inv = Dot(j.u, PointResponse(a, j.ra, j.u)) + (b ? Dot(j.u, PointResponse(*b, j.rb, j.u)) : 0.f);
        if (inv <= 0.f) { j.active = false; return; }
        // A chain is a stiff spring that only pulls: 3 % longer at its breaking force. Solved
        // implicitly, hence stable for any pair of masses.
        const float strength = j.def.breakForce > 0.f ? j.def.breakForce : 600000.f;
        const float k = strength / (0.03f * j.def.length);
        const float c = 0.4f * std::sqrt(k / inv);
        j.gamma = 1.f / (h * (c + h * k));
        j.biasRope = stretch * h * k * j.gamma;
        j.mRope = 1.f / (inv + j.gamma);
        Linear(a, b, j.ra, j.rb, j.u * j.jrope);
        return;
    }

    Mat3 kMat;
    kMat.c0 = PointResponse(a, j.ra, {1.f, 0.f, 0.f});
    kMat.c1 = PointResponse(a, j.ra, {0.f, 1.f, 0.f});
    kMat.c2 = PointResponse(a, j.ra, {0.f, 0.f, 1.f});
    if (b)
    {
        kMat.c0 += PointResponse(*b, j.rb, {1.f, 0.f, 0.f});
        kMat.c1 += PointResponse(*b, j.rb, {0.f, 1.f, 0.f});
        kMat.c2 += PointResponse(*b, j.rb, {0.f, 0.f, 1.f});
    }
    j.kInv = Inverse(kMat);
    j.bias = d * (kJointBeta / h);
    const float bl = Length(j.bias);
    if (bl > 5.f) j.bias *= 5.f / bl;
    Linear(a, b, j.ra, j.rb, j.jp);

    if (j.def.type != JointDef::Hinge) return;
    j.ax = a.xf.rot.Rotate(j.def.axis);
    j.t1 = AnyPerp(j.ax);
    j.t2 = Cross(j.ax, j.t1);
    const Vec3 axB = b ? b->xf.rot.Rotate(j.axisB) : j.axisB;
    const Vec3 err = Cross(j.ax, axB);
    j.bias1 = Clamp(Dot(j.t1, err) * kJointBeta / h, -4.f, 4.f);
    j.bias2 = Clamp(Dot(j.t2, err) * kJointBeta / h, -4.f, 4.f);
    const float k11 = AngResponse(a, b, j.t1, j.t1), k12 = AngResponse(a, b, j.t1, j.t2), k22 = AngResponse(a, b, j.t2, j.t2);
    const float det = k11 * k22 - k12 * k12;
    const float inv = det > 1e-30f ? 1.f / det : 0.f;
    j.a11 = k22 * inv;
    j.a12 = -k12 * inv;
    j.a22 = k11 * inv;
    const float kAxis = AngResponse(a, b, j.ax, j.ax);
    j.mAxis = kAxis > 1e-20f ? 1.f / kAxis : 0.f;
    j.angle = HingeAngle((uint32_t(j.gen) << 16) | uint32_t(&j - Joints.data() + 1));
    if (!j.motor) j.jmotor = 0.f;
    if (!j.def.hasLimits) j.jlo = j.jhi = 0.f;
    Angular(a, b, j.t1 * j.jang[0] + j.t2 * j.jang[1] + j.ax * (j.jmotor + j.jlo - j.jhi));
}

void World::SolveJoint(Joint& j, float h, bool correct)
{
    Body& a = Bodies[size_t(j.a)];
    Body* b = j.b >= 0 ? &Bodies[size_t(j.b)] : nullptr;
    auto relPoint = [&]() { return (b ? b->VelAt(j.rb) : Vec3()) - a.VelAt(j.ra); };

    if (j.def.type == JointDef::Rope)
    {
        if (!j.active) return;
        const float next = std::min(0.f, j.jrope - j.mRope * (Dot(relPoint(), j.u) + j.biasRope + j.gamma * j.jrope));
        Linear(a, b, j.ra, j.rb, j.u * (next - j.jrope));
        j.jrope = next;
        return;
    }
    if (j.def.type == JointDef::Hinge)
    {
        auto relW = [&]() { return (b ? b->w : Vec3()) - a.w; };
        if (j.motor)
        {
            const float limit = j.motorTorque * h;
            const float next = Clamp(j.jmotor - j.mAxis * (Dot(relW(), j.ax) - j.motorSpeed), -limit, limit);
            Angular(a, b, j.ax * (next - j.jmotor));
            j.jmotor = next;
        }
        if (j.def.hasLimits)
        {
            auto bias = [&](float gap) { return gap > 0.f ? gap / h : (correct ? std::max(gap * kJointBeta / h, -4.f) : 0.f); };
            float next = std::max(0.f, j.jlo - j.mAxis * (Dot(relW(), j.ax) + bias(j.angle - j.def.minAngle)));
            Angular(a, b, j.ax * (next - j.jlo));
            j.jlo = next;
            next = std::max(0.f, j.jhi - j.mAxis * (-Dot(relW(), j.ax) + bias(j.def.maxAngle - j.angle)));
            Angular(a, b, j.ax * (j.jhi - next));
            j.jhi = next;
        }
        const Vec3 w = relW();
        const float c1 = Dot(w, j.t1) + (correct ? j.bias1 : 0.f), c2 = Dot(w, j.t2) + (correct ? j.bias2 : 0.f);
        const float l1 = -(j.a11 * c1 + j.a12 * c2), l2 = -(j.a12 * c1 + j.a22 * c2);
        j.jang[0] += l1;
        j.jang[1] += l2;
        Angular(a, b, j.t1 * l1 + j.t2 * l2);
    }
    const Vec3 l = j.kInv * -(relPoint() + (correct ? j.bias : Vec3()));
    j.jp += l;
    Linear(a, b, j.ra, j.rb, l);
}

void World::Solve(float h)
{
    // Restitution needs the approach speeds before anything is applied.
    for (Contact& c : GroundC) PrepareContact(c);
    for (Contact& c : PairC) PrepareContact(c);
    auto warm = [this](const Contact& c)
    {
        Body& a = Bodies[size_t(c.a)];
        Body* b = c.b >= 0 ? &Bodies[size_t(c.b)] : nullptr;
        Push(a, b, c, 0, c.jn);
        Push(a, b, c, 1, c.jt[0]);
        Push(a, b, c, 2, c.jt[1]);
    };
    for (const Contact& c : GroundC) warm(c);
    for (const Contact& c : PairC) warm(c);
    auto awake = [this](const Joint& j)
    {
        if (!j.used) return false;
        const Body& a = Bodies[size_t(j.a)];
        const bool restA = a.Kinematic() || a.sleeping;
        const bool restB = j.b < 0 || Bodies[size_t(j.b)].Kinematic() || Bodies[size_t(j.b)].sleeping;
        return !(restA && restB);
    };
    for (Joint& j : Joints)
        if (awake(j)) PrepareJoint(j, h);

    auto sweep = [&](bool correct)
    {
        for (Joint& j : Joints)
            if (awake(j)) SolveJoint(j, h, correct);
        for (Contact& c : PairC) SolveContact(c, h, correct);
        for (Contact& c : GroundC) SolveContact(c, h, correct);
    };
    for (int i = 0; i < kIterations; ++i) sweep(true);

    for (Contact& c : GroundC) c.sepNow = c.sep + h * RelVel(Bodies[size_t(c.a)], nullptr, c, 0);
    for (Contact& c : PairC) c.sepNow = c.sep + h * RelVel(Bodies[size_t(c.a)], &Bodies[size_t(c.b)], c, 0);
    for (Body& b : Bodies)
    {
        if (!b.used || b.sleeping || b.Kinematic()) continue;
        b.xf.pos += b.v * h;
        const Quat dq = Quat(b.w.x, b.w.y, b.w.z, 0.f) * b.xf.rot;
        b.xf.rot.x += dq.x * 0.5f * h;
        b.xf.rot.y += dq.y * 0.5f * h;
        b.xf.rot.z += dq.z * 0.5f * h;
        b.xf.rot.w += dq.w * 0.5f * h;
        b.xf.rot.Renormalize();
    }
    for (int i = 0; i < kRelaxIterations; ++i) sweep(false);

    auto bounce = [this](Contact& c)
    {
        if (c.rest <= 0.f || c.vn0 > -kBounceSpeed || c.jnMax <= 0.f) return;
        Body& a = Bodies[size_t(c.a)];
        Body* b = c.b >= 0 ? &Bodies[size_t(c.b)] : nullptr;
        const float jn = std::max(0.f, c.jn - c.m[0] * (RelVel(a, b, c, 0) + c.rest * c.vn0));
        Push(a, b, c, 0, jn - c.jn);
        c.jn = jn;
    };
    for (Contact& c : PairC) bounce(c);
    for (Contact& c : GroundC) bounce(c);

    // Rolling and spinning resistance of round shapes: contacts are patches, not points.
    auto resist = [this](const Contact& c)
    {
        if (c.roll <= 0.f || c.jn <= 0.f) return;
        Body& a = Bodies[size_t(c.a)];
        Body* b = c.b >= 0 ? &Bodies[size_t(c.b)] : nullptr;
        const Vec3 rel = a.w - (b ? b->w : Vec3());
        const float turn = Dot(rel, c.n);
        const Vec3 parts[2] = {rel - c.n * turn, c.n * turn};
        for (int k = 0; k < 2; ++k)
        {
            const float speed = Length(parts[k]);
            if (speed < 1e-6f) continue;
            const Vec3 axis = parts[k] / speed;
            // Rolling also has to stop the body moving over the contact.
            const float arm = k == 0 ? Length(c.p - a.xf.pos) : 0.f;
            const float inv = AngResponse(a, b, axis, axis) + a.invMass * arm * arm;
            if (inv <= 0.f) continue;
            Angular(a, b, axis * std::min(speed / inv, c.roll * c.jn));
        }
    };
    for (const Contact& c : PairC) resist(c);
    for (const Contact& c : GroundC) resist(c);
}
void World::FinishJoints(float h)
{
    for (size_t i = 0; i < Joints.size(); ++i)
    {
        Joint& j = Joints[i];
        if (!j.used) continue;
        if (Bodies[size_t(j.a)].sleeping && (j.b < 0 || Bodies[size_t(j.b)].sleeping)) continue;
        const float f = (j.def.type == JointDef::Rope ? -j.jrope : Length(j.jp)) / h;
        // Rigid joints spike on impacts: average about three substeps before judging them.
        j.force = j.def.type == JointDef::Rope ? f : j.force + (f - j.force) * 0.35f;
        if (j.def.breakForce > 0.f && j.force > j.def.breakForce)
            DestroyJoint((uint32_t(j.gen) << 16) | uint32_t(i + 1));
    }
}
} // namespace phys
} // namespace terra
