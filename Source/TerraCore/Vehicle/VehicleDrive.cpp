// Suspension, soil contact, engine, transmission, differentials, steering, ruts.
#include "Terrain/ToolSurfaces.h"
#include "Vehicle/VehicleSim.h"

namespace terra
{
namespace veh
{
// ---- suspension: how far the ground pushes each wheel or track segment up ----

void Machine::FindContacts(float dt)
{
    const int n = int(S.contacts.size());
    GroundN = 0.f;
    float rise[kMaxContacts];
    Vec3 spot[kMaxContacts], ahead[kMaxContacts];
    for (int i = 0; i < n; ++i)
    {
        const ContactSpec& s = S.contacts[size_t(i)];
        const Body& b = B[s.body];
        const Vec3 up = b.model.rot.Rotate({0.f, 0.f, 1.f});
        Vec3 fwd = b.model.rot.Rotate({1.f, 0.f, 0.f});
        Vec3 axle = b.model.rot.Rotate({0.f, 1.f, 0.f});
        if (s.steered)
        {
            const float cs = std::cos(SteerAngle), sn = std::sin(SteerAngle);
            const Vec3 f = fwd * cs + axle * sn;
            axle = axle * cs - fwd * sn;
            fwd = f;
        }
        const Vec3 p0 = b.model.ToWorld(s.pos);
        const float lift = std::max(0.35f, up.z);
        float e = -1e9f;
        Vec3 at = p0;
        if (up.z < 0.15f) e = -1e9f; // on its side or roof: the hull points carry it
        else if (s.radius > 0.f)
        {
            // Lowest point of the wheel circle against five terrain heights along its arc.
            const float lean = std::sqrt(std::max(0.05f, 1.f - axle.z * axle.z));
            static const float arc[5] = {0.f, -0.35f, 0.35f, -0.7f, 0.7f};
            for (float a : arc)
            {
                const Vec3 q = p0 + fwd * (a * s.radius);
                const float need = (T.HeightAt(q.x, q.y) - q.z + s.radius * std::sqrt(1.f - a * a) * lean) / lift;
                if (need > e) { e = need; at = q; }
            }
        }
        else
        {
            const Vec3 side = axle * (0.3f * s.width);
            const Vec3 l = p0 - side, r = p0 + side;
            e = (0.5f * (T.HeightAt(l.x, l.y) + T.HeightAt(r.x, r.y)) - p0.z) / lift;
        }
        // Mud creeps back under a standing machine in steps of the grid: it bears the wheel smoothly.
        Contact& c = C[i];
        const float level = e * lift + p0.z;
        c.wet = std::max(c.wet - 0.5f * dt, Clamp((c.ground.moisture - 0.62f) / 0.15f, 0.f, 1.f) * Clamp(1.f - c.ground.compaction, 0.f, 1.f));
        if (c.known && c.wet > 0.f && e > -1e8f)
        {
            const float moved = std::hypot(p0.x - c.seen.x, p0.y - c.seen.y);
            c.level += (level - c.level) * std::min(1.f, dt / (1.2f * c.wet) + moved / 0.12f);
            c.level = Clamp(c.level, level - 0.4f, level + 0.4f);
            e = (c.level - p0.z) / lift;
        }
        else c.level = level;
        c.known = e > -1e8f;
        c.seen = p0;
        rise[i] = e;
        spot[i] = at;
        ahead[i] = fwd;
    }
    for (int i = 0; i < n; ++i)
    {
        const ContactSpec& s = S.contacts[size_t(i)];
        Contact& c = C[i];
        const Vec3 up = B[s.body].model.rot.Rotate({0.f, 0.f, 1.f}), fwd = ahead[i], at = spot[i];
        const float limitUp = s.bump + 0.12f;
        float e = rise[i];
        if (s.beam >= 0)
        {
            // The beam tips until both wheels stand on the ground or it reaches its stop; the spring sits in the middle.
            const float high = std::max(e, rise[s.beam]), low = std::max(std::min(e, rise[s.beam]), high - 2.f * s.swing);
            const float mid = 0.5f * (high + low), own = std::max(e, low);
            c.on = mid > -c.down && e >= low - 1e-4f;
            c.e = Clamp(mid, -c.down, limitUp) + (own - mid);
            e = mid;
            // At the stop the raised wheel carries both shares.
            if (mid > -c.down && std::min(rise[i], rise[s.beam]) < low - 1e-4f && c.on) e = 2.f * mid + c.down;
        }
        else
        {
            c.on = e > -c.down;
            c.e = Clamp(e, -c.down, limitUp);
        }
        c.N = 0.f;
        c.slip = 0.f;
        if (!c.on) { c.stick = {}; continue; }

        c.ground = T.Sample(at.x, at.y);
        c.n = c.ground.normal;
        c.p = Vec3(at.x, at.y, c.ground.height);
        c.f = Normalize(fwd - c.n * Dot(fwd, c.n), {1.f, 0.f, 0.f});
        c.r = Cross(c.n, c.f);
        const Vec3 v = VelAt(s.body, c.p);
        const float closing = -Dot(v, c.n) / std::max(0.35f, Dot(up, c.n));
        float N = c.spring * (std::min(e, limitUp) + c.down) + c.damper * closing;
        // The bump stop is rubber: it gives back only a part of the blow, or a hard landing would be a trampoline.
        if (e > s.bump) N += c.spring * 6.f * (std::min(e, limitUp + 0.1f) - s.bump) * Lerp(1.f, 0.35f, Clamp(-closing / 0.3f, 0.f, 1.f));
        c.N = Clamp(N, 0.f, 9.f * std::max(s.load, B[s.body].mass * kGravity / float(n)));
        c.vf = Dot(v, c.f);
        c.vl = Dot(v, c.r);
    }
    for (int i = 0; i < n; ++i) // damping differs between the ends of a beam: share that too
    {
        const int j = S.contacts[size_t(i)].beam;
        if (j > i && C[i].N > 0.f && C[j].N > 0.f) C[i].N = C[j].N = 0.5f * (C[i].N + C[j].N);
    }
    for (int i = 0; i + 1 < n; i += 2)
        if (S.contacts[size_t(i)].oscillating && C[i].N > 0.f && C[i + 1].N > 0.f)
            C[i].N = C[i + 1].N = 0.5f * (C[i].N + C[i + 1].N);
    for (int i = 0; i < n; ++i)
    {
        if (C[i].N > 0.f) ShearCurve(i, dt);
        GroundN += C[i].N;
    }
}

namespace
{
// Of the moisture of the ground, how much a machine feels at most: 1 = all of it.
float WorstMoisture(const Spec& s, ESoil soil)
{
    float most = 1.f;
    switch (s.type)
    {
    case EVehicle::Dozer: case EVehicle::Excavator: most = 0.60f; break;
    case EVehicle::Compactor: most = 0.55f; break;
    case EVehicle::WheelLoader: most = 0.48f; break;
    case EVehicle::ArticulatedTruck: most = 0.62f; break;
    case EVehicle::Trailer: most = 0.50f; break;
    default: return most;
    }
    if (soil == ESoil::Sand) return std::min(most, 0.35f); // damp sand is firm, and big tyres stand on it
    return soil == ESoil::Mud && !s.tracked ? most - 0.14f : most;
}
float Stretch(const Spec& s) { return s.tracked ? 1.f : s.type == EVehicle::DirtBike ? 0.f : 1.5f; }
template <class T> float Softness(const T& c) { return c.ground.soil == ESoil::Mud ? std::max(c.wet, Smooth01((c.ground.moisture - 0.3f) / 0.2f)) : c.wet; }
}
// Longitudinal soil force written as F = f0 + c (tread speed - ground speed), so that the wheel
// speed can be solved implicitly: the shear curve is far too stiff for an explicit step.
void Machine::ShearCurve(int i, float dt)
{
    const ContactSpec& s = S.contacts[size_t(i)];
    Contact& c = C[i];
    const float tread = St.omega[s.unit] * S.units[size_t(s.unit)].radius;
    const float d = tread - c.vf;
    TractionInput in;
    in.ground = c.ground;
    in.normalLoad = c.N / s.share;
    in.width = s.width;
    in.length = s.length;
    float plough = 1.f;
    if (const float most = WorstMoisture(S, c.ground.soil); most < 1.f)
    {
        // Sunk into soaked ground, tyres, drum and tracks rest on a longer stretch and their lugs reach the firmer soil under the
        // slurry: machines of this kind are slow in a bog, but not trapped by any wet field.
        // In loose fill a big tyre sinks until it stands on more of its round: without this it spun on every gentle climb.
        if (!s.steered && !S.tracked && s.radius > 0.f)
        {
            const float loose = Smooth01((0.6f - c.ground.compaction) / 0.4f);
            in.length *= 1.f + Stretch(S) * std::max(Softness(c), loose);
            plough = 1.f - 0.5f * loose;
        }
        else in.length *= 1.f + Stretch(S) * Softness(c);
        in.ground.moisture = std::min(in.ground.moisture, most);
        // The formula counts standing water as wetter ground still.
        if (c.ground.waterDepth > 0.02f) in.ground.moisture = std::max(0.f, in.ground.moisture - 0.3f);
    }
    in.lugFactor = s.lug;
    in.forwardSpeed = c.vf;
    in.lateralSpeed = c.vl;
    float wade = 0.f;
    if (s.knobs > 0.f)
    {
        // In loose sand and mud a soft tyre with tall knobs settles into its own trough and paddles: a longer print, and it rides up on what it throws back.
        if (c.ground.soil == ESoil::Sand || c.ground.soil == ESoil::Mud)
        {
            const float loose = Smooth01((0.9f - c.ground.compaction) / 0.4f);
            in.length *= 1.f + 1.2f * loose;
            plough = 1.f - 0.5f * loose;
        }
        const float wet = c.ground.moisture + (c.ground.waterDepth > 0.02f ? 0.15f : 0.f);
        in.ground.moisture = std::min(wet, 0.3f + (c.ground.soil == ESoil::Sand || c.ground.soil == ESoil::Mud ? 0.05f : 0.3f) * std::max(0.f, wet - 0.3f));
        in.ground.waterDepth = 0.f;
        wade = 450.f * s.width * std::min(c.ground.waterDepth, 1.f) * c.vf * c.vf;
    }
    if (std::fabs(tread) < 0.6f && d * d + c.vl * c.vl < 0.04f)
    {
        // Almost no slip: the shear curve is an elastic brush, which holds a parked machine.
        in.surfaceSpeed = c.vf + 3.f;
        in.lateralSpeed = 0.f;
        TractionOutput o = ComputeTraction(in);
        o.longitudinal *= 1.f + s.knobs;
        c.limit = std::max(0.f, o.longitudinal * s.share);
        c.rolling = o.rolling * s.share;
        const float k = 23.f * c.N, damp = 2.1f * c.N;
        c.f0 = -k * Dot(c.stick, c.f);
        c.c = damp + k * dt;
        c.lateral = Clamp(-k * Dot(c.stick, c.r) - damp * c.vl, -c.limit, c.limit);
        c.slip = 0.f;
        return;
    }
    c.stick = {};
    const float de = std::fabs(d) < 0.03f ? (d < 0.f ? -0.03f : 0.03f) : d;
    in.surfaceSpeed = c.vf + de;
    TractionOutput o = ComputeTraction(in);
    o.longitudinal *= 1.f + s.knobs;
    o.lateral *= 1.f + s.knobs;
    c.f0 = 0.f;
    c.c = o.longitudinal / de * s.share;
    c.lateral = o.lateral * s.share;
    c.limit = 1.3f * std::fabs(o.longitudinal) * s.share + 0.2f * c.N;
    c.rolling = o.rolling * s.share * plough + wade;
    c.slip = std::fabs(o.slip) * Clamp(std::fabs(d) / 0.3f, 0.f, 1.f);
}

// ---- engine and transmission ----

void Machine::Shift(float turbine, float dt)
{
    ShiftTimer = std::max(0.f, ShiftTimer - dt);
    const int top = int(S.gears.size()) - 1;
    if (St.dir <= 0 || ShiftTimer > 0.f) { if (St.dir < 0) St.gear = 0; return; }
    const bool clutch = S.trans == ETrans::Clutch;
    const float up = (clutch ? Lerp(0.55f, 0.95f, std::fabs(Throttle)) : 0.86f) * S.engine.rated;
    const float down = (clutch ? Lerp(0.28f, 0.55f, std::fabs(Throttle)) : 0.70f) * S.engine.rated;
    const int g = St.gear;
    // Wheels racing on ice, in mud or in the air say nothing about the speed: hold the gear that the ground speed calls for.
    float road = 0.f;
    for (const UnitSpec& u : S.units) if (u.driven) { road = std::fabs(Speed) / u.radius * S.gears[size_t(g)]; break; }
    if (!clutch && MaxSlip >= 0.6f) turbine = std::min(turbine, 1.3f * road);
    // A full blade stays in the low gear: shifting up under it lost the way it had, down to a stand and back again.
    const bool pushing = S.type == EVehicle::Dozer && g == 0 && Blade.draft > 0.35f * B[0].mass * kGravity;
    if (g < top && !pushing && turbine > up && MaxSlip < 0.6f && (clutch || road > 0.6f * up)) { ++St.gear; ShiftTimer = clutch ? 0.25f : 0.7f; }
    else if (g > 0 && turbine * S.gears[size_t(g - 1)] / S.gears[size_t(g)] < down) { --St.gear; ShiftTimer = clutch ? 0.2f : 0.4f; }
}

void Machine::Engine(float dt)
{
    const int n = int(S.units.size());
    for (int u = 0; u < n; ++u) UnitTorque[u] = UnitBrake[u] = UnitGov[u] = UnitTarget[u] = 0.f;
    PairDiff = PairForce = ShaftForce = 0.f;

    // Throttle against the motion brakes first, then changes direction.
    const float want = Throttle;
    int dir = want > 0.05f ? 1 : (want < -0.05f ? -1 : 0);
    float brake = In.brake;
    if (dir != 0 && Speed * float(dir) < -0.6f) { brake = std::max(brake, std::fabs(want)); dir = 0; }
    const bool turning = S.tracked && std::fabs(In.steer) > 0.03f;
    if (dir == 0 && brake < S.coastBrake && std::fabs(want) < 0.05f && !turning) brake = S.coastBrake;
    Brake = Approach(Brake, brake, dt * 6.f);
    Hold = dir == 0 && std::fabs(Speed) < 0.5f && !turning;
    if (S.trans == ETrans::None) Hold = false;
    if (dir != St.dir) { St.dir = dir; St.gear = 0; ShiftTimer = 0.f; }

    for (int u = 0; u < n; ++u)
    {
        const UnitSpec& s = S.units[size_t(u)];
        float b = Brake;
        if (Hold) b = std::max(b, 0.7f);
        if (In.handbrake && s.hand) b = 1.f;
        UnitBrake[u] = b * s.brake;
    }

    IdleTimer += dt;
    if (std::fabs(In.throttle) + std::fabs(In.steer) + In.brake > 0.02f || In.toolAction || In.autoGrade) IdleTimer = 0.f;
    for (float h : In.hydraulic) if (std::fabs(h) > 0.02f) IdleTimer = 0.f;
    Running = S.trans != ETrans::None && St.fuel > 0.f && IdleTimer < 20.f; // automatic idle shut-down
    const EngineSpec& e = S.engine;
    const float w = St.engine;
    float mean = 0.f;
    int driven = 0;
    for (int u = 0; u < n; ++u) if (S.units[size_t(u)].driven) { mean += St.omega[u]; ++driven; }
    if (driven) mean /= float(driven);

    // Torque available at this speed, and the governor asking for part of it.
    const float x = Clamp((w - e.idle) / (e.rated - e.idle), 0.f, 0.999f) * 4.f;
    const int k = int(x);
    float full = Lerp(e.curve[k], e.curve[k + 1], x - float(k)) * e.maxTorque;
    if (w > e.rated) full *= Clamp((e.limit - w) / (e.limit - e.rated), 0.f, 1.f);
    float lever = dir != 0 ? std::fabs(want) : 0.f;
    if (turning) lever = std::max(lever, 0.8f * std::fabs(In.steer));
    if (S.trans != ETrans::Clutch)
        for (float h : Hyd) lever = std::max(lever, 0.85f * std::fabs(h));
    if (S.type == EVehicle::Compactor && In.toolAction) lever = std::max(lever, 0.8f);
    float ask;
    if (S.trans == ETrans::Clutch)
        ask = std::max(want > 0.f ? want : 0.f, Clamp((e.idle - w) * 0.02f + 0.1f, 0.f, 0.6f));
    else
        ask = Clamp((Lerp(e.idle, e.rated * 1.04f, lever) - w) * 0.12f, 0.f, 1.f);
    if (!Running) ask = 0.f;
    Fuelling = Approach(Fuelling, ask, dt * (S.trans == ETrans::Clutch ? 20.f : 5.f));
    const float friction = 0.07f * e.maxTorque * (0.4f + 0.6f * w / e.rated);
    float net = Fuelling * full - (w > 1.f ? friction : 0.f);
    if (HydPower > 0.f) net -= std::min(0.8f * e.maxTorque, HydPower / std::max(w, 0.5f * e.idle));
    float inertia = e.inertia;

    if (S.trans == ETrans::Converter)
    {
        // One long reverse gear stalled the engine on every loaded climb backwards: short below walking pace, long above it.
        if (dir >= 0 || Speed > -1.0f) LowReverse = true;
        else if (Speed < -1.6f) LowReverse = false;
        const float ratio = dir < 0 ? (LowReverse && !S.tracked ? std::max(S.reverse, S.gears[0]) : S.reverse) : S.gears[size_t(St.gear)];
        const float turbine = mean * ratio * float(dir);
        if (dir != 0 && Running)
        {
            Shift(turbine, dt);
            const float sr = turbine / std::max(w, 1.f);
            const float cap = e.maxTorque / (S.stall * S.stall);
            float f = 1.f;
            if (sr > 1.f) f = -0.5f * std::min(1.f, (sr - 1.f) * 4.f);
            else if (sr > 0.6f) f = 1.f - (sr - 0.6f) * (sr - 0.6f) / 0.16f;
            const float pump = cap * w * w * f;
            const float gain = sr < 0.85f ? Lerp(2.2f, 1.f, Clamp(sr, 0.f, 0.85f) / 0.85f) : 1.f;
            net -= pump;
            const float shifting = ShiftTimer > 0.35f ? 0.3f : 1.f;
            FinalTorque = pump * gain * ratio * 0.88f * shifting * float(dir);
        }
        else FinalTorque = 0.f;
        for (int u = 0; u < n; ++u) if (S.units[size_t(u)].driven) UnitTorque[u] = FinalTorque / float(driven);
    }
    else if (S.trans == ETrans::Clutch)
    {
        FinalTorque = 0.f;
        if (dir > 0)
        {
            const float ratio = S.gears[size_t(St.gear)];
            const float shaft = mean * ratio;
            Shift(shaft, dt);
            // Clutch: slips up to its capacity, which the rider (or centrifugal unit) feeds in.
            const float engage = Clamp((w - 1.05f * e.idle) / (0.9f * e.idle), 0.f, 1.f);
            const float wheelI = S.units[1].inertia + 0.35f * B[0].mass * 0.115f; // part of the bike mass
            const float sync = (w - shaft) / (dt * (1.f / e.inertia + ratio * ratio / wheelI));
            const float cap = (ShiftTimer > 0.08f ? 0.f : engage) * 1.5f * e.maxTorque;
            const float tc = Clamp(sync, -0.35f * cap, cap);
            net -= tc;
            FinalTorque = tc * ratio * 0.92f;
        }
        else if (dir < 0) FinalTorque = -90.f * Clamp((1.3f + Speed) / 0.6f, 0.f, 1.f); // rider paddles back
        for (int u = 0; u < n; ++u) if (S.units[size_t(u)].driven) UnitTorque[u] = FinalTorque;
    }
    else if (S.trans == ETrans::Hydrostatic && Running)
    {
        // Two travel motors: flow sets the speed, relief pressure and engine power cap the force.
        const float flow = Clamp(w / (0.85f * e.rated), 0.f, 1.f);
        const float drive = brake > 0.f && dir == 0 ? 0.f : (dir != 0 ? want : 0.f);
        const float steer = In.steer * (1.f - 0.45f * std::fabs(drive));
        const float power = std::max(20000.f, 0.8f * e.maxTorque * e.rated * 0.75f - HydPower);
        float used = 0.f;
        for (int u = 0; u < 2; ++u)
        {
            const float side = u ? -1.f : 1.f; // turning right: the left track runs ahead
            const float target = Clamp(drive + side * steer, -1.f, 1.f) * S.maxSpeed * flow;
            TrackTarget[u] = Approach(TrackTarget[u], target, dt * 1.6f);
            if (dir != 0 || turning)
            {
                UnitTarget[u] = TrackTarget[u];
                // In a turn the outer track takes what the inner one gives back.
                UnitGov[u] = std::min(S.driveForce, (turning ? 1.6f : 0.5f) * power / std::max(0.2f, std::fabs(St.omega[u])));
            }
            else TrackTarget[u] = St.omega[u];
            used += std::fabs(UnitTorque[u] * St.omega[u]);
        }
        used = 0.f;
        for (int i = 0; i < int(S.contacts.size()); ++i) used += std::fabs((C[i].f0 + C[i].c * (St.omega[S.contacts[size_t(i)].unit] - C[i].vf)) * C[i].vf);
        net -= std::min(0.8f * e.maxTorque, used / 0.75f / std::max(w, e.idle));
    }
    if (S.tracked && S.trans == ETrans::Converter)
    {
        // Differential steering: a hydraulic motor adds to one track what it takes from the other.
        const float rate = In.steer * 0.85f * Clamp(w / (0.8f * e.rated), 0.f, 1.f);
        TrackTarget[0] = Approach(TrackTarget[0], rate, dt * 1.8f);
        PairDiff = -2.f * TrackTarget[0];
        PairForce = Running || !turning ? S.steerForce : 0.f;
        if (turning) net -= std::min(0.3f * e.maxTorque, 45000.f * std::fabs(TrackTarget[0]) / std::max(w, e.idle));
    }
    else if (!S.tracked && S.steerForce > 0.f)
    {
        // Limited slip; the locks go in when a wheel spins and stay in for a moment.
        LockTimer = MaxSlip > 0.2f && dir != 0 ? 1.5f : std::max(0.f, LockTimer - dt);
        PairForce = S.steerForce * (LockTimer > 0.f ? 1.f : 0.15f);
        ShaftForce = S.shaftLock * (LockTimer > 0.f ? 1.f : 0.15f);
    }

    St.engine = Clamp(w + net / inertia * dt, Running ? 0.6f * e.idle : 0.f, 1.05f * e.limit);
    const float load = full > 1.f ? Fuelling * full / full : 0.f;
    EngineLoad += (load - EngineLoad) * std::min(1.f, dt * 6.f);
    if (Running)
    {
        // 210 g/kWh, plus idling losses. Tanks drain three times faster than real ones for gameplay.
        constexpr float kFuelRate = 3.f;
        const float litres = (Fuelling * full * w * 6.9e-8f + e.maxTorque * 6e-7f) * dt * kFuelRate;
        St.fuel = std::max(0.f, St.fuel - litres / e.tank);
    }
}

// ---- wheel and track speeds ----

void Machine::SolveUnits(float dt)
{
    const int n = int(S.units.size());
    float A[kMaxUnits], Q[kMaxUnits];
    for (int u = 0; u < n; ++u)
    {
        const UnitSpec& s = S.units[size_t(u)];
        A[u] = s.inertia;
        Q[u] = s.inertia * St.omega[u] + dt * UnitTorque[u];
    }
    for (int i = 0; i < int(S.contacts.size()); ++i)
    {
        const Contact& c = C[i];
        if (c.N <= 0.f) continue;
        const int u = S.contacts[size_t(i)].unit;
        const float r = S.units[size_t(u)].radius;
        A[u] += dt * r * r * c.c;
        Q[u] += dt * r * (c.c * c.vf - c.f0);
    }
    constexpr float kGovernor = 4e5f; // N per m/s: hydrostatic motors follow their flow closely
    for (int u = 0; u < n; ++u)
    {
        if (UnitGov[u] <= 0.f) continue;
        const float w = (Q[u] + dt * kGovernor * UnitTarget[u]) / (A[u] + dt * kGovernor);
        const float force = kGovernor * (UnitTarget[u] - w);
        if (std::fabs(force) <= UnitGov[u]) { Q[u] += dt * kGovernor * UnitTarget[u]; A[u] += dt * kGovernor; }
        else Q[u] += dt * (force > 0.f ? UnitGov[u] : -UnitGov[u]);
    }
    // Cross-axle locks and drive shafts between the axles, solved together (a few sweeps with bounded totals).
    if (PairForce > 0.f)
    {
        float pair[kMaxUnits] = {}, shaft[kMaxUnits] = {};
        const int sweeps = ShaftForce > 0.f ? 12 : 1;
        for (int k = 0; k < sweeps; ++k)
            for (int u = 0; u < n; u += 2)
            {
                const auto driven = [&](int i) { return i < n && S.units[size_t(i)].driven; };
                if (driven(u) && driven(u + 1))
                {
                    const float diff = Q[u + 1] / A[u + 1] - Q[u] / A[u];
                    const float t = Clamp(pair[u] + (PairDiff - diff) / (dt * (1.f / A[u] + 1.f / A[u + 1])), -PairForce, PairForce) - pair[u];
                    pair[u] += t;
                    Q[u] -= dt * t;
                    Q[u + 1] += dt * t;
                }
                if (ShaftForce <= 0.f || !driven(u) || !driven(u + 2)) continue;
                // Each end is the mean of its wheels (a drum counts alone).
                const auto end = [&](int i, float& speed, float& give)
                {
                    const bool two = driven(i + 1);
                    speed = two ? 0.5f * (Q[i] / A[i] + Q[i + 1] / A[i + 1]) : Q[i] / A[i];
                    give = two ? 0.25f * (1.f / A[i] + 1.f / A[i + 1]) : 1.f / A[i];
                };
                const auto turn = [&](int i, float torque)
                {
                    if (!driven(i + 1)) { Q[i] += dt * torque; return; }
                    Q[i] += 0.5f * dt * torque;
                    Q[i + 1] += 0.5f * dt * torque;
                };
                float w0, w1, g0, g1;
                end(u, w0, g0);
                end(u + 2, w1, g1);
                const float t = Clamp(shaft[u] + (w0 - w1) / (dt * (g0 + g1)), -ShaftForce, ShaftForce) - shaft[u];
                shaft[u] += t;
                turn(u, -t);
                turn(u + 2, t);
            }
    }
    for (int u = 0; u < n; ++u)
    {
        const UnitSpec& s = S.units[size_t(u)];
        const float old = St.omega[u];
        float w = Approach(Q[u] / A[u], 0.f, dt * UnitBrake[u] / A[u]);
        const float cap = 60.f / s.radius;
        w = Clamp(w, -cap, cap);
        // Spinning a wheel up turns the bike the other way: throttle and brake steer it in the air.
        if (S.type == EVehicle::DirtBike)
            P.AddTorque(Ids[0], B[0].model.rot.Rotate({0.f, 1.f, 0.f}) * (-s.inertia * (w - old) / dt));
        St.omega[u] = w;
        St.angle[u] += w * dt;
        const float turn = s.radius == 1.f ? 1000.f : 200.f * kPi; // keep float precision
        if (std::fabs(St.angle[u]) > turn) St.angle[u] -= std::copysign(turn, St.angle[u]);
    }
}

void Machine::ApplyTraction(float dt)
{
    MaxSlip = 0.f;
    for (int i = 0; i < int(S.contacts.size()); ++i)
    {
        const ContactSpec& s = S.contacts[size_t(i)];
        Contact& c = C[i];
        if (c.N <= 0.f) continue;
        const float tread = St.omega[s.unit] * S.units[size_t(s.unit)].radius;
        float fx = c.f0 + c.c * (tread - c.vf), fy = c.lateral;
        const float total = std::sqrt(fx * fx + fy * fy);
        if (total > c.limit && total > 0.f && (c.f0 != 0.f || c.slip == 0.f))
        {
            const float k = c.limit / total;
            fx *= k;
            fy *= k;
        }
        else fx = Clamp(fx, -c.limit, c.limit);
        if (std::fabs(tread) < 0.6f && c.slip == 0.f)
        {
            // Brush strain, shortened to what the soil holds and refreshed as the wheel rolls.
            c.stick += (c.f * (c.vf - tread) + c.r * c.vl) * dt;
            c.stick *= 1.f - std::min(1.f, std::fabs(tread) * dt / s.length);
            c.stick -= c.n * Dot(c.stick, c.n);
            const float most = c.limit / (23.f * c.N), len = Length(c.stick);
            if (len > most) c.stick *= most / len;
        }
        const float drag = c.vf > 0.f ? -c.rolling : c.rolling;
        Push(s.body, c.n * c.N + c.f * (fx + drag) + c.r * fy, c.p);
        if (!s.gap) MaxSlip = std::max(MaxSlip, c.slip);
    }
    // A driven wheel hanging in the air slips too: hung up on a rock, all of them may race while the machine stands.
    for (size_t u = 0; u < S.units.size(); ++u)
    {
        bool loaded = !S.units[u].driven;
        for (size_t i = 0; i < S.contacts.size() && !loaded; ++i) loaded = S.contacts[i].unit == int(u) && C[i].N > 0.f;
        if (loaded) continue;
        const float tread = std::fabs(St.omega[u] * S.units[u].radius), over = tread - std::fabs(Speed);
        if (over > 0.5f) MaxSlip = std::max(MaxSlip, Clamp(over / tread, 0.f, 1.f));
    }
}

// ---- articulated steering ----

void Machine::Articulate(float)
{
    if (!P.IsJointValid(Hinge)) { MakeHinge(); return; }
    const float angle = P.HingeAngle(Hinge) * S.artSign;
    // Never ask for more than about 0.35 g sideways.
    const float most = std::min(S.artMax, 13.f / std::max(1.f, Speed * Speed));
    const float target = In.steer * most;
    const float flow = Running ? Clamp(St.engine / (0.55f * S.engine.rated), 0.3f, 1.f) : 0.25f; // emergency pump
    const float speed = Clamp((target - angle) * 5.f, -S.artRate * flow, S.artRate * flow);
    P.SetHingeMotor(Hinge, true, speed * S.artSign, S.artTorque);
}

// ---- the soil under the machine ----

void Machine::PressSoil(float dt)
{
    const float v = std::fabs(Speed);
    const uint32_t every = v < 0.03f && MaxSlip < 0.05f ? 16u : (v < 4.f ? 4u : (v < 9.f ? 2u : 1u));
    const bool vibrating = S.type == EVehicle::Compactor && In.toolAction && Running;
    HydPower = vibrating ? S.tool.power : HydPower;
    // Centrifugal force of the eccentric, N: with the weight on the drum about 250 kN, as usual for 12 t. It strikes wherever
    // the drum touches, however little of the weight rests there.
    constexpr float kEccentric = 190000.f;
    constexpr float kBridged = 0.15f; // m between drum and soil across which the shaking still packs
    int touching = 0;
    for (size_t i = 0; i < S.contacts.size(); ++i) touching += S.contacts[i].unit == 2 && C[i].N > 0.f;
    for (int i = 0; i < int(S.contacts.size()); ++i)
    {
        const ContactSpec& s = S.contacts[size_t(i)];
        const Contact& c = C[i];
        const bool drum = S.type == EVehicle::Compactor && s.unit == 2;
        if ((c.N <= 0.f && !(drum && vibrating && touching > 0)) || (Steps + uint32_t(i)) % every != 0) continue;
        const float step = dt * float(every);
        const float area = std::max(s.width, 0.25f) * s.length * s.share * (1.f + Stretch(S) * c.wet);
        if (c.N <= 0.f)
        {
            // The drum bridges a shallow rut here. The soil in it is shaken by its neighbours all the same, about half as hard.
            const Vec3 axle = B[s.body].model.ToWorld(s.pos);
            if (axle.z - s.radius - T.HeightAt(axle.x, axle.y) < kBridged)
                VibrateSoil(T, axle, 0.5f * (s.width + T.CellSize()), 1.f, 0.5f * kEccentric / (area * float(touching)), step);
            continue;
        }
        // A drum bears on its whole width: half a cell more, or soft stripes stay between its contacts.
        const float pressure = c.N / area, wide = Clamp(0.5f * s.width, 0.13f, 0.36f) + (drum ? 0.5f * T.CellSize() : 0.f);
        if (vibrating && drum) VibrateSoil(T, c.p, wide, pressure, pressure + kEccentric / (area * float(touching)), step);
        else T.Compact(c.p, wide, pressure, step);
        const float tread = St.omega[s.unit] * S.units[size_t(s.unit)].radius;
        const float d = tread - c.vf;
        if (d * d + c.vl * c.vl > 0.09f)
            T.Shear(c.p, Clamp(0.5f * s.width, 0.13f, 0.36f), c.f * d - c.r * c.vl, c.N, step);
    }
    if (vibrating)
    {
        VibPhase += dt * 2.f * kPi * 30.f;
        if (VibPhase > 2.f * kPi) VibPhase -= 2.f * kPi;
        Push(1, {0.f, 0.f, 60000.f * std::sin(VibPhase)}, B[1].model.ToWorld({1.5f, 0.f, 0.75f}));
    }
}
} // namespace veh
} // namespace terra
