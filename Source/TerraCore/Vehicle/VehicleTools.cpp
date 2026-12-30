// Hydraulics, blades, buckets, beds, ripper and hammer: everything that cuts and carries soil.
#include "Terrain/ToolSurfaces.h"
#include "Vehicle/VehicleSim.h"

namespace terra
{
namespace veh
{
namespace
{
Transform At(const Vec3& pos, const Quat& rot = Quat())
{
    Transform t;
    t.pos = pos;
    t.rot = rot;
    return t;
}
// How much of a commanded speed is left when `load` works against `available`: a constant-power pump
// gives full flow up to 40 % of the relief pressure, then flow falls as 1/pressure, and the relief
// valve stalls the cylinder over the last tenth.
float Stall(float load, float available)
{
    const float p = std::max(0.f, load / available);
    return std::min(1.f, 0.4f / std::max(p, 0.4f)) * Clamp(10.f * (1.f - p), 0.f, 1.f);
}
} // namespace

// ---- poses, design space of the tool's body ----

Transform Machine::ArmPose() const { return At(S.tool.pivot, PitchUp(St.joint[0])); }
Transform Machine::HousePose() const { return At({}, YawRight(St.joint[3])); }
Transform Machine::BoomPose() const { return Compose(HousePose(), At(S.tool.pivot, PitchUp(St.joint[0]))); }
Transform Machine::StickPose() const { return Compose(BoomPose(), At({S.tool.len1, 0.f, 0.f}, PitchUp(St.joint[1]))); }
Transform Machine::BedPose() const { return At(S.tool.pivot, PitchUp(St.joint[0])); }

Transform Machine::ToolPose() const
{
    if (S.type == EVehicle::Excavator) return Compose(StickPose(), At({S.tool.len2, 0.f, 0.f}, PitchUp(St.joint[2])));
    if (S.type == EVehicle::WheelLoader) return At(ArmPose().ToWorld({S.tool.len1, 0.f, 0.f}), PitchUp(St.joint[1]));
    return At(ArmPose().ToWorld(S.tool.edge), PitchUp(St.joint[0] - St.joint[2]) * RollRight(St.joint[1]));
}

Machine::EdgePose Machine::BladePose() const
{
    const Transform t = ToolPose();
    const float w = 0.5f * S.tool.width;
    return {t.ToWorld({0.f, -w, 0.f}), t.ToWorld({0.f, w, 0.f}), t.rot.Rotate({1.f, 0.f, 0.f})};
}

Machine::EdgePose Machine::BucketPose() const
{
    const Transform t = ToolPose();
    const float w = 0.5f * S.tool.width;
    if (S.type == EVehicle::Excavator)
        return {t.ToWorld({S.tool.len3, -w, 0.f}), t.ToWorld({S.tool.len3, w, 0.f}), t.rot.Rotate({0.f, 0.f, -1.f})};
    return {t.ToWorld(S.tool.edge - Vec3(0.f, w, 0.f)), t.ToWorld(S.tool.edge + Vec3(0.f, w, 0.f)), t.rot.Rotate({1.f, 0.f, 0.f})};
}

// ---- soil load ----

void Machine::Transfer(SoilLoad& from, SoilLoad& to, float volume) const
{
    const float have = from.Total();
    if (have <= 0.f || volume <= 0.f) return;
    const float f = std::min(1.f, volume / have), before = to.Total(), moved = have * f;
    to.moisture = (to.moisture * before + from.moisture * moved) / (before + moved);
    for (int s = 0; s < kSoilCount; ++s)
    {
        const float v = f >= 1.f ? from.volume[s] : from.volume[s] * f;
        to.volume[s] += v;
        from.volume[s] = f >= 1.f ? 0.f : from.volume[s] - v;
    }
}

Machine* Machine::BedUnder(const Vec3& at) const
{
    const std::lock_guard<std::recursive_mutex> hold(FleetLock());
    for (Machine* m : Fleet())
    {
        if (m == this || &m->P != &P || m->S.bed[3] <= m->S.bed[0]) continue;
        const Transform bed = Compose(m->Model(m->S.tool.body), m->BedPose());
        const Vec3 l = bed.ToLocal(at) + m->S.tool.pivot;
        if (l.x < m->S.bed[0] - 0.3f || l.x > m->S.bed[3] + 0.3f || l.y < m->S.bed[1] - 0.2f ||
            l.y > m->S.bed[4] + 0.2f || l.z < m->S.bed[2] - 0.1f) continue;
        return m;
    }
    return nullptr;
}

float Machine::Fill(SoilLoad& from)
{
    if (S.tool.capacity <= 0.f || S.type == EVehicle::Dozer) return 0.f;
    const float take = std::min(from.Total(), S.tool.capacity * 1.05f - St.load.Total());
    if (take <= 0.f) return 0.f;
    Transfer(from, St.load, take);
    return take;
}

void Machine::Pour(float volume, const Vec3& at, const Vec3& rest, float radius, const Vec3& lip, const Vec3& vel)
{
    SoilLoad out;
    Transfer(St.load, out, volume);
    if (out.Total() <= 0.f) return;
    const float share = std::min(out.Total(), GrainRoom(T));
    if (share > 0.f)
    {
        // Seen falling all along the lip; the bed gathers it when it arrives. What finds no room as grains goes the short way.
        SoilLoad seen;
        Transfer(out, seen, share);
        const float width = 2.f * Length(lip);
        const int n = std::max(1, std::min(6, static_cast<int>(width / 0.45f)));
        if (Machine* bed = BedUnder(at)) bed->Catching = 2.5f;
        for (int i = 0; i < n; ++i)
        {
            SoilLoad part;
            Transfer(seen, part, seen.Total() / float(n - i));
            PourSoil(T, at + lip * ((2.f * i + 1.f) / n - 1.f), 0.5f * width / n / 0.7f, vel, part);
        }
    }
    if (out.Total() <= 0.f) return;
    Receive(out, at);
    if (out.Total() > 0.f) T.Deposit(rest, radius, out);
}

bool Machine::Shell(Section& out) const
{
    const auto set = [&](std::initializer_list<P2> pts) { out.n = 0; for (const P2& p : pts) out.p[out.n++] = p; };
    out.width = S.tool.width * 0.96f;
    const float x0 = S.bed[0] - S.tool.pivot.x, x1 = S.bed[3] - S.tool.pivot.x, z0 = S.bed[2] - S.tool.pivot.z, z1 = S.bed[5] - S.tool.pivot.z;
    switch (S.type)
    {
    case EVehicle::WheelLoader: // floor, rolled heel, back, spill guard
        set({{1.25f, -0.25f}, {0.30f, -0.28f}, {0.02f, -0.18f}, {-0.12f, 0.05f}, {-0.14f, 0.32f}, {-0.02f, 0.62f}, {0.12f, 0.80f}});
        return true;
    case EVehicle::Excavator: // teeth, floor, heel, wrapper up to the pins
        set({{1.45f, 0.f}, {1.20f, 0.30f}, {0.92f, 0.50f}, {0.58f, 0.57f}, {0.25f, 0.50f}, {0.03f, 0.28f}, {-0.02f, -0.12f}});
        return true;
    case EVehicle::ArticulatedTruck: // open tail with a rising chute
        set({{x0, z0 + 0.45f}, {x0 + 0.9f, z0}, {x1 - 0.35f, z0}, {x1, z0 + 0.4f}, {x1, z1 + 0.2f}});
        return true;
    case EVehicle::Trailer: // tailgate opens as the bed rises
        set({{x0, St.joint[0] > 0.05f ? z0 + 0.02f : z1}, {x0 + 0.01f, z0}, {x1, z0}, {x1, z1}});
        return true;
    default: return false;
    }
}

P2 Machine::ShellUp() const
{
    const Transform part = S.bed[3] > S.bed[0] ? BedPose() : ToolPose();
    const Vec3 up = part.rot.Unrotate(B[S.tool.body].model.rot.Unrotate({0.f, 0.f, 1.f}));
    return {up.x, up.z};
}

float Machine::Room(bool supported) const
{
    Section s;
    if (!Shell(s)) return 0.f;
    const LoadSoil soil = DescribeLoad(St.load);
    const P2 up = ShellUp();
    const float held = HoldVolume(s, up, soil.hold, supported ? 1.3f : soil.hold, Buried);
    // Leaning sideways the soil runs over the side plates.
    const float side = std::sqrt(std::max(0.f, 1.f - up.x * up.x - up.z * up.z));
    return std::min(held, 1.15f * S.tool.capacity) * Clamp(1.f - (side - 0.2f) / 0.6f, 0.f, 1.f);
}

// What rests above the lip line runs out over the lip: a stream whose speed grows with its depth,
// slower for sticky soil, part of which clings to the steel until the bucket is shaken.
void Machine::Spill(float dt)
{
    // The surface turns with the tool and slips back once it is steeper than the soil can stand.
    const P2 up = ShellUp();
    const float tilt = std::atan2(up.x, up.z);
    float turn = tilt - LastTilt;
    if (turn > kPi) turn -= 2.f * kPi;
    if (turn < -kPi) turn += 2.f * kPi;
    LastTilt = tilt;
    const float have = St.load.Total();
    if (have <= 0.f) { St.slope = 0.f; DumpDebt = 0.f; return; }
    const LoadSoil soil = DescribeLoad(St.load);
    const float lipSide = S.bed[3] > S.bed[0] ? -1.f : 1.f; // which way the lip lies along part X
    const bool digging = Blade.inSoil && S.bed[3] <= S.bed[0] && Blade.soil.cutDepth + Blade.soil.surcharge > 0.12f;
    St.slope += Clamp(turn, -0.2f, 0.2f) * -lipSide;
    if (digging) St.slope += (soil.hold - St.slope) * std::min(1.f, dt * 2.f); // soil comes in over the lip and runs to the back
    St.slope = Clamp(St.slope, -soil.hold, soil.hold);

    const float room = Room(digging);
    const float over = have - room;
    // Shaking: every jolt of the curl frees part of what sticks, but a smeared crust stays until it is scraped off.
    const float curl = Jv[S.type == EVehicle::Excavator ? 2 : (S.type == EVehicle::WheelLoader ? 1 : 0)];
    const float jerk = std::fabs(curl - LastJv);
    LastJv = curl;
    Shake = Clamp(Shake * (1.f - 0.02f * dt) + 0.35f * jerk, 0.f, 1.f);
    if (over <= 0.f) { if (over < -0.2f * S.tool.capacity) Shake = std::max(0.f, Shake - dt * 0.3f); return; }
    const float stuck = have < 0.015f * S.tool.capacity ? 0.f : std::min(have, 0.35f * soil.stick * S.tool.capacity * (1.f - 0.7f * Shake));
    const float loose = std::min(over, have - stuck);
    if (loose <= 1e-5f) return;
    const float width = S.tool.width, depth = std::sqrt(loose / width);
    const float rate = 0.62f * width * std::sqrt(kGravity) * depth * std::sqrt(depth) * soil.flow;
    DumpDebt = std::min(loose, DumpDebt + std::max(rate, 0.06f * S.tool.capacity * soil.flow) * dt);
}

LoadProfile Machine::Profile() const
{
    LoadProfile r;
    Section s;
    const float have = St.load.Total();
    const bool bed = S.bed[3] > S.bed[0];
    if (have <= (bed ? 0.002f : 0.004f * S.tool.capacity) || !Shell(s)) return r;
    r.part = bed ? EPart::Bed : EPart::Bucket;
    r.width = s.width;
    P2 up = ShellUp();
    float slope = St.slope;
    if (const float loose = Smooth01((have / S.tool.capacity - 0.08f) / 0.10f); !bed && loose < 1.f)
    {
        // A remnant sticks to the bottom of the bucket and turns with it. Levelled like a full load it slid to and fro with every tilt.
        const P2 lip = s.p[0], back = s.p[s.n - 1];
        const float dx = back.x - lip.x, dz = back.z - lip.z, len = std::max(0.01f, std::sqrt(dx * dx + dz * dz));
        P2 mouth{-dz / len, dx / len}, mid;
        for (int i = 0; i < s.n; ++i) { mid.x += s.p[i].x / s.n; mid.z += s.p[i].z / s.n; }
        if (mouth.x * (mid.x - lip.x) + mouth.z * (mid.z - lip.z) > 0.f) mouth = {-mouth.x, -mouth.z};
        const float from = std::atan2(mouth.x, mouth.z), turn = std::remainder(std::atan2(up.x, up.z) - from, 2.f * kPi);
        const float at = from + loose * turn;
        up = {std::sin(at), std::cos(at)};
        slope *= loose;
    }
    r.up = {up.x, 0.f, up.z};
    const LoadSoil soil = DescribeLoad(St.load);
    // A thin crust when only sticking soil is left in a dumped bucket.
    Outline o = FillRegion(s, up, soil.hold, slope, have / s.width);
    if (o.n < 3) o = FillRegion(s, {-0.2f, 1.f}, soil.hold, 0.f, have / s.width);
    for (int i = 0; i < o.n && i < 40; ++i) { r.x[i] = o.p[i].x; r.z[i] = o.p[i].z; ++r.count; }
    return r;
}

// ---- hydraulics ----

float Machine::Flow(float)
{
    // One pump group feeds all functions: it serves about one and a half at full speed. An excavator joins both
    // pumps for boom or stick, so those slow each other down; bucket and swing take little more than one pump.
    const bool digger = S.type == EVehicle::Excavator;
    float demand = 0.f;
    for (int i = 0; i < 4; ++i) demand += std::fabs(Hyd[i]) * (digger && i > 1 ? 0.6f : 1.f);
    const float supply = Running ? (digger ? 1.15f : 1.5f) * Clamp(St.engine / (0.9f * S.engine.rated), 0.f, 1.f) : 0.f;
    return demand > 1e-3f ? std::min(1.f, supply / demand) : std::min(1.f, supply);
}

bool Machine::MoveJoint(int i, float speed, float dt)
{
    Jv[i] = speed;
    if (speed == 0.f) return false;
    const float old = St.joint[i];
    St.joint[i] = Clamp(old + speed * dt, S.tool.lo[i], S.tool.hi[i]);
    if (St.joint[i] == old) { Jv[i] = 0.f; return false; }
    ShapesDirty = true;
    return true;
}

// ---- one cutting edge against the soil ----

void Machine::Cut(Edge& e, int body, const EdgePose& pose, float room, float dt)
{
    const Transform& m = B[body].model;
    const Vec3 a = m.ToWorld(pose.a), b = m.ToWorld(pose.b), mid = (a + b) * 0.5f;
    e.force = {};
    if (!e.valid || LengthSq(mid - (e.a + e.b) * 0.5f) > 1.f) { e.a = a; e.b = b; e.valid = true; e.strain = 0.f; }
    const auto clear = [&](const Vec3& p) { return p.z - T.HeightAt(p.x, p.y); };
    if (std::min(clear(mid), std::min(clear(a), clear(b))) > 0.12f)
    {
        e.a = a;
        e.b = b;
        e.strain = e.draft = e.up = e.sunk = 0.f;
        e.inSoil = false;
        e.soil = EdgeResult();
        return;
    }
    EdgeStroke st;
    st.prevA = e.a;
    st.prevB = e.b;
    st.currA = a;
    st.currB = b;
    st.facing = m.rot.Rotate(pose.facing);
    st.faceHeight = S.tool.faceHeight;
    // Drawn backwards a blade has no cutting angle: its curved back rides on the ground and only smooths what is loose on top.
    float ridden = 0.f; // m of ground under the edge that it does not cut
    if (S.type == EVehicle::Dozer && Dot(mid - (e.a + e.b) * 0.5f, Vec3(st.facing.x, st.facing.y, 0.f)) < -1e-5f)
    {
        constexpr float kSmooths = 0.03f;
        ridden = std::max(0.f, -clear(mid) - kSmooths);
        st.prevA.z += ridden; st.prevB.z += ridden; st.currA.z += ridden; st.currB.z += ridden;
    }
    // Zero means a blade, which only pushes. A bucket stays a bucket when it is full.
    st.capacity = S.type == EVehicle::Dozer ? 0.f : std::max(room, 1e-5f);
    const float before = room > 0.f ? St.load.Total() : 0.f;
    e.soil = T.CutEdge(st);
    if (room > 0.f)
    {
        const float got = e.soil.picked.Total();
        if (got > 0.f)
        {
            St.load.moisture = (St.load.moisture * before + e.soil.picked.moisture * got) / (before + got);
            for (int s = 0; s < kSoilCount; ++s) St.load.volume[s] += e.soil.picked.volume[s];
        }
    }
    const Vec3 v = (mid - (e.a + e.b) * 0.5f) / dt;
    e.a = a;
    e.b = b;
    e.inSoil = e.soil.cutDepth > 0.004f || ridden > 0.f || e.soil.surcharge > 0.02f || e.soil.blockedByRock;
    if (!e.inSoil) { e.strain = e.draft = e.up = e.sunk = 0.f; return; }

    // Draft works against the horizontal motion of the edge.
    Vec3 dir(st.facing.x, st.facing.y, 0.f);
    dir = Normalize(LengthSq(dir) > 0.01f ? dir : Vec3(v.x, v.y, 0.f), {1.f, 0.f, 0.f});
    float along = Dot(v, dir);
    if (e.strain < 0.f || (e.strain == 0.f && along < 0.f)) { dir = -dir; along = -along; e.strain = -e.strain; }
    const bool flipped = Dot(dir, st.facing) < 0.f;
    const float width = S.tool.width;
    float most = ComputeCuttingForce(e.soil, width, S.tool.rake, std::max(0.f, along));
    // Packed ground is stronger than the undisturbed soil (0.5) the force model assumes, tilled ground weaker.
    const Vec3 ahead = mid + dir * 0.3f;
    const float comp = T.Sample(ahead.x, ahead.y).compaction;
    const SoilGlobals& rules = GetSoilModel().globals;
    most *= Clamp(1.f + rules.toolDense * (comp - 0.5f), rules.toolLoosest, rules.toolDensest);
    if (S.tool.capacity > 0.f && S.type != EVehicle::Dozer)
        most *= 1.f + 1.2f * Clamp(St.load.Total() / S.tool.capacity, 0.f, 1.f); // soil sliding up the filled bucket
    if (S.type == EVehicle::Dozer && !flipped)
    {
        // Fresh soil keeps climbing the mouldboard under the weight of the heap and rolls forward inside it:
        // friction on the steel and in the shear zone, on top of the heap sliding over the ground.
        const SoilProps h = GetSoilProps(e.soil.soil, e.soil.moisture);
        const float q = e.soil.surcharge, heap = 0.5f * q * q / std::tan(std::max(0.3f, h.reposeAngle)) * width * h.density / std::max(1.f, h.swell) * kGravity;
        const float cosd = std::cos(0.66f * h.frictionAngle);
        most += Clamp(e.soil.cutDepth / 0.1f, 0.f, 1.f) * (heap * cosd * cosd * std::tan(0.66f * h.frictionAngle) + h.cohesion * width * q);
    }
    if (S.type == EVehicle::Dozer && !flipped) most *= 0.75f; // easier than the real soil: at full resistance pushing felt weak to play
    if (flipped)
    {
        // The back rubs on the ground that carries it, and ploughs the more the deeper it is pressed in.
        most = S.type == EVehicle::Dozer ? most + 0.45f * e.up + width * ridden * 0.5f * EvaluateSoil(e.soil.soil, e.soil.moisture, comp).Bearing(ridden) : 0.4f * most;
    }
    e.draft += (Clamp(most, 0.f, 2.0e6f) - e.draft) * 0.25f; // the terrain is a grid: smooth its steps

    // Soil resists like a spring that yields at the draft force: the machine really stops when it
    // cannot push harder. Stiffness from the mass felt at the edge keeps the step stable.
    const BodySpec& bs = S.body[body];
    const float inertia = B[body].mass / 12.f * (bs.size.x * bs.size.x + bs.size.z * bs.size.z);
    const auto felt = [&](const Vec3& d) { return 1.f / (1.f / B[body].mass + LengthSq(Cross(mid - B[body].com, d)) / inertia); };
    const float mh = felt(dir), k = 400.f * mh;
    e.strain = Clamp(e.strain + along * dt, 0.f, e.draft / k);
    e.strain *= 1.f - std::min(1.f, std::max(0.f, v.z) * dt / 0.12f); // lifting out breaks the wedge free
    const float push = Clamp(k * e.strain + 25.f * mh * along, 0.f, e.draft);
    e.force = dir * -push;
    if (flipped) e.strain = -e.strain; // remembers which way the soil was loaded

    // Pressing the edge into the ground: bearing resistance, far less while it is slicing forward.
    const float d = e.soil.cutDepth + ridden, crush = GetSoilModel().material[static_cast<int>(ESoil::Bedrock)].crushStrength;
    float bearing = width * (0.05f + 0.25f * d) * EvaluateSoil(e.soil.soil, e.soil.moisture, comp).Bearing(d);
    if (ridden > 0.f) bearing += width * std::min(0.6f, 2.f * d) * EvaluateSoil(e.soil.soil, e.soil.moisture, comp).Bearing(d); // on its wide back
    else bearing /= 1.f + 3.f * std::fabs(along);
    if (S.type == EVehicle::Dozer)
    {
        // Nose down, the wide face of the blade lies on the soil and carries: only the edge can sink in like a knife.
        const float sink = -B[0].model.rot.Rotate({1.f, 0.f, 0.f}).z, slope = sink / std::sqrt(std::max(0.05f, 1.f - sink * sink));
        if (slope > 0.2f) bearing += width * std::min(d * (slope - 0.2f), 1.f) * EvaluateSoil(e.soil.soil, e.soil.moisture, comp).Bearing(0.5f * d);
    }
    float deep = d;
    if (e.soil.blockedByRock) { bearing = crush; deep = std::max(d, 0.01f); }
    const float mv = felt({0.f, 0.f, 1.f});
    if (e.soil.blockedByRock && v.z > -0.05f) e.sunk = std::max(e.sunk, deep); // rock carries the edge
    e.sunk = Clamp(e.sunk - v.z * dt, 0.f, std::min(deep, bearing / (400.f * mv))); // yields, does not spring back
    e.up += (Clamp(400.f * mv * e.sunk - 25.f * mv * v.z, 0.f, bearing) - e.up) * 0.3f;
    e.force.z += e.up;
    Push(body, e.force, mid);
}

// ---- dozer ----

void Machine::Dozer(float dt)
{
    const float flow = Flow(dt);
    const ToolSpec& t = S.tool;
    const float arm = t.edge.x;
    float lift = Hyd[0] * t.rate[0], tilt = Hyd[1] * t.rate[1];
    const EdgePose now = BladePose();
    const Transform& m = B[0].model;
    const Vec3 a = m.ToWorld(now.a), b = m.ToWorld(now.b), mid = (a + b) * 0.5f;
    if (In.autoGrade)
    {
        // Follow the plane: cancel the chassis motion at the blade and close the height error.
        const Vec3 n = Normalize(In.gradeNormal);
        const float error = Dot(In.gradePoint - mid, n) / n.z;
        const Vec3 v = VelAt(0, mid);
        const float plane = -(n.x * v.x + n.y * v.y) / n.z;
        lift = Clamp((7.f * error + plane - v.z) / arm, -2.f * t.rate[0], 2.f * t.rate[0]);
        // Auto-carry: give way before digging in, and when the load has brought the machine to a stand. In a high gear the
        // converter stalls before the tracks can slip.
        const bool held = std::fabs(Speed) < 0.3f && In.throttle > 0.3f && Blade.draft > 0.3f * B[0].mass * kGravity;
        if ((MaxSlip > 0.5f || held) && lift < 0.12f && error < 0.05f)
        {
            // At most half a metre above the ground it stands on, carried forward along the plane: higher, it leaves a ramp
            // behind the blade, climbs it and tips over.
            const Vec3 back = m.ToWorld({-1.f, 0.f, 0.f});
            const float rise = -(n.x * (mid.x - back.x) + n.y * (mid.y - back.y)) / n.z;
            lift = mid.z < T.HeightAt(back.x, back.y) + rise + 0.5f ? 0.12f : 0.f;
        }
        tilt = Clamp(4.f * Dot(Normalize(b - a), n), -1.f, 1.f) * 1.5f * t.rate[1];
    }
    else if (const float nose = std::asin(Clamp(-B[0].model.rot.Rotate({1.f, 0.f, 0.f}).z, -1.f, 1.f)); nose > 0.21f && Blade.soil.cutDepth > 0.10f)
    {
        // Held down, the blade digs a pit that the machine falls into head first. Nose down in a cut it goes no deeper, and
        // he lets it out when the cut is deep or the tail is light. Steeper than 25 degrees lifting only drives the blade
        // forward into the soil and turns the machine over it: it waits until the tail is down again, or until he backs out.
        lift = std::max(lift, Blade.soil.cutDepth > 0.30f || TailUp() ? 0.35f : 0.f);
        if (TailUp()) lift *= Clamp((0.45f - nose) / 0.10f, 0.f, 1.f);
    }
    // Over a crest he carries the blade level with the tracks, however long the lever is held down.
    if (!In.autoGrade && CrestTimer > 0.f && Blade.soil.cutDepth < 0.02f && St.joint[0] < 0.05f) lift = std::max(lift, St.joint[0] < 0.f ? 0.16f : 0.f);
    // The lever at rest: when the load brings the machine to a stand or the tracks begin to spin, he lets the blade up
    // until it moves again, at most nearly level with the tracks: there it pushes its heap with hardly any digging. With the lever held down it digs in for as long as he wants.
    const bool level = m.rot.Rotate({1.f, 0.f, 0.f}).z > -0.21f && !TailUp(); // head down in a pit, lifting would turn it over its blade
    if (level && !In.autoGrade && std::fabs(In.hydraulic[0]) < 0.05f && In.throttle > 0.3f && (mid.z < T.HeightAt(m.pos.x, m.pos.y) + (std::fabs(Speed) < 0.2f ? 0.15f : -0.04f) || Blade.soil.cutDepth > 0.25f) && !Blade.soil.blockedByRock &&
        Blade.draft > 0.15f * B[0].mass * kGravity && (MaxSlip > 0.3f || std::fabs(Speed) < 0.65f)) lift = std::max(lift, (std::fabs(Speed) < 0.45f ? 0.16f : 0.08f) + 0.5f * Clamp(Blade.soil.cutDepth - 0.25f, 0.f, 0.4f));
    // Lever at rest in the soil: the blade keeps its height instead of nodding with the machine, which would climb over its own heap.
    const Vec3 nose = m.rot.Rotate({1.f, 0.f, 0.f});
    const bool hold = !In.autoGrade && std::fabs(In.hydraulic[0]) < 0.05f && In.throttle > 0.3f && CrestTimer <= 0.f && std::fabs(nose.z) < 0.35f && (Blade.soil.cutDepth > 0.01f || Blade.soil.surcharge > 0.10f);
    if (hold)
    {
        if (!Holding) HoldSlope = nose.z;
        // Follows the lie of the land, not every bump; but at the foot of a hill, before the cut gets deep, it goes up with the machine.
        HoldSlope += (nose.z - HoldSlope) * std::min(1.f, dt * (0.2f + (nose.z > HoldSlope ? 4.f : 0.f) * Smooth01((Blade.soil.cutDepth - 0.12f) / 0.15f)));
        const Vec3 v = VelAt(0, mid);
        const float flat = std::max(0.1f, std::sqrt(nose.x * nose.x + nose.y * nose.y)), way = (v.x * nose.x + v.y * nose.y) / flat;
        // Running down into a hollow it must not go on straight down into the far side: in a cut it only gives way upwards.
        const float down = Blade.soil.cutDepth > 0.15f || nose.z < -0.12f ? 0.f : -1.5f * t.rate[0];
        lift += Clamp((HoldSlope / flat * way - v.z) / arm, down, 1.5f * t.rate[0]);
    }
    Holding = hold;
    lift *= lift > 0.f ? std::max(0.15f, Clamp(1.f - 0.35f * Blade.draft / t.torque[0], 0.f, 1.f)) : Stall(Blade.up, t.downForce);
    if (Blade.soil.blockedByRock && Blade.soil.cutDepth > 0.03f && lift <= 0.f) lift = 0.05f; // rides up on rock
    const float share = In.autoGrade ? (Running ? 1.f : 0.f) : flow;
    MoveJoint(0, lift * share, dt);
    MoveJoint(1, tilt * share * Stall(0.3f * Blade.draft, t.torque[1]), dt);
    MoveJoint(2, Hyd[2] * t.rate[2] * flow * Stall(0.3f * Blade.draft, t.torque[2]), dt);
    MoveJoint(3, Hyd[3] * t.rate[3] * flow * (Hyd[3] > 0.f ? Stall(Ripper.up, t.torque[3]) : 1.f), dt);
    TouchSoil();
    Cut(Blade, 0, BladePose(), 0.f, dt);

    // Ripper: one shank, tears hard layers a blade cannot cut and loosens packed ground.
    const Vec3 tip = m.ToWorld({-2.6f, 0.f, -St.joint[3]});
    const float depth = T.HeightAt(tip.x, tip.y) - tip.z;
    Ripper.force = {};
    Ripper.up = 0.f;
    if (depth > 0.02f)
    {
        const TerrainSample g = T.Sample(tip.x, tip.y);
        EdgeResult r;
        r.cutDepth = depth;
        r.soil = T.SoilAtDepth(tip.x, tip.y, depth);
        r.moisture = g.moisture;
        const SoilGlobals& rules = GetSoilModel().globals;
        const SoilResponse s = EvaluateSoil(r.soil, g.moisture, 0.f); // cracked by the shank as it goes
        const bool hard = GetSoilModel().material[int(r.soil)].hardness >= rules.rockHardness;
        const Vec3 f = Normalize(Vec3(m.rot.Rotate({1.f, 0.f, 0.f}).x, m.rot.Rotate({1.f, 0.f, 0.f}).y, 0.f), {1.f, 0.f, 0.f});
        const float v = Dot(VelAt(0, tip), f);
        const float draft = hard ? 200000.f : std::min(200000.f, ComputeCuttingForce(r, 0.12f, 0.8f, std::fabs(v)));
        const float k = 400.f * B[0].mass;
        Ripper.strain = Clamp(Ripper.strain + v * dt, -draft / k, draft / k);
        const float push = Clamp(k * Ripper.strain + 25.f * B[0].mass * v, -draft, draft);
        Ripper.force = f * -push;
        Ripper.up = std::min(hard ? 160000.f : 0.02f * s.Bearing(depth), 400.f * 4000.f * depth);
        Push(0, Ripper.force + Vec3(0.f, 0.f, 0.5f * Ripper.up), tip);
        if (std::fabs(v) > 0.05f && Steps % 4 == 0)
        {
            // Concentrated tension breaks rock with far less energy than hammering.
            if (hard) T.Fracture(tip, 0.4f, std::fabs(push * v) * dt * 4.f * 12.f);
            else T.Shear(tip, 0.3f, f * (v * 2.f), 40000.f, dt * 4.f);
        }
    }
    else Ripper.strain = 0.f;
}

// ---- wheel loader ----

// Driver's lever against the ground. Full down force lifts the front wheels, so it takes a second push of the lever.
float Machine::ArmSpeed(float wanted, float dt)
{
    const float carried = std::max(0.f, Blade.force.z + BackForce.z), lever = In.hydraulic[0];
    ArmContact = carried > 1500.f ? 0.25f : std::max(0.f, ArmContact - dt);
    const bool contact = ArmContact > 0.f;
    if (lever > 0.05f) Arms = EArms::Held;
    else if (lever < -0.08f)
    {
        if (Arms == EArms::Held) Arms = EArms::Lowering;
        else if (Arms == EArms::Floating) Arms = contact ? EArms::Pushing : EArms::Lowering;
    }
    else if (lever > -0.04f && (Arms == EArms::Lowering || Arms == EArms::Pushing)) Arms = contact ? EArms::Floating : EArms::Held;
    // Driving with the lever at rest and the bucket dragging: it would lift the front wheels off their grip, so the arms give way.
    if (Arms == EArms::Held && std::fabs(lever) < 0.05f && Speed > 0.1f && carried > 0.08f * (B[0].mass + B[1].mass) * kGravity) return 0.10f;
    if (Arms == EArms::Held || Arms == EArms::Pushing) return wanted;

    // Share of the front axle the ground may take over through the bucket; it stands about 1.6 times as far out.
    const float rest = 9000.f + 0.13f * LoadMass * kGravity;
    const float down = Arms == EArms::Floating ? -0.35f : (contact ? std::max(-0.12f, std::min(wanted, 0.f)) : std::min(wanted, 0.f));
    if (carried < 0.3f * rest) return down;
    return Clamp((carried - rest) * 2e-6f, down, 0.35f);
}

void Machine::LoaderTool(float dt)
{
    const float flow = Flow(dt);
    const ToolSpec& t = S.tool;
    const Transform& m = B[1].model;
    const EdgePose e = BucketPose();
    const Vec3 tip = m.ToWorld((e.a + e.b) * 0.5f);
    const Vec3 upAxis = m.rot.Rotate({0.f, -1.f, 0.f}); // positive joint speeds turn about this
    const Vec3 weight(0.f, 0.f, -LoadMass * kGravity);
    const auto against = [&](const Vec3& pivot, float dir)
    {
        const Vec3 p = m.ToWorld(pivot);
        const float moment = Dot(Cross(tip - p, Blade.force) + Cross((tip - p) * 0.75f, weight) + BackTorque(p), upAxis);
        return std::max(0.f, -moment * dir);
    };
    const Vec3 pin = ToolPose().pos;
    // Cylinder force times its lever arm on the linkage.
    const float arm = Hyd[0] * t.rate[0] * flow * Stall(against(t.pivot, Hyd[0] > 0.f ? 1.f : -1.f), t.torque[0] * 2.2f);
    const float curl = Hyd[1] * t.rate[1] * flow * Stall(against(pin, Hyd[1] > 0.f ? 1.f : -1.f), t.torque[1] * 1.3f);
    MoveJoint(0, ArmSpeed(arm, dt), dt);
    MoveJoint(1, curl, dt);

    TouchSoil();
    Cut(Blade, 1, BucketPose(), std::max(0.f, Room(true) - St.load.Total()), dt);
    PressBack(dt);
    Spill(dt);
}

// ---- excavator ----

void Machine::ExcavatorTool(float dt)
{
    const float flow = Flow(dt);
    const ToolSpec& t = S.tool;
    const Transform& m = B[0].model;
    const Transform house = HousePose(), boom = BoomPose(), stick = StickPose(), bucket = ToolPose();
    const Vec3 upAxis = m.rot.Rotate(house.rot.Rotate({0.f, -1.f, 0.f})), swingAxis = m.rot.Rotate({0.f, 0.f, 1.f});
    const Vec3 tip = m.ToWorld(bucket.ToWorld({t.len3, 0.f, 0.f}));
    const Vec3 heart = m.ToWorld(bucket.ToWorld({0.7f, 0.f, 0.f}));
    const Vec3 weight(0.f, 0.f, -LoadMass * kGravity);
    const auto against = [&](const Vec3& pivot, const Vec3& axis, float dir)
    {
        const Vec3 p = m.ToWorld(pivot);
        return std::max(0.f, -Dot(Cross(tip - p, Blade.force) + Cross(heart - p, weight) + BackTorque(p), axis) * dir);
    };
    // The cylinders also carry the steel beyond their pivot.
    const Vec3 boomC = m.ToWorld(boom.ToWorld({2.7f, 0.f, 0.4f})), stickC = m.ToWorld(stick.ToWorld({1.1f, 0.f, 0.1f})), bucketC = m.ToWorld(bucket.ToWorld({0.6f, 0.f, -0.2f}));
    const auto steel = [&](int i, const Vec3& pivot, float dir)
    {
        const Vec3 p = m.ToWorld(pivot), g(0.f, 0.f, -kGravity);
        Vec3 sum = Cross(bucketC - p, g * 950.f);
        if (i < 2) sum += Cross(stickC - p, g * 1000.f);
        if (i < 1) sum += Cross(boomC - p, g * 1900.f);
        return -Dot(sum, upAxis) * dir;
    };
    // Levers: boom up, stick in, bucket curl, swing right are positive.
    const float cmd[3] = {Hyd[0], -Hyd[1], -Hyd[2]};
    const Vec3 pivots[3] = {boom.pos, stick.pos, bucket.pos};
    float worst = 0.f;
    for (int i = 0; i < 3; ++i)
    {
        float speed = 0.f;
        if (cmd[i] != 0.f)
        {
            const float dir = cmd[i] > 0.f ? 1.f : -1.f, load = std::max(0.f, against(pivots[i], upAxis, dir) + steel(i, pivots[i], dir));
            worst = std::max(worst, load / t.torque[i] * std::min(1.f, 4.f * std::fabs(cmd[i])));
            speed = cmd[i] * t.rate[i] * flow * Stall(load, t.torque[i]);
            // Curled or pulled in close to the tracks, the back of the bucket would lever the machine up on end: he eases off
            // while it carries more than the front can spare. Pressing down with the boom still lifts it, for those who want that.
            if (i > 0 && BackForce.z > 0.f && Dot(BackTorque(m.ToWorld(pivots[i])), upAxis) * dir < 0.f)
                speed *= Clamp((0.30f - BackForce.z / (B[0].mass * kGravity)) / 0.12f, 0.f, 1.f);
        }
        // Heavy booms do not jump: limit the acceleration.
        MoveJoint(i, Approach(Jv[i], speed, dt * 5.f * t.rate[i]), dt);
    }
    const float side = against({}, swingAxis, Hyd[3] > 0.f ? 1.f : -1.f);
    // Swing: motor torque against the inertia of house, arm and load about the ring; braking has crossover valves at twice that.
    const auto turning = [&](const Vec3& c, float mass) { const Vec3 l = m.ToLocal(c); return mass * (l.x * l.x + l.y * l.y); };
    const float inertia = 45000.f + turning(boomC, 1900.f) + turning(stickC, 1000.f) + turning(bucketC, 950.f) + turning(heart, LoadMass);
    const float want = Hyd[3] * t.rate[3] * flow * Stall(side, t.torque[3]);
    const bool braking = want * Jv[3] <= 0.f || std::fabs(want) < std::fabs(Jv[3]);
    MoveJoint(3, Approach(Jv[3], want, dt * (braking ? 2.f : 1.f) * t.torque[3] / inertia), dt);
    if (std::fabs(St.joint[3]) > kPi) St.joint[3] -= std::copysign(2.f * kPi, St.joint[3]);
    HydPressure += (std::min(1.f, worst) - HydPressure) * std::min(1.f, dt * 8.f);

    TouchSoil();
    Cut(Blade, 0, BucketPose(), std::max(0.f, Room(true) - St.load.Total()), dt);
    PressBack(dt);
    Spill(dt);
    if (In.toolAction && Running) Hammer(tip, m.rot.Rotate(bucket.rot.Rotate({1.f, 0.f, 0.f})), dt);
    else HammerWork = 0.f;
}

// Hydraulic hammer at the bucket tip. 300 kW is about ten times a real one, for playable times.
void Machine::Hammer(const Vec3& tip, const Vec3& dir, float dt)
{
    constexpr float kPower = 300000.f;
    HydPower += 30000.f;
    if (Steps % 12 != 0) return; // ten blows per second
    const float blow = kPower * dt * 12.f;
    const BodyHit hit = P.Raycast(tip - dir * 0.4f, dir, 0.8f, Ids[0]);
    if (hit.hit && hit.body != 0)
    {
        const BodyState s = P.GetState(hit.body);
        if (s.userTag != TagRock) return;
        if (HammerTarget != hit.body) { HammerTarget = hit.body; HammerWork = 0.f; }
        HammerWork += blow;
        const ESoil pieces = GetSoilModel().material[static_cast<int>(ESoil::Bedrock)].breaksInto;
        const SoilProps loose = GetSoilProps(pieces, 0.f);
        const SoilProps rock = GetSoilProps(ESoil::Bedrock, 0.f);
        if (HammerWork > 8.0e6f * s.mass / rock.density)
        {
            SoilLoad rubble;
            rubble.volume[static_cast<int>(pieces)] = s.mass / loose.density * loose.swell;
            P.DestroyBody(hit.body);
            T.Deposit(s.transform.pos, 0.8f * std::cbrt(rubble.Total()) + 0.3f, rubble);
            HammerTarget = 0;
            HammerWork = 0.f;
        }
        else P.AddForce(hit.body, dir * 60000.f, hit.point);
        return;
    }
    if (tip.z < T.HeightAt(tip.x, tip.y) + 0.15f) T.Fracture(tip, 0.4f, blow);
}

// ---- truck and trailer bed ----

Vec3 Machine::TailLip() const
{
    Section s;
    Shell(s);
    return Compose(B[S.tool.body].model, BedPose()).ToWorld({s.p[0].x, 0.f, s.p[0].z});
}

void Machine::Bed(float dt)
{
    const ToolSpec& t = S.tool;
    const float flow = S.type == EVehicle::Trailer ? 1.f : Flow(dt);
    const Transform& m = B[t.body].model;
    const float centre = 0.5f * (S.bed[0] + S.bed[3]) - t.pivot.x;
    const float moment = LoadMass * kGravity * centre * std::cos(St.joint[0]);
    float speed = Hyd[0] * t.rate[0] * flow;
    if (speed > 0.f)
    {
        speed *= Stall(moment, t.torque[0]);
        HydPressure += (std::min(1.f, moment / t.torque[0] + 0.1f) - HydPressure) * std::min(1.f, dt * 8.f);
    }
    MoveJoint(0, speed, dt);
    TouchSoil();
    Gather(dt);
    const float have = St.load.Total();
    if (have <= 0.f) return;

    const Transform bed = Compose(m, BedPose());
    const Vec3 floorDir = bed.rot.Rotate({1.f, 0.f, 0.f}), up = bed.rot.Rotate({0.f, 0.f, 1.f});
    if (up.z < 0.35f && std::fabs(floorDir.z) < 0.9f) { DumpDebt += have * dt * 2.f; return; } // rolled over
    // The heap on the ground can bury the tail. The load still runs over it until the slope from heap to load is stable: then drive on.
    const Vec3 lip = TailLip();
    const Vec3 back = Normalize(Vec3(-floorDir.x, -floorDir.y, 0.f));
    Buried = St.joint[0] > 0.05f ? std::max(0.f, T.HeightAt(lip.x + 0.15f * back.x, lip.y + 0.15f * back.y) - lip.z) : 0.f;
    Spill(dt);
}

// ---- dispatch, once per substep ----

void Machine::Tools(float dt)
{
    HydPower = 0.f;
    for (float& v : Jv) if (S.type != EVehicle::Excavator) v = 0.f;
    switch (S.type)
    {
    case EVehicle::Dozer: Dozer(dt); break;
    case EVehicle::WheelLoader: LoaderTool(dt); break;
    case EVehicle::Excavator: ExcavatorTool(dt); break;
    case EVehicle::ArticulatedTruck:
    case EVehicle::Trailer: Bed(dt); break;
    default: TouchSoil(); return; // no tool, but soil must know of the body
    }
    float use = 0.f, busy = 0.f;
    for (int i = 0; i < 4; ++i)
    {
        if (S.tool.rate[i] <= 0.f) continue;
        use += std::fabs(Jv[i]) / S.tool.rate[i];
        busy = std::max(busy, std::fabs(Hyd[i]));
    }
    if (S.type == EVehicle::Dozer || S.type == EVehicle::WheelLoader)
    {
        const float load = busy > 0.05f || In.autoGrade ? Clamp(0.15f + 0.8f * Length(Blade.force) / 150000.f + LoadMass / 9000.f, 0.f, 1.f) : 0.05f;
        HydPressure += (load - HydPressure) * std::min(1.f, dt * 6.f);
    }
    else if (busy < 0.05f) HydPressure += (0.05f - HydPressure) * std::min(1.f, dt * 4.f);
    HydPower += S.tool.power * std::min(1.5f, use) * (0.25f + 0.75f * HydPressure);

    // What runs over the lip falls: grains as a steady stream, cohesive soil in slabs.
    const LoadSoil soil = DescribeLoad(St.load);
    const float left = St.load.Total();
    const float slab = std::min(soil.slab * 0.05f * S.tool.capacity, 0.35f);
    if (DumpDebt > 0.f && Steps % 4 == 0 && (DumpDebt >= slab || DumpDebt > 0.5f * left))
    {
        Vec3 at, rest, lipHalf, vel; // rest: where soil lands that is not poured as grains
        const bool grains = HasGrains(T);
        float radius = 0.4f * S.tool.width;
        const Transform& m = B[S.tool.body].model;
        if (S.bed[3] > S.bed[0])
        {
            // Lands behind the tail, or rolls down the far side of the heap that is already there.
            const Vec3 lip = TailLip(), floorDir = Compose(m, BedPose()).rot.Rotate({1.f, 0.f, 0.f});
            const Vec3 back = Normalize(Vec3(-floorDir.x, -floorDir.y, 0.f));
            // The lowest spot after paying for the way keeps the heap in one piece. It slides off fast enough to clear the rear wheels.
            lipHalf = Compose(m, BedPose()).rot.Rotate({0.f, S.type == EVehicle::ArticulatedTruck ? 0.8f : 0.46f * S.tool.width, 0.f});
            const float way = 0.45f * std::tan(soil.hold);
            float best = 1e9f;
            for (float d = 1.0f; d < 5.f; d += 0.25f)
            {
                const Vec3 p = lip + back * d;
                const float cost = T.HeightAt(p.x, p.y) + way * d;
                if (cost < best) { best = cost; at = p; }
            }
            rest = at;
            if (grains)
            {
                // Slides off the tail with the speed it gained on the floor, and finds its own way from there.
                at = lip + back * 0.35f;
                // The tail of the truck body rises like a chute and throws the soil clear of the wheels.
                const Vec3 out = S.type == EVehicle::ArticulatedTruck ? Compose(m, BedPose()).rot.Rotate({-0.894f, 0.f, 0.447f}) : floorDir * -1.f;
                vel = out * (2.4f + 3.f * Clamp(1.f - soil.hold / 0.55f, 0.f, 1.f)); // thin mud shoots out
            }
        }
        else
        {
            const EdgePose e = BucketPose();
            at = m.ToWorld((e.a + e.b) * 0.5f);
            lipHalf = m.rot.Rotate((e.b - e.a) * 0.5f);
            if (S.type == EVehicle::WheelLoader) at += m.rot.Rotate({0.35f, 0.f, 0.f});
            else if (grains) at += m.rot.Rotate(e.facing) * 0.22f;
            rest = at;
        }
        if (left - DumpDebt < 0.01f) DumpDebt = St.load.Total() + 1.f; // the last crumbs
        Pour(DumpDebt, at, rest, radius, lipHalf, vel);
        DumpDebt = 0.f;
    }
}

void Machine::ToolLumps(std::vector<Lump>& out) const
{
    const int b = S.tool.body;
    switch (S.type)
    {
    case EVehicle::Dozer:
        out.push_back({b, 1800.f, ToolPose().ToWorld({-0.15f, 0.f, 0.6f})});
        out.push_back({b, 700.f, ArmPose().ToWorld({1.4f, 0.f, -0.2f})});
        break;
    case EVehicle::WheelLoader:
        out.push_back({b, 1600.f, ArmPose().ToWorld({1.4f, 0.f, 0.f})});
        out.push_back({b, 1400.f, ToolPose().ToWorld({0.45f, 0.f, 0.05f})});
        out.push_back({b, LoadMass, ToolPose().ToWorld({0.6f, 0.f, 0.25f})});
        break;
    case EVehicle::Excavator:
        out.push_back({b, 9850.f, HousePose().ToWorld({-1.75f, 0.f, 1.5f})});
        out.push_back({b, 1900.f, BoomPose().ToWorld({2.7f, 0.f, 0.4f})});
        out.push_back({b, 1000.f, StickPose().ToWorld({1.1f, 0.f, 0.1f})});
        out.push_back({b, 950.f, ToolPose().ToWorld({0.6f, 0.f, -0.2f})});
        out.push_back({b, LoadMass, ToolPose().ToWorld({0.7f, 0.f, -0.35f})});
        break;
    case EVehicle::ArticulatedTruck:
    case EVehicle::Trailer:
    {
        const Vec3 c = Vec3(0.5f * (S.bed[0] + S.bed[3]), 0.f, 0.f) - S.tool.pivot;
        const float fill = 0.5f * (S.bed[5] - S.bed[2]) * Clamp(St.load.Total() / S.tool.capacity, 0.f, 1.f);
        out.push_back({b, S.type == EVehicle::Trailer ? 700.f : 5000.f, BedPose().ToWorld({c.x, 0.f, S.bed[2] + 0.4f - S.tool.pivot.z})});
        out.push_back({b, LoadMass, BedPose().ToWorld({c.x, 0.f, S.bed[2] + fill - S.tool.pivot.z})});
        break;
    }
    default: break;
    }
}
} // namespace veh
} // namespace terra
