// Creation, state, mass, chassis contact, trailer coupling, parts, telemetry and saving.
#include "Vehicle/BikeGeometry.h"
#include "Vehicle/VehicleSim.h"

#include <atomic>
#include <cstring>

namespace terra
{
namespace veh
{
namespace
{
constexpr uint32_t kSaveMagic = 0x31485654u; // "TVH1"
constexpr float kCouplingReach = 1.2f;       // m between hitch and tongue

bool Finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool Finite(const Transform& t) { return Finite(t.pos) && std::isfinite(t.rot.x + t.rot.y + t.rot.z + t.rot.w); }

Vec3 BoxInertia(const BodySpec& b, float mass)
{
    const Vec3 s = b.size;
    const float k = mass / 12.f;
    return {k * (s.y * s.y + s.z * s.z), k * (s.x * s.x + s.z * s.z), k * (s.x * s.x + s.y * s.y)};
}
} // namespace

std::vector<Machine*>& Fleet()
{
    static std::vector<Machine*> list; // book-keeping only: entries are matched by simulation
    return list;
}

std::recursive_mutex& FleetLock()
{
    static std::recursive_mutex lock;
    return lock;
}

Machine::Machine(EVehicle type, IPhysics& physics, const Vec3& pos, float yaw)
    : P(physics), T(physics.Terrain()), S(GetSpec(type))
{
    static std::atomic<uint32_t> groups{0};
    Group = 0x56000000u + ++groups;
    Count = S.articulated ? 2 : 1;
    for (int j = 0; j < 4; ++j) St.joint[j] = S.tool.start[j];
    St.engine = S.engine.idle;

    for (size_t i = 0; i < S.contacts.size(); ++i)
    {
        const ContactSpec& c = S.contacts[i];
        C[i].spring = c.load / c.sag;
        C[i].down = c.gap ? 0.f : c.sag;
        C[i].damper = 2.f * c.damping * std::sqrt(C[i].spring * c.load / kGravity);
    }
    for (int b = 0; b < Count; ++b)
    {
        BodyDef d;
        d.mass = S.body[b].mass;
        d.inertia = BoxInertia(S.body[b], d.mass);
        d.transform.pos = S.body[b].com;
        d.friction = 0.45f;
        d.restitution = 0.02f;
        d.linearDamping = 0.f;
        d.angularDamping = type == EVehicle::DirtBike ? 0.3f : 0.08f;
        d.flags = BodyNoTerrain;
        d.group = Group;
        d.userTag = type == EVehicle::Trailer ? TagTrailer : TagVehicle;
        Ids[b] = P.CreateBody(d);
    }

    // Stand on the slope below: plane through four points around the spot.
    Transform t;
    t.pos = pos;
    t.rot = YawRight(yaw);
    const Vec3 f = t.rot.Rotate({1.5f, 0.f, 0.f}), r = t.rot.Rotate({0.f, 1.f, 0.f});
    const auto h = [this](const Vec3& p) { return T.HeightAt(p.x, p.y); };
    const float ground = h(pos);
    if (pos.z < ground + 0.5f)
    {
        const float pitch = std::atan2(h(pos + f) - h(pos - f), 3.f);
        const float roll = std::atan2(h(pos - r) - h(pos + r), 2.f);
        t.rot = t.rot * PitchUp(Clamp(pitch, -0.6f, 0.6f)) * RollRight(Clamp(roll, -0.6f, 0.6f));
    }
    Teleport(t);
    P.AddListener(this);
    const std::lock_guard<std::recursive_mutex> hold(FleetLock());
    Fleet().push_back(this);
}

Machine::~Machine()
{
    Uncouple();
    P.RemoveListener(this);
    {
        const std::lock_guard<std::recursive_mutex> hold(FleetLock());
        std::vector<Machine*>& f = Fleet();
        f.erase(std::remove(f.begin(), f.end(), this), f.end());
    }
    for (int b = 0; b < Count; ++b) P.DestroyBody(Ids[b]);
}

void Machine::MakeHinge()
{
    if (Count < 2) return;
    if (Hinge) P.DestroyJoint(Hinge);
    JointDef j;
    j.type = JointDef::Hinge;
    j.a = Ids[0];
    j.b = Ids[1];
    j.localA = S.hinge - S.body[0].com;
    j.localB = S.hinge - S.body[1].com;
    j.hasLimits = true;
    j.minAngle = -S.artMax - 0.03f;
    j.maxAngle = S.artMax + 0.03f;
    Hinge = P.CreateJoint(j);
}

Transform Machine::Model(int body) const
{
    Transform t = P.GetState(Ids[body]).transform;
    t.pos -= t.rot.Rotate(S.body[body].com);
    return t;
}

void Machine::ReadBodies()
{
    for (int b = 0; b < Count; ++b)
    {
        const BodyState s = P.GetState(Ids[b]);
        B[b].com = s.transform.pos;
        B[b].model = s.transform;
        B[b].model.pos -= s.transform.rot.Rotate(S.body[b].com);
        B[b].v = s.vel;
        B[b].w = s.angVel;
        B[b].mass = s.mass;
    }
}

void Machine::Teleport(const Transform& where)
{
    if (!Finite(where)) return;
    Uncouple();
    Transform t = where;
    t.rot.Renormalize();
    // Never start inside the ground.
    float lift = 0.f;
    for (const ContactSpec& c : S.contacts)
    {
        const Vec3 p = t.ToWorld(c.pos - Vec3(0.f, 0.f, c.radius));
        lift = std::max(lift, T.HeightAt(p.x, p.y) - p.z);
    }
    t.pos.z += std::min(lift, 5.f);
    for (int b = 0; b < Count; ++b)
    {
        Transform body = t;
        body.pos = t.ToWorld(S.body[b].com);
        P.SetTransform(Ids[b], body, true);
    }
    MakeHinge();
    for (int u = 0; u < kMaxUnits; ++u) St.omega[u] = 0.f;
    for (Contact& c : C) { c.stick = {}; c.known = false; c.wet = 0.f; c.ground = TerrainSample(); }
    Blade.valid = Ripper.valid = false;
    ForgetBack();
    Blade.strain = Ripper.strain = 0.f;
    St.steer = SteerAngle = 0.f;
    St.gear = St.dir = 0;
    Throttle = Brake = 0.f;
    PairForce = FinalTorque = 0.f;
    FallTimer = 0.f;
    LastGood = t;
    ShapesDirty = true;
    ReadBodies();
    UpdateMass();
}

void Machine::SetInput(const VehicleInput& in)
{
    const auto axis = [](float v, float lo) { return std::isfinite(v) ? Clamp(v, lo, 1.f) : 0.f; };
    In = in;
    In.throttle = axis(in.throttle, -1.f);
    In.steer = axis(in.steer, -1.f);
    In.brake = axis(in.brake, 0.f);
    for (float& h : In.hydraulic) h = axis(h, -1.f);
    if (!Finite(in.gradePoint) || !Finite(in.gradeNormal) || in.gradeNormal.z < 0.3f) In.autoGrade = false;
}

// ---- mass, collision shapes, chassis on the ground ----

void Machine::UpdateMass()
{
    LoadMass = St.load.Mass();
    if (std::fabs(LoadMass - AppliedMass) < 0.004f * S.body[S.tool.body].mass && LoadMass > 0.f) return;
    AppliedMass = LoadMass;
    const BodySpec& b = S.body[S.tool.body];
    Vec3 inertia = BoxInertia(b, b.mass);
    const Vec3 load = BoxInertia({0.f, {}, {b.size.x * 0.7f, b.size.y * 0.8f, 1.f}}, LoadMass);
    P.SetMass(Ids[S.tool.body], b.mass + LoadMass, inertia + load);
}

// The body frame stays at the nominal centre of mass; moving tools, the swung house and the load
// shift the real one, which is applied as the exact gravity moment of the lumps.
void Machine::ApplyLumps()
{
    Extra.clear();
    ToolLumps(Extra);
    Vec3 moment[2];
    for (const Lump& l : S.lumps) moment[l.body] += (l.pos - S.body[l.body].com) * l.mass;
    for (const Lump& l : Extra) moment[l.body] += (l.pos - S.body[l.body].com) * l.mass;
    for (int b = 0; b < Count; ++b)
        P.AddTorque(Ids[b], Cross(B[b].model.rot.Rotate(moment[b]), Vec3(0.f, 0.f, -kGravity)));
}

void Machine::UpdateShapes()
{
    ShapesDirty = false;
    for (int b = 0; b < Count; ++b)
    {
        ShapeBuf.clear();
        const auto add = [&](const Transform& at, const Vec3& half)
        {
            Shape s;
            s.type = Shape::Box;
            s.local = at;
            s.local.pos -= S.body[b].com;
            s.halfExtents = half;
            ShapeBuf.push_back(s);
        };
        const auto addAt = [&](const Transform& parent, const Vec3& centre, const Vec3& half)
        {
            Transform t;
            t.pos = centre;
            add(Compose(parent, t), half);
        };
        for (const BoxSpec& x : S.boxes)
            if (x.body == b) addAt(Transform(), x.centre, x.half);
        const ToolSpec& t = S.tool;
        if (b == t.body)
        {
            switch (S.type)
            {
            case EVehicle::Dozer:
                addAt(ToolPose(), {-0.1f, 0.f, 0.65f}, {0.1f, 1.6f, 0.65f});
                break;
            case EVehicle::WheelLoader:
                addAt(ArmPose(), {1.4f, 0.f, 0.f}, {1.35f, 0.55f, 0.15f});
                addAt(ToolPose(), {0.05f, 0.f, 0.35f}, {0.08f, 1.37f, 0.6f});  // back
                addAt(ToolPose(), {0.65f, 0.f, -0.2f}, {0.6f, 1.37f, 0.06f});  // floor
                break;
            case EVehicle::Excavator:
                addAt(HousePose(), {-0.75f, 0.f, 1.65f}, {1.9f, 1.25f, 0.65f});
                addAt(HousePose(), {0.55f, -0.75f, 2.1f}, {0.8f, 0.5f, 0.75f});
                addAt(BoomPose(), {2.85f, 0.f, 0.35f}, {2.7f, 0.2f, 0.3f});
                addAt(StickPose(), {1.35f, 0.f, 0.1f}, {1.6f, 0.16f, 0.2f});
                addAt(ToolPose(), {0.75f, 0.f, 0.15f}, {0.65f, 0.6f, 0.12f});
                break;
            case EVehicle::ArticulatedTruck:
            case EVehicle::Trailer:
            {
                const Vec3 lo(S.bed[0], S.bed[1], S.bed[2]), hi(S.bed[3], S.bed[4], S.bed[5]);
                Transform bed = BedPose();
                const Vec3 c = (lo + hi) * 0.5f - t.pivot, h = (hi - lo) * 0.5f;
                if (S.type == EVehicle::ArticulatedTruck)
                {
                    // V-shaped body: belly, two bends on each side, upright top (same outline as the drawn one).
                    const float z = lo.z - t.pivot.z;
                    addAt(bed, {c.x, 0.f, z - 0.03f}, {h.x, 0.55f, 0.05f});
                    const float bend[4][2] = {{0.55f, 0.f}, {0.73f, 0.38f}, {1.42f, 0.82f}, {1.46f, 1.60f}};
                    for (float side : {-1.f, 1.f})
                        for (int i = 0; i < 3; ++i)
                        {
                            const float y0 = bend[i][0], z0 = bend[i][1], y1 = bend[i + 1][0], z1 = bend[i + 1][1];
                            const Vec3 along = Normalize({0.f, side * (y1 - y0), z1 - z0}, {0.f, 0.f, 1.f});
                            const float a = std::atan2(along.z, along.y);
                            Transform wall;
                            wall.rot = Quat::FromAxisAngle({1.f, 0.f, 0.f}, a);
                            if (Dot(wall.rot.Rotate({0.f, 1.f, 0.f}), along) < 0.999f) wall.rot = Quat::FromAxisAngle({1.f, 0.f, 0.f}, -a);
                            const Vec3 out(0.f, side * std::fabs(along.z), -std::fabs(along.y));
                            wall.pos = Vec3(c.x, side * 0.5f * (y0 + y1), z + 0.5f * (z0 + z1)) + out * 0.05f;
                            add(Compose(bed, wall), {h.x, 0.5f * std::sqrt((y1 - y0) * (y1 - y0) + (z1 - z0) * (z1 - z0)), 0.05f});
                        }
                }
                else
                {
                    addAt(bed, {c.x, 0.f, lo.z - t.pivot.z}, {h.x, h.y, 0.08f});
                    addAt(bed, {c.x, lo.y - 0.05f, c.z}, {h.x, 0.05f, h.z});
                    addAt(bed, {c.x, hi.y + 0.05f, c.z}, {h.x, 0.05f, h.z});
                }
                addAt(bed, {hi.x - t.pivot.x, 0.f, c.z}, {0.05f, h.y, h.z});
                break;
            }
            default: break;
            }
        }
        P.SetShapes(Ids[b], ShapeBuf);
    }
}

// Belly, cab and corners against the terrain: grounding, rolling over, a fallen bike.
void Machine::ApplyHull(float dt)
{
    for (int b = 0; b < Count; ++b)
    {
        const size_t n = S.hull[b].size();
        const float m = B[b].mass, k = m * kGravity / 0.04f, c = m * 6.f;
        const float mc = m / 3.f;
        for (size_t i = 0; i < n; ++i)
        {
            const Vec3 p = B[b].model.ToWorld(S.hull[b][i]);
            const float ground = T.HeightAt(p.x, p.y), pen = ground - p.z;
            if (pen <= 0.f) continue;
            const Vec3 v = VelAt(b, p);
            // Deep in the ground it is lifted out at 1 m/s at most, not shot out like a spring. Counted from the ground that
            // it moves over: uphill the machine rises with it.
            const float out = v.z - (T.HeightAt(p.x + v.x * dt, p.y + v.y * dt) - ground) / dt;
            const float N = Clamp(k * 0.5f * pen - c * 0.5f * v.z, 0.f, std::min(8.f * m * kGravity, mc * std::max(0.f, 1.f - out) / dt));
            const float sideways = std::sqrt(v.x * v.x + v.y * v.y);
            // Friction limited by what stops the point in one step.
            const float f = std::min(0.55f * N, mc * sideways / dt * 0.3f);
            Vec3 force(0.f, 0.f, N);
            if (sideways > 1e-4f) force += Vec3(v.x, v.y, 0.f) * (-f / sideways);
            Push(b, force, p);
        }
    }
    // A parked trailer rests on its jack.
    if (S.type == EVehicle::Trailer && !Towing)
    {
        const Vec3 p = B[0].model.ToWorld({2.6f, 0.f, 0.f});
        const float pen = T.HeightAt(p.x, p.y) - p.z + 0.03f;
        if (pen > 0.f)
        {
            const Vec3 v = VelAt(0, p);
            const float N = std::max(0.f, 160000.f * pen - 12000.f * v.z);
            Push(0, {-std::min(3000.f, 0.6f * N) * Clamp(v.x / 0.1f, -1.f, 1.f), -std::min(3000.f, 0.6f * N) * Clamp(v.y / 0.1f, -1.f, 1.f), N}, p);
        }
    }
}

// ---- trailer ----

void Machine::Uncouple()
{
    if (Coupling) P.DestroyJoint(Coupling);
    Coupling = 0;
    St.coupled = 0;
    if (Towing)
    {
        Towing->Coupling = 0;
        Towing->St.coupled = 0;
        Towing->Towing = nullptr;
        Towing = nullptr;
    }
}

// The hitch of a tractor within reach of a tongue closes on it; the trailer is pulled the last bit.
void Machine::ToggleCoupling(bool automatic)
{
    if (Towing) { if (!automatic) Uncouple(); return; }
    const bool trailer = S.type == EVehicle::Trailer;
    Machine* best = nullptr;
    float reach = kCouplingReach;
    const Vec3 mine = Model(S.hitchBody).ToWorld(S.hitch);
    const std::lock_guard<std::recursive_mutex> hold(FleetLock());
    for (Machine* m : Fleet())
    {
        if (m == this || &m->P != &P || m->Towing || (m->S.type == EVehicle::Trailer) == trailer || m->S.type == EVehicle::DirtBike) continue;
        const float d = Length(m->Model(m->S.hitchBody).ToWorld(m->S.hitch) - mine);
        if (d < reach) { reach = d; best = m; }
    }
    if (!best) return;
    Machine& tractor = trailer ? *best : *this;
    Machine& tow = trailer ? *this : *best;
    const Vec3 gap = tractor.Model(tractor.S.hitchBody).ToWorld(tractor.S.hitch) - tow.Model(0).ToWorld(tow.S.hitch);
    BodyState s = P.GetState(tow.Ids[0]);
    s.transform.pos += gap;
    P.SetTransform(tow.Ids[0], s.transform, false);
    JointDef j;
    j.type = JointDef::Ball;
    j.a = tractor.HitchBody();
    j.b = tow.Ids[0];
    j.localA = tractor.S.hitch - tractor.S.body[tractor.S.hitchBody].com;
    j.localB = tow.S.hitch - tow.S.body[0].com;
    const JointId id = P.CreateJoint(j);
    if (!id) return;
    tractor.Coupling = tow.Coupling = id;
    tractor.Towing = &tow;
    tow.Towing = &tractor;
    tow.St.coupled = 1;
}

// ---- the substep ----

void Machine::PreSubstep(float dt)
{
    ReadBodies();
    bool ok = true;
    for (int b = 0; b < Count; ++b)
        ok = ok && Finite(B[b].model) && Finite(B[b].v) && Finite(B[b].w) && LengthSq(B[b].v) < 1e5f && LengthSq(B[b].w) < 1e4f;
    if (!ok)
    {
        Teleport(LastGood);
        return;
    }
    if (Steps % 240 == 0) LastGood = B[0].model;

    if (S.type == EVehicle::Trailer && St.coupled && !Towing) // restored while hitched
    {
        ToggleCoupling(true);
        CoupleTimer += dt;
        if (!Towing && CoupleTimer > 3.f) { St.coupled = 0; CoupleTimer = 0.f; }
    }
    if (In.toolAction && !LastToolAction && S.type != EVehicle::Compactor && S.type != EVehicle::Excavator &&
        S.type != EVehicle::DirtBike && S.type != EVehicle::Trailer)
        ToggleCoupling(false);
    LastToolAction = In.toolAction;
    if (S.type == EVehicle::Trailer)
    {
        // The tractor's lines work the trailer: brakes, and the third lever tips the bed.
        In = VehicleInput();
        if (Towing)
        {
            In.brake = Towing->Brake;
            In.handbrake = Towing->In.handbrake || Towing->Hold;
            if (Towing->S.type != EVehicle::Dozer) In.hydraulic[0] = Towing->In.hydraulic[2];
        }
        else In.handbrake = true;
    }

    const Vec3 fwd = B[0].model.rot.Rotate({1.f, 0.f, 0.f});
    Speed = Dot(VelAt(0, B[0].model.pos), fwd);
    float gas = In.throttle;
    if (S.type == EVehicle::Dozer)
    {
        float tail = 0.f;
        for (size_t i = 0; i < S.contacts.size(); ++i) if (S.contacts[i].pos.x < -0.5f) tail += C[i].N;
        TailLoad += (tail - TailLoad) * std::min(1.f, 10.f * dt);
        // The blade holds and the tail comes up: he takes his foot off before the machine goes over it. Reverse still works.
        if (gas > 0.f && fwd.z < -0.21f && TailUp()) gas = 0.f;
        // Climbing with the blade hanging free below the tracks: at full speed over the crest it would stab into the far side.
        const bool hanging = !In.autoGrade && fwd.z > 0.12f && Blade.soil.cutDepth < 0.02f && (St.joint[0] < 0.03f || In.hydraulic[0] < -0.1f);
        CrestTimer = hanging ? 1.f : std::max(0.f, CrestTimer - dt);
        if (CrestTimer > 0.f && gas > 0.f) gas *= Clamp((1.5f - Speed) / 0.4f, 0.f, 1.f);
    }
    Throttle = Approach(Throttle, gas, dt * 5.f);
    for (int i = 0; i < 4; ++i) Hyd[i] = Approach(Hyd[i], In.hydraulic[i], dt * 6.f);

    Tools(dt);
    FindContacts(dt);
    Engine(dt);
    if (S.type == EVehicle::DirtBike) BikeControl(dt);
    SolveUnits(dt);
    ApplyTraction(dt);
    if (S.articulated) Articulate(dt);
    ApplyLumps();
    ApplyHull(dt);
    const float air = 0.5f * 1.2f * S.dragArea * Length(B[0].v);
    if (air > 1.f) Push(0, B[0].v * -air, B[0].com);
    PressSoil(dt);
    if (Steps % 4 == 0)
    {
        UpdateMass();
        if (ShapesDirty) UpdateShapes();
    }
    ++Steps;
}

// ---- output ----

Vec3 Machine::SeatLocal() const
{
    return S.type == EVehicle::Excavator ? HousePose().ToWorld(S.seat) : S.seat;
}

Vec3 Machine::HitchLocal() const
{
    return S.hitchBody == 0 ? S.hitch : Model(0).ToLocal(Model(S.hitchBody).ToWorld(S.hitch));
}

const std::vector<PartPose>& Machine::Parts() const
{
    PartList.clear();
    const Transform m0 = Model(0);
    Transform rel; // body 1 in the space of the main model
    if (Count == 2)
    {
        const Transform m1 = Model(1);
        rel.pos = m0.ToLocal(m1.pos);
        rel.rot = m0.rot.Conjugate() * m1.rot;
        rel.rot.Renormalize();
    }
    const auto add = [&](EPart part, int index, int body, const Transform& t, float spin)
    { PartList.push_back({part, static_cast<uint8_t>(index), body ? Compose(rel, t) : t, spin}); };
    add(EPart::Chassis, 0, 0, Transform(), 0.f);
    if (Count == 2) add(EPart::RearFrame, 0, 1, Transform(), 0.f);

    // The bike has a real fork and swingarm: its wheels are drawn on their axles.
    bike::Pose moto;
    const bool isBike = S.type == EVehicle::DirtBike;
    if (isBike)
    {
        const float travel[2] = {C[0].e, C[1].e};
        Vec3 ground[2];
        for (int i = 0; i < 2; ++i) ground[i] = C[i].on ? m0.rot.Conjugate().Rotate(C[i].n) : Vec3(0.f, 0.f, 1.f);
        moto = bike::Place(SteerAngle, travel, ground);
    }

    if (S.tracked)
    {
        add(EPart::TrackLeft, 0, 0, Transform(), St.angle[0]);
        add(EPart::TrackRight, 1, 0, Transform(), St.angle[1]);
    }
    else
        for (size_t i = 0; i < S.contacts.size(); ++i)
        {
            const ContactSpec& c = S.contacts[i];
            const bool drum = S.type == EVehicle::Compactor && c.unit == 2;
            if (drum && c.pos.y != 0.f) continue;
            Transform t;
            t.pos = c.pos + Vec3(0.f, 0.f, C[i].e);
            if (c.steered) t.rot = YawRight(SteerAngle);
            if (isBike) t = moto.wheel[c.unit];
            add(drum ? EPart::Drum : EPart::Wheel, c.unit, c.body, t, St.angle[c.unit]);
        }
    switch (S.type)
    {
    case EVehicle::Dozer:
    {
        add(EPart::Arm, 0, 0, ArmPose(), 0.f);
        add(EPart::Blade, 0, 0, ToolPose(), 0.f);
        Transform r;
        r.pos = {-2.35f, 0.f, -St.joint[3]};
        add(EPart::Ripper, 0, 0, r, 0.f);
        break;
    }
    case EVehicle::WheelLoader:
        add(EPart::Arm, 0, 1, ArmPose(), 0.f);
        add(EPart::Bucket, 0, 1, ToolPose(), 0.f);
        break;
    case EVehicle::Excavator:
        add(EPart::Cab, 0, 0, HousePose(), 0.f);
        add(EPart::Boom, 0, 0, BoomPose(), 0.f);
        add(EPart::Stick, 0, 0, StickPose(), 0.f);
        add(EPart::Bucket, 0, 0, ToolPose(), 0.f);
        break;
    case EVehicle::ArticulatedTruck: add(EPart::Bed, 0, 1, BedPose(), 0.f); break;
    case EVehicle::Trailer: add(EPart::Bed, 0, 0, BedPose(), 0.f); break;
    case EVehicle::DirtBike:
        add(EPart::Handlebar, 0, 0, moto.head, 0.f);
        add(EPart::Fork, 0, 0, moto.fork, 0.f);
        add(EPart::Swingarm, 0, 0, moto.arm, 0.f); // local -X points at the rear axle
        break;
    default: break;
    }
    return PartList;
}

VehicleTelemetry Machine::Telemetry() const
{
    VehicleTelemetry t;
    const Transform m = Model(0);
    const Vec3 f = m.rot.Rotate({1.f, 0.f, 0.f}), r = m.rot.Rotate({0.f, 1.f, 0.f});
    t.speed = Dot(P.PointVelocity(Ids[0], m.pos), f);
    t.rpm = St.engine * 60.f / (2.f * kPi);
    t.engineLoad = EngineLoad;
    t.gear = St.dir < 0 ? -1 : (St.dir == 0 ? 0 : St.gear + 1);
    t.fuel = St.fuel;
    t.slip = MaxSlip;
    t.hydraulicPressure = HydPressure;
    t.loadMass = LoadMass;
    if (S.tool.capacity > 0.f) t.loadFraction = Clamp(St.load.Total() / S.tool.capacity, 0.f, 1.f);
    if (S.type == EVehicle::Dozer && Blade.inSoil)
    {
        // The blade load stays part of the terrain: report the heap being pushed.
        const SoilProps s = GetSoilProps(Blade.soil.soil, Blade.soil.moisture);
        t.loadFraction = Clamp(Blade.soil.pushedVolume / S.tool.capacity, 0.f, 1.f);
        t.loadMass = Blade.soil.pushedVolume * s.density / std::max(1.f, s.swell);
    }
    t.bladeForce = Length(Blade.force) + Length(Ripper.force);
    t.pitch = std::asin(Clamp(f.z, -1.f, 1.f));
    t.roll = std::asin(Clamp(-r.z, -1.f, 1.f));
    t.engineRunning = Running && S.trans != ETrans::None;
    return t;
}

SoilLoad Machine::TakeLoad()
{
    const SoilLoad out = St.load;
    St.load = SoilLoad();
    UpdateMass();
    return out;
}

void Machine::Save(std::vector<uint8_t>& out) const
{
    State s = St;
    for (int b = 0; b < Count; ++b)
    {
        const BodyState bs = P.GetState(Ids[b]);
        s.body[b] = bs.transform;
        s.vel[b] = bs.vel;
        s.ang[b] = bs.angVel;
    }
    const uint32_t head[2] = {kSaveMagic, static_cast<uint32_t>(S.type)};
    out.resize(sizeof(head) + sizeof(State) + sizeof(EArms));
    std::memcpy(out.data(), head, sizeof(head));
    std::memcpy(out.data() + sizeof(head), &s, sizeof(State));
    std::memcpy(out.data() + sizeof(head) + sizeof(State), &Arms, sizeof(EArms));
}

bool Machine::Restore(const uint8_t* data, size_t size)
{
    uint32_t head[2];
    const size_t old = sizeof(head) + sizeof(State); // saves from before the arms could float
    if (!data || (size != old && size != old + sizeof(EArms))) return false;
    std::memcpy(head, data, sizeof(head));
    if (head[0] != kSaveMagic || head[1] != static_cast<uint32_t>(S.type)) return false;
    State s;
    std::memcpy(&s, data + sizeof(head), sizeof(State));
    const auto within = [](float v, float lo, float hi) { return v >= lo && v <= hi; }; // false for NaN
    for (int b = 0; b < Count; ++b)
        if (!Finite(s.body[b]) || !Finite(s.vel[b]) || !Finite(s.ang[b])) return false;
    for (int u = 0; u < kMaxUnits; ++u) if (!std::isfinite(s.omega[u]) || !std::isfinite(s.angle[u])) return false;
    for (int j = 0; j < 4; ++j) if (!within(s.joint[j], S.tool.lo[j] - 0.01f, S.tool.hi[j] + 0.01f)) return false;
    for (float v : s.load.volume) if (!within(v, 0.f, 100.f)) return false;
    if (!within(s.fuel, 0.f, 1.f) || !within(s.engine, 0.f, 2.f * S.engine.limit) || !within(s.load.moisture, 0.f, 1.f) ||
        !within(s.steer, -2.f, 2.f) || !within(s.slope, -2.f, 2.f) || s.dir < -1 || s.dir > 1 || s.gear < 0 || s.gear > std::max(0, int(S.gears.size()) - 1)) return false;

    EArms arms = EArms::Held;
    if (size > old) std::memcpy(&arms, data + old, sizeof(EArms));
    if (arms > EArms::Pushing) return false;

    Transform m = s.body[0];
    m.rot.Renormalize();
    m.pos -= m.rot.Rotate(S.body[0].com);
    Teleport(m); // straight, so the hinge keeps its zero
    St = s;
    Arms = arms;
    for (int b = 0; b < Count; ++b)
    {
        P.SetTransform(Ids[b], s.body[b], true);
        P.SetVelocity(Ids[b], s.vel[b], s.ang[b]);
    }
    SteerAngle = St.steer;
    CoupleTimer = 0.f;
    AppliedMass = -1.f;
    ReadBodies();
    UpdateMass();
    ShapesDirty = true;
    return true;
}
} // namespace veh

std::unique_ptr<IVehicle> CreateVehicle(EVehicle type, IPhysics& physics, const Vec3& pos, float yaw)
{
    if (static_cast<int>(type) >= static_cast<int>(EVehicle::Count)) return nullptr;
    return std::unique_ptr<IVehicle>(new veh::Machine(type, physics, pos, yaw));
}
} // namespace terra

