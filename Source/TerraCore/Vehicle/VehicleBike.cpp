// The rider: keeps the bike up, leans into turns, moves back and forth, saves wheelies and landings.
#include "Vehicle/VehicleSim.h"


namespace terra
{
namespace veh
{
void Machine::BikeControl(float dt)
{
    const Transform& m = B[0].model;
    const Vec3 fwd = m.rot.Rotate({1.f, 0.f, 0.f}), right = m.rot.Rotate({0.f, 1.f, 0.f});
    const Vec3 flat = Normalize(Vec3(fwd.x, fwd.y, 0.f), {1.f, 0.f, 0.f});
    const Vec3 level(-flat.y, flat.x, 0.f); // horizontal right
    const Vec3 up = m.rot.Rotate({0.f, 0.f, 1.f});
    const float lean = std::atan2(Dot(up, level), std::max(0.02f, up.z)) + (up.z < 0.f ? (Dot(up, level) > 0.f ? 1.5f : -1.5f) : 0.f);
    const float leanRate = -Dot(B[0].w, fwd); // + = towards the right side
    const float pitch = std::asin(Clamp(fwd.z, -1.f, 1.f));
    const float pitchRate = -Dot(B[0].w, right); // + = nose up
    const float yawRate = B[0].w.z;
    const bool ground = C[0].N > 0.f || C[1].N > 0.f;
    const float v = std::fabs(Speed);

    // A key goes from nothing to full at once, a rider does not.
    Lean = Approach(Lean, In.steer, dt * (std::fabs(In.steer) < std::fabs(Lean) ? 8.f : 7.f));
    // Turn as hard as grip and nerve allow: about 0.63 g, or full lock at walking pace.
    const float wheelbase = S.contacts[0].pos.x - S.contacts[1].pos.x;
    const float maxYaw = std::min(6.2f / std::max(v, 0.5f), v * std::tan(0.65f) / wheelbase);
    float wantYaw = Lean * maxYaw;
    // Hands off the keys he keeps his line: bumps and side slopes do not turn the bike away.
    const float course = std::atan2(flat.y, flat.x);
    if (std::fabs(Lean) > 0.02f || !ground || Speed < 1.f) OnLine = false;
    else if (!OnLine && std::fabs(yawRate) < 0.25f) { OnLine = true; Heading = course + 0.3f * yawRate; }
    if (std::fabs(Lean) <= 0.02f && Speed >= 1.f)
    {
        float off = OnLine ? Heading - course : 0.f;
        off -= 2.f * kPi * std::floor(off / (2.f * kPi) + 0.5f);
        if (std::fabs(off) > 0.6f) OnLine = false; // thrown off it: he takes a new one
        wantYaw = Clamp(1.8f * off, -0.25f * maxYaw, 0.25f * maxYaw);
    }
    // Lean for the turn the tyres really make; part of the command remains so that the bike tips in first.
    const float wantLean = Clamp(std::atan(v * Lerp(yawRate, wantYaw, 0.6f) / kGravity), -0.75f, 0.75f);

    // Bars: geometry for the wanted turn, corrected towards the actual yaw rate, limited by slip.
    // The slide is that of the rear wheel: the middle of the bike points off its path in every tight turn, also without
    // any slip, and steering after that would tighten the turn by itself.
    const float back = S.body[0].com.x - S.contacts[1].pos.x;
    const float slide = v > 2.f ? std::atan2(Dot(B[0].v, right) - back * yawRate, v) : 0.f;
    float bars = std::atan(wantYaw * wheelbase / std::max(v, 1.f));
    if (v < 1.f) bars = Lerp(Lean * 0.65f, bars, v);
    if (v > 2.f) bars += Clamp(0.25f * (wantYaw - yawRate), -0.12f, 0.12f) + Clamp(slide, -0.3f, 0.3f);
    if (Speed < -0.2f) bars = Lean * 0.5f;
    SteerAngle = Approach(SteerAngle, Clamp(bars, -0.7f, 0.7f), dt * 5.f);
    St.steer = SteerAngle;
    // He catches a rear wheel that steps out with his feet and hips.
    if (C[0].N > 0.f && C[1].N > 0.f && v > 2.f && up.z > 0.5f && !In.handbrake)
        P.AddTorque(Ids[0], {0.f, 0.f, Clamp(700.f * slide + 250.f * std::min(1.f, v / 9.f) * (wantYaw - yawRate), -420.f, 420.f)});

    // The rider's hands: a spinning or locked tyre has no side grip left, so throttle and brakes are fed
    // up to the edge of grip and eased when a wheel breaks away. The handbrake still locks the rear on purpose.
    for (int i = 0; i < 2; ++i)
    {
        float slip = v > 1.f || i == 1 ? C[i].slip : 0.f;
        // Setting off, a tyre turning about a metre per second too fast is what digs for grip: not a breakaway yet.
        if (i == 1 && C[1].N > 0.f && UnitTorque[1] > 0.f) slip = std::min(slip, std::fabs(St.omega[1] * S.units[1].radius - C[1].vf) / 4.f);
        const float ease = Clamp(1.f - 5.f * (slip - 0.25f), 0.f, 1.f);
        // Brake force follows the load on the tyre and leaves some grip for holding the line.
        const float most = 0.5f * C[i].N * S.units[size_t(i)].radius * std::cos(std::min(1.f, 1.3f * std::fabs(lean)));
        // Rolling back down a steep face there is no line to hold: he pulls the brakes for all they are worth.
        if (!(In.handbrake && S.units[size_t(i)].hand) && Speed > 1.f) UnitBrake[i] = std::min(UnitBrake[i], most) * ease;
        if (i == 1 && UnitTorque[1] > 0.f) 
        {
            // Upright he lets it dig: loose soil gives its best pull at more slip than leaves grip for a turn.
            const float dig = Lerp(0.70f, 0.38f, Clamp(std::fabs(lean) / 0.35f, 0.f, 1.f));
            UnitTorque[1] *= std::max(0.10f, Clamp(1.f - 4.f * (slip - dig), 0.f, 1.f));
        }
    }

    // A front wheel that full throttle has made light does not steer: he shuts the throttle a little to turn in.
    if (ground && v > 3.f && UnitTorque[1] > 0.f)
        UnitTorque[1] *= 1.f - 0.7f * std::fabs(Lean) * Clamp(1.f - C[0].N / 700.f, 0.f, 1.f);

    const float mass = B[0].mass, h = 0.80f, weight = mass * kGravity;
    // Standing on the rear wheel is not lost yet: the rider still has the brake and his weight.
    const bool rearing = fwd.z > 0.f && up.z > 0.f && std::fabs(right.z) < 0.4f;
    const bool fallen = up.z < 0.35f && !rearing;
    if (!fallen)
    {
        // Balance: steering reflexes and body weight, stronger when wheels are on the ground.
        const float want = ground ? wantLean : 0.f;
        const float grip = (ground ? 1.f : 0.25f) * Clamp(up.z / 0.35f, 0.f, 1.f); // lean means little when the bike points at the sky
        const float t = Clamp(weight * h * 3.2f * (want - lean) - 700.f * leanRate, -2400.f, 2400.f) * grip;
        P.AddTorque(Ids[0], fwd * -t);
        if (ground && v < 2.f) P.AddTorque(Ids[0], {0.f, 0.f, -60.f * yawRate * (1.f - 0.5f * v)}); // feet down

        // Rider forward (+) or back (-): 80 kg, 40 cm towards the bars or 50 cm back over the rear mudguard.
        // Under power he goes forward by himself, unless he is asked to lean back: the front wheel stays down.
        const bool light = std::fabs(Hyd[0]) < 0.05f && ground && UnitTorque[1] > 0.f && C[0].N < 500.f && std::fabs(lean) < 0.2f; // in a turn the rear tyre needs the weight
        Forward = Approach(Forward, light ? 1.f : 0.f, dt * (light ? 6.f : 3.f));
        const float shift = ground && std::fabs(Hyd[0]) < 0.05f ? Forward : Hyd[0];
        P.AddTorque(Ids[0], right * (80.f * kGravity * (shift < 0.f ? 0.50f : 0.40f) * shift));
        if (!ground)
        {
            const float target = -shift * 6.f; // body English rotates a flying bike
            // Left alone he levels it with throttle, rear brake and his weight.
            if (std::fabs(shift) > 0.05f) P.AddTorque(Ids[0], right * Clamp(45.f * (pitchRate - target * 0.35f), -170.f, 170.f));
            else P.AddTorque(Ids[0], right * Clamp(200.f * pitch + 100.f * pitchRate, -390.f, 390.f)); // 80 kg moved 50 cm, as on the ground
            P.AddTorque(Ids[0], {0.f, 0.f, -25.f * yawRate});
        }
        else if (C[0].N <= 0.f && pitch > 0.25f)
        {
            // Wheelie: the rider holds the balance point and covers the rear brake.
            const float over = pitch + 0.25f * std::max(0.f, pitchRate) - 0.68f; // he feels it coming up
            const float save = Clamp(700.f * over + 130.f * pitchRate, over > 0.f ? 0.f : -40.f, 1100.f);
            P.AddTorque(Ids[0], right * save);
            if (over > 0.f) UnitTorque[1] *= Clamp(1.f - over * 4.f, 0.f, 1.f);
        }
        else if (C[1].N <= 0.f && pitch < -0.35f)
        {
            UnitBrake[0] *= Clamp(1.f + (pitch + 0.35f) * 4.f, 0.f, 1.f); // stoppie: release the front brake
            P.AddTorque(Ids[0], right * Clamp(300.f * (pitch + 0.35f) + 90.f * pitchRate, -500.f, 0.f));
        }
        FallTimer = 0.f;
        return;
    }
    // Down: the rider picks the bike up once it has stopped.
    UnitTorque[1] = 0.f;
    FallTimer = Length(B[0].v) < 1.5f ? FallTimer + dt : 0.f;
    if (FallTimer > 1.f)
    {
        const float side = std::fabs(lean) < 1e-3f ? 1.f : (lean > 0.f ? 1.f : -1.f);
        P.AddTorque(Ids[0], fwd * (side * 1900.f) - B[0].w * 220.f);
        Push(0, {0.f, 0.f, 0.45f * weight}, B[0].com);
    }
}
} // namespace veh
} // namespace terra
