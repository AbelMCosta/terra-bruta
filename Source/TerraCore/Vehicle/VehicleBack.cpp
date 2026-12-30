// The back, heel and floor of a bucket against the ground: it carries the machine on firm soil, sinks into
// soft soil and leaves its print. The lip itself is the business of Machine::Cut.
#include "Vehicle/VehicleSim.h"

namespace terra
{
namespace veh
{
void Machine::ForgetBack()
{
    for (BackPoint& b : Back) b = BackPoint();
    BackForce = BackMoment = {};
    BackTouching = 0.f;
    Arms = EArms::Held;
    ArmContact = 0.f;
}

// Torque of the ground on the back of the bucket about a pivot, world.
Vec3 Machine::BackTorque(const Vec3& pivot) const { return BackMoment + Cross(B[S.tool.body].com - pivot, BackForce); }

void Machine::PressBack(float dt)
{
    BackForce = BackMoment = {};
    Section s;
    if (!Shell(s)) return;
    const int body = S.tool.body, across = S.type == EVehicle::WheelLoader ? 5 : 3;
    const Transform pose = Compose(B[body].model, ToolPose());
    P2 mid;
    for (int i = 0; i < s.n; ++i) { mid.x += s.p[i].x / float(s.n); mid.z += s.p[i].z / float(s.n); }

    // Stiff enough to carry the machine within a few centimetres, soft enough for the step.
    const Vec3 middle = pose.ToWorld({mid.x, 0.f, mid.z}), arm = middle - B[body].com;
    const BodySpec& bs = S.body[body];
    const float inertia = B[body].mass / 12.f * (bs.size.x * bs.size.x + bs.size.z * bs.size.z);
    const float felt = 1.f / (1.f / B[body].mass + (arm.x * arm.x + arm.y * arm.y) / inertia);
    const float share = 1.f / std::max(4.f, BackTouching), k = 4000.f * felt * share, c = 45.f * felt * share;

    const float width = s.width, strip = width / float(across), radius = Clamp(0.5f * strip, 0.26f, 0.36f);
    float around = 0.f; // height of the ground beside the bucket, for the depth it stands in
    bool known = false;
    int n = 0, touching = 0;
    for (int i = 0; i + 1 < s.n; ++i)
    {
        const P2 &a = s.p[i], &b = s.p[i + 1];
        const float dx = b.x - a.x, dz = b.z - a.z, len = std::sqrt(dx * dx + dz * dz);
        const float side = (mid.x - a.x) * -dz + (mid.z - a.z) * dx > 0.f ? -1.f : 1.f; // away from the soil inside
        const Vec3 out = pose.rot.Rotate({-dz / len * side, 0.f, dx / len * side});
        const int parts = std::max(1, int(len / 0.42f + 0.999f));
        // A plate at a slant touches with its lower edge, not with its middle: that edge stood 9 cm in firm ground before.
        const float lower = 0.25f * Clamp(-pose.rot.Rotate({dx / len, 0.f, dz / len}).z / 0.15f, -1.f, 1.f);
        for (int j = 0; j < parts; ++j)
        {
            const float middleOf = (float(j) + 0.5f) / float(parts), at = middleOf + lower / float(parts);
            if (i == 0 && middleOf * len < 0.25f) continue; // the lip carries this part
            for (int y = 0; y < across; ++y)
            {
                if (n >= kBackPoints) return;
                const int index = n++;
                BackPoint& q = Back[index];
                const Vec3 p = pose.ToWorld({a.x + dx * at, (float(y) + 0.5f) * strip - 0.5f * width, a.z + dz * at});
                const bool valid = q.valid && LengthSq(p - q.last) < 1.f;
                const Vec3 v = valid ? (p - q.last) * (1.f / dt) : Vec3();
                q.last = p;
                q.valid = true;
                // Mud and grains come and go under the steel in steps: it feels them smoothly.
                const float height = T.HeightAt(p.x, p.y);
                q.level = valid ? q.level + (height - q.level) * std::min(1.f, q.wet > 0.f ? dt / ((height < q.level ? 0.05f : 0.8f) * q.wet) + Length(v) * dt / 0.12f : 1.f) : height;
                const float pen = q.level - p.z, facing = Clamp((-out.z - 0.1f) / 0.3f, 0.f, 1.f);
                if (pen <= 0.f || facing <= 0.f) { q.press = q.force = 0.f; continue; }
                ++touching;
                if (!known)
                {
                    known = true;
                    for (int d = 0; d < 4; ++d) around += 0.25f * T.HeightAt(middle.x + (d == 0 ? 1.5f : (d == 1 ? -1.5f : 0.f)), middle.y + (d == 2 ? 1.5f : (d == 3 ? -1.5f : 0.f)));
                }
                // What the soil bears here before it gives way: cohesion, and friction that grows with depth and width.
                const TerrainSample g = T.Sample(p.x, p.y);
                const SoilResponse soil = EvaluateSoil(g.soil, g.moisture, g.compaction);
                const SoilModel& model = GetSoilModel();
                const float deep = std::max(0.f, around - p.z), area = len / float(parts) * strip;
                const bool rock = model.material[int(g.soil)].hardness >= model.globals.rockHardness;
                const float loose = Clamp(1.f - g.looseDepth / 0.3f, 0.35f, 1.f);
                float strength = rock ? soil.crush : soil.Bearing(deep + 0.1f) * loose;
                // Wet soil flows: it resists more the faster it is pushed, and lets go gently.
                const float runny = std::max(q.wet - 0.5f * dt, Clamp((g.moisture - 0.62f) / 0.15f, 0.f, 1.f) * Clamp(1.f - g.compaction, 0.f, 1.f));
                q.bears = q.wet > 0.f && runny > 0.f && q.bears > 0.f ? q.bears + (strength - q.bears) * std::min(1.f, dt / (0.4f * runny)) : strength;
                strength = q.bears;
                q.wet = runny;
                const float most = strength * area * facing * (1.f + runny * Clamp(8.f * Dot(v, out), -0.7f, 3.f)) * Clamp(pen / (0.01f + 0.05f * runny), 0.f, 1.f);

                // Only steel that moves into the ground is resisted; a bucket that clears its own cut is not.
                const float in = Dot(v, out);
                q.press = Clamp(q.press + in * dt, 0.f, std::min(pen, most / k));
                const float want = Clamp(k * q.press + c * in, 0.f, most);
                q.force += (want - q.force) * 0.75f;
                Vec3 f = out * -q.force;
                const Vec3 slide = v - out * in;
                const float speed = Length(slide);
                if (speed > 1e-3f) f += slide * (-std::min(0.45f * q.force, 0.2f * felt * share * speed / dt) / speed);
                BackForce += f;
                BackMoment += Cross(p - B[body].com, f);
                Push(body, f, p);

                // The ground takes the print of the steel: packed, and what does not pack is pushed out to the sides.
                if (((Steps + uint32_t(index)) & 1u) != 0 || rock) continue;
                if (q.force > 300.f) T.Compact(p, radius, q.force / area, 2.f * dt);
                float over = in > 0.01f ? pen - 0.03f - q.press : 0.f;
                for (float pressure = strength; over > 0.f && pressure < 5.f * strength; pressure *= 2.f) over -= T.Compact(p, radius, pressure, 0.25f);
            }
        }
    }
    BackTouching += (float(touching) - BackTouching) * (float(touching) > BackTouching ? 0.3f : 0.02f);
}
} // namespace veh
} // namespace terra