namespace terra
{
void BucketHelp::Apply(const IVehicle& vehicle, VehicleInput& in)
{
    const bool wanted = on && vehicle.Type() == EVehicle::Excavator && in.hydraulic[0] > 0.05f && std::fabs(in.hydraulic[2]) < 0.05f;
    if (!wanted) { holding = false; return; }
    Quat house, bucket;
    for (const PartPose& p : vehicle.Parts())
    {
        if (p.part == EPart::Cab) house = p.local.rot;
        if (p.part == EPart::Bucket) bucket = p.local.rot;
    }
    const Vec3 dir = house.Unrotate(bucket.Rotate({1.f, 0.f, 0.f}));
    const float now = std::atan2(dir.z, dir.x);
    if (!holding) { holding = true; angle = now; }
    float turned = now - angle;
    if (turned > kPi) turned -= 2.f * kPi;
    if (turned < -kPi) turned += 2.f * kPi;
    // The boom turns at about a third of the speed of the bucket; the rest corrects what is left.
    in.hydraulic[2] = Clamp(0.32f * in.hydraulic[0] + 6.f * turned, -1.f, 1.f);
}

LoadProfile GetLoadProfile(const IVehicle& vehicle)
{
    return static_cast<const veh::Machine&>(vehicle).DrawnLoad(); // the only implementation
}

float AddLoad(IVehicle& vehicle, SoilLoad& from) { return static_cast<veh::Machine&>(vehicle).Fill(from); }
} // namespace terra
