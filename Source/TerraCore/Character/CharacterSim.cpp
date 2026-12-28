// Ground, air, water, climbing and riding movement of the on-foot character.
#include "CharacterSim.h"
#include "Soil/SoilModel.h"

namespace terra
{
namespace
{
constexpr float kSwimDepth = 1.35f;  // water above the feet where the character starts to float
constexpr float kFloatDepth = 1.42f; // feet below the surface while swimming

bool Finite(const Vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
Vec3 Flat(const Vec3& v) { return {v.x, v.y, 0.f}; }
Vec3 Approach(const Vec3& v, const Vec3& target, float maxDelta)
{
    const Vec3 d = target - v;
    const float l = Length(d);
    return l <= maxDelta ? target : v + d * (maxDelta / l);
}
// Friction coefficient of a work boot on the soil.
float BootGrip(ESoil soil, float moisture)
{
    const float wet = Smooth01((moisture - 0.3f) / 0.6f);
    const SoilMaterial& m = GetSoilModel().material[int(soil) < kSoilCount ? int(soil) : 0];
    return Lerp(m.bootDry, m.bootWet, wet);
}
} // namespace

float CharacterSim::SlopeLimit(ESoil soil, float moisture, float compaction, float looseDepth)
{
    float limit = std::atan(BootGrip(soil, moisture));
    // A loose heap gives way underfoot a little above its own angle of repose.
    if (looseDepth > 0.08f && soil != ESoil::Bedrock)
        limit = std::min(limit, GetSoilProps(soil, moisture).reposeAngle + 0.09f * (1.f + compaction));
    return Clamp(limit, 0.2f, 0.84f);
}

void CharacterSim::SetBody(float standingHeight, float massKg)
{
    StandHeight = Clamp(standingHeight, 1.4f, 2.2f);
    Mass = Clamp(massKg, 40.f, 180.f);
    if (!S.crouched) S.height = StandHeight;
}

void CharacterSim::Teleport(const Vec3& feet)
{
    if (!Finite(feet)) return;
    S.pos = feet;
    S.vel = S.baseVel = Vec3();
    S.mode = ECharMove::Air;
    S.groundBody = RideBody = 0;
    S.crouched = false;
    S.height = StandHeight;
    AirTime = JumpBuffer = Stride = 0.f;
    WaterSurface = -1e9f;
}

CharacterSim::Probe CharacterSim::FindGround(const Vec3& feet, float snap) const
{
    Probe best;
    const ITerrain& t = P.Terrain();
    const float th = t.HeightAt(feet.x, feet.y);
    if (th >= feet.z - snap)
    {
        best.hit = true;
        best.z = th;
        best.normal = t.Sample(feet.x, feet.y).normal;
    }
    // Bodies: centre and four points around it, so that edges and narrow steps still carry.
    static const float kOff[5][2] = {{0, 0}, {0.16f, 0}, {-0.16f, 0}, {0, 0.16f}, {0, -0.16f}};
    for (const auto& o : kOff)
    {
        const Vec3 from(feet.x + o[0], feet.y + o[1], feet.z + kStepUp);
        const BodyHit r = P.Raycast(from, Vec3(0.f, 0.f, -1.f), kStepUp + snap);
        if (!r.hit || r.body == 0 || r.distance <= 0.f || r.normal.z < 0.55f) continue;
        if (!best.hit || r.point.z > best.z + 0.005f) best = {true, r.point.z, r.normal, r.body};
    }
    return best;
}

bool CharacterSim::Resolve(Vec3& feet, float bottom) const
{
    const float lo = bottom + kRadius;
    const float hi = std::max(S.height - kRadius, lo + 0.01f);
    Vec3 n;
    BodyId body = 0;
    bool grounded = false;
    const Vec3 c = P.ResolveCapsule(feet + Vec3(0.f, 0.f, lo), feet + Vec3(0.f, 0.f, hi), kRadius, n, body, grounded);
    if (!Finite(c)) return false;
    feet += c;
    return LengthSq(c) > 1e-10f;
}

bool CharacterSim::HeadRoom(float height) const
{
    if (height <= S.height) return true;
    const Vec3 from = S.pos + Vec3(0.f, 0.f, S.height - 0.15f);
    return !P.Raycast(from, Vec3(0.f, 0.f, 1.f), height - S.height + 0.15f).hit;
}

void CharacterSim::Step(float dt, const CharInput& raw)
{
    if (!(dt > 0.f) || !std::isfinite(dt)) return;
    dt = std::min(dt, 0.1f);
    CharInput in = raw;
    if (!std::isfinite(in.moveX) || !std::isfinite(in.moveY)) in.moveX = in.moveY = 0.f;
    const CharState before = S;

    // Ride: whatever the body under the feet did since the last step, the character did too.
    S.carryYaw = 0.f;
    const bool standing = S.mode == ECharMove::Ground || S.mode == ECharMove::Slide;
    if (RideBody != 0 && standing && P.IsValid(RideBody))
    {
        const BodyState b = P.GetState(RideBody);
        const Vec3 moved = b.transform.ToWorld(RideLocal) - S.pos;
        if (Length(moved) < 40.f * dt + 0.3f) // a teleported body does not drag the character
        {
            S.pos += moved;
            const Vec3 pv = P.PointVelocity(RideBody, S.pos);
            S.baseVel = LengthSq(pv) > 1e-6f ? pv : moved / dt;
            const Quat turn = b.transform.rot * RideRot.Conjugate();
            const Vec3 f = turn.Rotate(Vec3(1.f, 0.f, 0.f));
            S.carryYaw = std::atan2(f.y, f.x);
        }
    }
    else if (standing) S.baseVel = Vec3();

    const bool pressed = in.jump && !JumpHeld;
    JumpHeld = in.jump;
    const int n = std::max(1, static_cast<int>(std::ceil(dt * 120.f - 1e-3f)));
    for (int i = 0; i < n; ++i) Substep(dt / float(n), in, pressed && i == 0);

    if (!Finite(S.pos) || !Finite(S.vel) || !Finite(S.baseVel)) { S = before; S.vel = S.baseVel = Vec3(); }

    RideBody = S.groundBody;
    if (RideBody != 0 && P.IsValid(RideBody))
    {
        const BodyState b = P.GetState(RideBody);
        RideLocal = b.transform.ToLocal(S.pos);
        RideRot = b.transform.rot;
    }
    else RideBody = 0;
}

void CharacterSim::Substep(float h, const CharInput& in, bool jumpPressed)
{
    const ITerrain& t = P.Terrain();
    const TerrainSample ts = t.Sample(S.pos.x, S.pos.y);
    // The surface falls at most 1 m/s: waves in the terrain water must not toggle swimming.
    const float surfaceNow = ts.waterDepth > 0.01f ? ts.height + ts.waterDepth : -1e9f;
    WaterSurface = std::max(surfaceNow, WaterSurface - h);
    S.waterDepth = WaterSurface > ts.height + 0.01f ? std::max(0.f, WaterSurface - S.pos.z) : 0.f;

    Vec3 wish(in.moveX, in.moveY, 0.f);
    const float wl = Length(wish);
    if (wl > 1.f) wish = wish / wl;
    if (wl > 0.05f) Facing = wish / wl;

    if (jumpPressed) JumpBuffer = 0.15f;
    else JumpBuffer = std::max(0.f, JumpBuffer - h);

    if (S.mode == ECharMove::Mantle) { MantleMove(h); return; }

    // Crouching, only standing up when there is room.
    if (in.crouch && S.mode == ECharMove::Ground) S.crouched = true;
    else if (S.crouched && !in.crouch && HeadRoom(StandHeight)) S.crouched = false;
    S.height = S.crouched ? StandHeight * 0.66f : StandHeight;

    if (S.waterDepth > kSwimDepth && S.mode != ECharMove::Swim)
    {
        if (S.mode == ECharMove::Air) Land(-S.vel.z, 0.8f);
        LeaveGround(ECharMove::Swim);
        S.crouched = false;
    }

    if (JumpBuffer > 0.f && (wl > 0.1f || S.mode == ECharMove::Swim) && TryMantle(Facing))
    {
        JumpBuffer = 0.f;
        return;
    }

    switch (S.mode)
    {
    case ECharMove::Swim: SwimMove(h, in, wish); break;
    case ECharMove::Climb: ClimbMove(h, in, wish); break;
    case ECharMove::Air: AirMove(h, wish); break;
    default: GroundMove(h, in, wish, JumpBuffer > 0.f); break;
    }

    // Stay inside the map.
    const Vec3 o = t.Origin();
    const float mx = o.x + float(t.CellsX() - 1) * t.CellSize(), my = o.y + float(t.CellsY() - 1) * t.CellSize();
    S.pos.x = Clamp(S.pos.x, o.x + kRadius, mx - kRadius);
    S.pos.y = Clamp(S.pos.y, o.y + kRadius, my - kRadius);
}

void CharacterSim::LeaveGround(ECharMove to)
{
    if (S.mode == ECharMove::Ground || S.mode == ECharMove::Slide)
    {
        S.vel += S.baseVel; // momentum of the machine stood on
        S.baseVel = Vec3();
    }
    S.mode = to;
    S.groundBody = 0;
    S.sink = 0.f;
    AirTime = 0.f;
}

// Horizontal displacement with collision. The capsule starts above step height; terrain walls
// higher than a step are refused outright.
void CharacterSim::MoveHorizontal(float h)
{
    const ITerrain& t = P.Terrain();
    Vec3 to = S.pos + Flat(S.vel) * h;
    const bool buried = t.HeightAt(S.pos.x, S.pos.y) > S.pos.z + kStepUp;
    if (!buried && t.HeightAt(to.x, to.y) > S.pos.z + kStepUp)
    {
        // Slide along the wall: try each axis on its own.
        const Vec3 ax(to.x, S.pos.y, to.z), ay(S.pos.x, to.y, to.z);
        if (t.HeightAt(ax.x, ax.y) <= S.pos.z + kStepUp) { to = ax; S.vel.y = 0.f; }
        else if (t.HeightAt(ay.x, ay.y) <= S.pos.z + kStepUp) { to = ay; S.vel.x = 0.f; }
        else { to = S.pos; S.vel.x = S.vel.y = 0.f; }
    }
    const Vec3 wanted = to;
    if (Resolve(to, S.crouched ? 0.3f : kStepUp))
    {
        const Vec3 c = Flat(to - wanted);
        const float l = Length(c);
        if (l > 1e-4f)
        {
            const Vec3 n = c / l;
            const float into = Dot(S.vel, n);
            if (into < 0.f) S.vel -= n * into;
        }
    }
    S.pos.x = to.x;
    S.pos.y = to.y;
}

void CharacterSim::Push(const Vec3& dir, float h)
{
    for (const float z : {0.25f, 0.95f})
    {
        const BodyHit r = P.Raycast(S.pos + Vec3(0.f, 0.f, z), dir, kRadius + 0.2f);
        if (!r.hit || r.body == 0) continue;
        const BodyState b = P.GetState(r.body);
        if (b.mass > 400.f) return; // machines and boulders do not budge
        const float along = Dot(b.vel, dir);
        if (along >= 1.2f) return;
        const float dv = std::min(1.2f - along, 450.f / std::max(b.mass, 5.f) * h);
        P.SetVelocity(r.body, b.vel + dir * dv, b.angVel);
        return;
    }
}

void CharacterSim::Footfall(float h, float speed)
{
    Stride += speed * h;
    const float length = 0.55f + 0.12f * speed;
    if (Stride < length) return;
    Stride -= length;
    ++S.steps;
    LeftFoot = !LeftFoot;
    if (S.groundBody != 0 || S.soil == ESoil::Bedrock) return;
    const Vec3 side(-Facing.y, Facing.x, 0.f);
    const Vec3 foot = S.pos + side * (LeftFoot ? -0.11f : 0.11f);
    // Sole about 300 cm2; running hits harder.
    const float pressure = Mass * kGravity / 0.03f * (speed > 2.5f ? 1.8f : 1.f);
    P.Terrain().Compact(foot, 0.13f, pressure, 0.06f);
}

void CharacterSim::GroundMove(float h, const CharInput& in, const Vec3& wish, bool jump)
{
    const ITerrain& t = P.Terrain();
    const Probe g = FindGround(S.pos, kSnap);
    if (!g.hit) // dug away or walked off an edge
    {
        LeaveGround(ECharMove::Air);
        AirMove(h, wish);
        return;
    }
    if (g.body == 0 && S.groundBody != 0) S.baseVel = Vec3();
    S.groundBody = g.body;
    S.groundNormal = g.normal;

    const TerrainSample ts = t.Sample(S.pos.x, S.pos.y);
    float softness = 0.f, speedFactor = 1.f;
    S.sink = 0.f;
    if (g.body == 0)
    {
        S.soil = ts.soil;
        S.moisture = ts.moisture;
        S.maxSlope = SlopeLimit(ts.soil, ts.moisture, ts.compaction, ts.looseDepth);
        const float wet = Smooth01((ts.moisture - 0.3f) / 0.6f);
        if (ts.soil == ESoil::Mud) S.sink = Lerp(0.04f, 0.24f, wet);
        else if (ts.soil != ESoil::Bedrock)
            S.sink = std::min(0.16f, ts.looseDepth * 0.35f) * (1.f - 0.7f * ts.compaction) +
                     0.05f * wet * (1.f - ts.compaction);
        softness = Clamp(S.sink * 4.f, 0.f, 0.8f);
        speedFactor = 1.f - Clamp(S.sink * 2.6f, 0.f, 0.65f);
    }
    else
    {
        S.soil = ESoil::Bedrock;
        S.moisture = 0.f;
        S.maxSlope = 0.8f;
    }
    if (S.waterDepth > 0.15f) speedFactor *= 1.f - 0.6f * Clamp((S.waterDepth - 0.15f) / kSwimDepth, 0.f, 1.f);

    const float slope = std::acos(Clamp(g.normal.z, -1.f, 1.f));
    const Vec3 down = Normalize(Flat(g.normal), Vec3());
    // Only slide when the ground really falls away downhill (not at the foot of a cut face).
    const bool tooSteep = slope > S.maxSlope &&
        (g.body != 0 || t.HeightAt(S.pos.x + down.x * 0.3f, S.pos.y + down.y * 0.3f) <
                            S.pos.z - 0.2f * std::tan(S.maxSlope));

    Vec3 v = Flat(S.vel);
    if (tooSteep)
    {
        S.mode = ECharMove::Slide;
        const float mu = std::tan(S.maxSlope) * 0.8f;
        const float a = kGravity * (std::sin(slope) - mu * std::cos(slope));
        v += down * (std::max(a, 0.6f) * h);
        // Feet can steer across the slope but not up it.
        const Vec3 steer = wish - down * Dot(wish, down);
        v += steer * (1.5f * h);
        const float up = Dot(v, down);
        if (up < 0.f) v -= down * up;
        const float sp = Length(v);
        if (sp > 9.f) v = v * (9.f / sp);
        // Scramble on hands and feet while jump is held towards the slope.
        if (in.jump && Dot(wish, down) < -0.5f && slope < 1.4f && S.soil != ESoil::Mud &&
            !(S.soil == ESoil::Clay && S.moisture > 0.5f))
        {
            S.mode = ECharMove::Climb;
            S.vel = Vec3();
            return;
        }
    }
    else
    {
        S.mode = ECharMove::Ground;
        float speed = S.crouched ? kCrouchSpeed : (in.run ? kRunSpeed : kWalkSpeed);
        const float uphill = -Dot(Normalize(wish, Vec3()), down); // 1 = straight up
        if (uphill > 0.f) speedFactor *= 1.f - 0.55f * uphill * Clamp(slope / 0.8f, 0.f, 1.f);
        const float grip = g.body == 0 ? BootGrip(ts.soil, ts.moisture) : 0.9f;
        v = Approach(v, wish * (speed * speedFactor), Clamp(grip, 0.2f, 1.f) * 14.f * h);
    }
    S.vel = Vec3(v.x, v.y, 0.f);

    if (jump && !tooSteep && !S.crouched && HeadRoom(S.height + 0.3f))
    {
        JumpBuffer = 0.f;
        LeaveGround(ECharMove::Air);
        S.vel.z += kJumpSpeed * (1.f - 0.5f * softness);
        S.pos.z += 0.02f;
        return;
    }

    const Vec3 start = S.pos;
    MoveHorizontal(h);
    if (LengthSq(wish) > 0.04f) Push(Facing, h);

    const Probe n = FindGround(S.pos, kSnap);
    if (!n.hit) { LeaveGround(ECharMove::Air); return; }
    // Buried by a dumped load: dig out gradually instead of popping to the top.
    S.pos.z = n.z > S.pos.z + kStepUp ? std::min(n.z, S.pos.z + 1.2f * h) : n.z;
    S.groundBody = n.body;
    S.groundNormal = n.normal;
    Footfall(h, Length(Flat(S.pos - start)) / h);
}

void CharacterSim::Land(float speed, float softness)
{
    if (!(speed > 1.5f)) return;
    S.impact = speed;
    S.severity = Clamp((speed * (1.f - 0.35f * softness) - 4.5f) / 8.f, 0.f, 1.f);
    ++S.landings;
}

void CharacterSim::AirMove(float h, const Vec3& wish)
{
    AirTime += h;
    Vec3 v = Flat(S.vel);
    // Weak air control; never slows down momentum taken from a machine.
    if (LengthSq(wish) > 0.01f)
    {
        const Vec3 nv = v + wish * (2.f * h);
        if (Length(nv) <= std::max(Length(v), kRunSpeed * 0.6f)) v = nv;
    }
    const float vz = std::max(S.vel.z - kGravity * h, -55.f);
    S.vel = Vec3(v.x, v.y, vz);
    MoveHorizontal(h);

    const float dz = S.vel.z * h;
    if (dz <= 0.f)
    {
        // Sweep the fall so that fast drops cannot tunnel through a surface.
        const Probe g = FindGround(S.pos, -dz + 0.01f);
        if (g.hit && S.pos.z + dz <= g.z)
        {
            const TerrainSample ts = P.Terrain().Sample(S.pos.x, S.pos.y);
            const float soft = g.body == 0 ? Clamp(ts.looseDepth * 2.f + (ts.soil == ESoil::Mud ? 0.6f : 0.f) +
                                                       S.waterDepth, 0.f, 1.f) : 0.f;
            Land(-S.vel.z, soft);
            S.pos.z = g.z;
            S.vel.z = 0.f;
            S.mode = ECharMove::Ground;
            S.groundBody = g.body;
            S.groundNormal = g.normal;
            if (g.body != 0)
            {
                const Vec3 bv = P.PointVelocity(g.body, S.pos);
                S.vel -= Flat(bv);
                S.baseVel = bv;
            }
            return;
        }
    }
    S.pos.z += dz;
    if (dz > 0.f)
    {
        Vec3 f = S.pos;
        if (Resolve(f, kStepUp) && f.z < S.pos.z - 0.005f) { S.pos.z = f.z; S.vel.z = 0.f; } // ceiling
    }
}

void CharacterSim::SwimMove(float h, const CharInput& in, const Vec3& wish)
{
    const ITerrain& t = P.Terrain();
    const TerrainSample ts = t.Sample(S.pos.x, S.pos.y);
    const float surface = WaterSurface;
    if (surface - ts.height < kSwimDepth - 0.15f) // shallow enough to stand
    {
        S.mode = ECharMove::Air;
        S.vel.z = 0.f;
        return;
    }
    const float speed = in.run ? kSwimSpeed * 1.5f : kSwimSpeed;
    const Vec3 v = Approach(Flat(S.vel), wish * speed, 4.f * h);
    // Buoyancy: a damped spring towards the floating depth; crouch dives.
    const float target = surface - kFloatDepth - (in.crouch ? 0.6f : 0.f);
    const float vz = S.vel.z + (Clamp(target - S.pos.z, -1.f, 1.f) * 12.f - S.vel.z * 5.f) * h;
    S.vel = Vec3(v.x, v.y, vz);
    MoveHorizontal(h);
    S.pos.z = std::max(S.pos.z + S.vel.z * h, ts.height);
}

void CharacterSim::ClimbMove(float h, const CharInput& in, const Vec3& wish)
{
    const ITerrain& t = P.Terrain();
    const TerrainSample ts = t.Sample(S.pos.x, S.pos.y);
    const Vec3 uphill = Normalize(Vec3(-ts.normal.x, -ts.normal.y, 0.f), Vec3());
    const float slope = std::acos(Clamp(ts.normal.z, -1.f, 1.f));
    if (slope <= SlopeLimit(ts.soil, ts.moisture, ts.compaction, ts.looseDepth))
    {
        S.mode = ECharMove::Ground;
        return;
    }
    if (!in.jump || Dot(wish, uphill) < 0.3f)
    {
        S.mode = ECharMove::Slide;
        return;
    }
    const float along = 0.6f * std::cos(std::min(slope, 1.4f));
    S.vel = uphill * along;
    S.pos.x += uphill.x * along * h;
    S.pos.y += uphill.y * along * h;
    S.pos.z = t.HeightAt(S.pos.x, S.pos.y);
    S.groundNormal = ts.normal;
}

// Looks for a ledge in front: a walkable top between step height and reach.
bool CharacterSim::TryMantle(const Vec3& dir)
{
    const float headroom = StandHeight * 0.66f;
    for (const float ahead : {0.45f, 0.65f, 0.85f})
    {
        const Vec3 from = S.pos + dir * ahead + Vec3(0.f, 0.f, kMaxLedge + 0.05f);
        const BodyHit r = P.Raycast(from, Vec3(0.f, 0.f, -1.f), kMaxLedge - kStepUp);
        if (!r.hit || r.distance <= 0.f || r.normal.z < 0.7f) continue;
        const float rise = r.point.z - S.pos.z;
        if (rise < 0.5f || rise > kMaxLedge) continue;
        // A smooth ramp is not a ledge: terrain must rise sharply somewhere in between.
        if (r.body == 0 &&
            P.Terrain().HeightAt(S.pos.x + dir.x * ahead * 0.5f, S.pos.y + dir.y * ahead * 0.5f) - S.pos.z <
                rise * 0.5f && r.normal.z < 0.9f)
            continue;
        // Room to stand up there, and nothing overhead on the way.
        const Vec3 top = r.point + dir * 0.1f;
        if (P.Raycast(top + Vec3(0.f, 0.f, 0.1f), Vec3(0.f, 0.f, 1.f), headroom).hit) continue;
        if (P.Raycast(S.pos + Vec3(0.f, 0.f, 1.f), Vec3(0.f, 0.f, 1.f), rise).hit) continue;
        MantleBody = r.body;
        MantleFrom = S.pos;
        MantleTo = Vec3(top.x, top.y, r.point.z);
        if (MantleBody != 0)
        {
            const BodyState b = P.GetState(MantleBody);
            MantleFrom = b.transform.ToLocal(MantleFrom);
            MantleTo = b.transform.ToLocal(MantleTo);
        }
        MantleTime = 0.f;
        MantleDuration = 0.35f + 0.45f * rise;
        S.mode = ECharMove::Mantle;
        S.mantle = 0.f;
        S.mantleHeight = rise;
        S.vel = S.baseVel = Vec3();
        S.groundBody = 0;
        S.crouched = false;
        S.sink = 0.f;
        return true;
    }
    return false;
}

void CharacterSim::MantleMove(float h)
{
    Vec3 a = MantleFrom, b = MantleTo;
    if (MantleBody != 0)
    {
        if (!P.IsValid(MantleBody)) { S.mode = ECharMove::Air; return; }
        const BodyState s = P.GetState(MantleBody);
        a = s.transform.ToWorld(a);
        b = s.transform.ToWorld(b);
        S.baseVel = P.PointVelocity(MantleBody, b);
    }
    MantleTime += h;
    const float u = Clamp(MantleTime / MantleDuration, 0.f, 1.f);
    S.mantle = u;
    // Pull up first, then move over the edge.
    const float up = Smooth01(u / 0.7f), over = Smooth01((u - 0.45f) / 0.55f);
    S.pos = Vec3(Lerp(a.x, b.x, over), Lerp(a.y, b.y, over), Lerp(a.z, b.z, up));
    if (u >= 1.f)
    {
        S.mode = ECharMove::Ground;
        S.groundBody = MantleBody;
        S.crouched = !HeadRoom(StandHeight);
    }
}
} // namespace terra
