// Soil-tool and soil-wheel forces: Bekker-Wong, Janosi-Hanamoto, Reece/McKyes.
#include "IPhysics.h"
#include "Soil/SoilModel.h"

namespace terra
{
TractionOutput ComputeTraction(const TractionInput& in)
{
    TractionOutput out;
    const TerrainSample& g = in.ground;
    // Deep water carries part of the machine (hull and tyres displace water).
    const float load = in.normalLoad * (1.f - 0.35f * Smooth01((g.waterDepth - 0.3f) / 1.2f));
    if (!(load > 1.f)) return out;
    const float b = std::max(in.width, 0.03f), l = std::max(in.length, 0.03f), area = b * l;
    const float lug = Clamp(in.lugFactor, 0.5f, 2.5f);
    const float comp = Clamp(g.compaction, 0.f, 1.f);
    const float moist = Clamp(g.moisture + (g.waterDepth > 0.02f ? 0.3f : 0.f), 0.f, 1.f);
    const SoilProps s = GetSoilProps(g.soil, moist);
    const SoilResponse now = EvaluateSoil(g.soil, moist, comp);
    const bool rock = s.hardness > 0.8f && g.looseDepth < 0.05f;

    // --- Pressure-sinkage: p = (kc / b + kphi) z^n, in kPa. Compacted soil is much stiffer. ---
    const float stiff = std::max(1.f, (s.bekkerKc / b + s.bekkerKphi) * now.stiffness);
    const float n = Clamp(s.bekkerN, 0.3f, 2.f);
    const float pressure = load / area * 0.001f;

    // --- Slip. The reference speed keeps the force finite and smooth at rest; it grows with the
    // stiffness of the shear curve so that explicit integration at 1/120 s stays stable. ---
    const float K = std::max(0.002f, s.shearK * now.slip) * (rock ? 0.4f : 1.f);
    const float v0 = std::max(0.4f, 0.08f * 0.5f * l / K);
    const float ref = std::max(v0, std::max(std::fabs(in.surfaceSpeed), std::fabs(in.forwardSpeed)));
    const float sx = (in.surfaceSpeed - in.forwardSpeed) / ref;
    const float sy = -in.lateralSpeed / ref;
    const float slip = std::sqrt(sx * sx + sy * sy);
    out.slip = Clamp(sx, -1.f, 1.f);

    // Slip digs the running gear in (slip sinkage), lugs more than smooth treads.
    float z = rock ? 0.f : std::pow(pressure / stiff, 1.f / n);
    z *= 1.f + 0.4f * std::min(slip, 1.f) * lug;
    z = std::min(z, 0.8f);
    out.sinkage = z;

    // --- Shear strength of the contact: H = A c + W tan(phi). ---
    float peak;
    if (rock)
    {
        // Rubber grips rock better than steel does.
        peak = load * Lerp(0.8f, 0.55f, Clamp((lug - 1.f) / 0.8f, 0.f, 1.f)) * (1.f - 0.25f * Clamp(g.moisture, 0.f, 1.f));
    }
    else
    {
        // Smooth treads use only part of the soil strength; lugs and grousers cut into it.
        const float engage = Clamp(0.72f + 0.35f * (lug - 1.f), 0.5f, 1.1f);
        peak = (std::min(area * now.cohesion, 0.6f * load) + load * std::tan(std::max(now.friction, 0.02f))) * engage;
        peak *= 1.f - 0.12f * Clamp(g.grass, 0.f, 1.f) * Clamp(g.moisture, 0.f, 1.f); // wet grass
    }

    // --- Janosi-Hanamoto averaged over the contact length: shear displacement grows as slip * x. ---
    if (slip > 1e-6f)
    {
        const float u = slip * l / K;
        const float developed = u < 0.02f ? 0.5f * u : 1.f - (1.f - std::exp(-u)) / u;
        // Friction ellipse: treads hold slightly less sideways.
        const float f = peak * developed / slip;
        out.longitudinal = f * sx;
        out.lateral = f * sy * 0.9f;
    }

    // --- Motion resistance: soil compacted into the rut, soil bulldozed ahead, tyre losses, water. ---
    const float zc = std::min(z, l); // geometry: a wheel cannot plough deeper than its contact
    float r = 0.012f * load + b * stiff * 1000.f * std::pow(zc, n + 1.f) / (n + 1.f);
    if (!rock && z > 0.02f)
    {
        const float kp = std::pow(std::tan(kPi * 0.25f + 0.5f * s.frictionAngle), 2.f);
        const float wall = 0.5f * s.density * kGravity * zc * zc * kp + 2.f * s.cohesion * 0.3f * zc * std::sqrt(kp);
        r += b * wall * Smooth01((z - 0.02f) / 0.15f) * 0.5f;
    }
    r = std::min(r, 0.7f * load);
    const float v = std::fabs(in.forwardSpeed);
    r += 0.5f * 1000.f * 0.9f * b * std::min(g.waterDepth, 1.f) * v * v;
    // Fades out at rest: multiply by -sign(speed) without chattering.
    out.rolling = r * std::min(1.f, v / 0.15f);
    return out;
}

float ComputeCuttingForce(const EdgeResult& cut, float edgeWidth, float rakeAngle, float speed)
{
    const float w = std::max(edgeWidth, 0.05f);
    const float d = std::max(cut.cutDepth, 0.f), q = std::max(cut.surcharge, 0.f);
    const SoilProps s = GetSoilProps(cut.soil, Clamp(cut.moisture, 0.f, 1.f));
    // An edge on rock it cannot cut: steel against stone stops the machine.
    if (cut.blockedByRock) return w * (std::max(d, 0.02f) * 4.0e6f + 20000.f);

    const float phi = Clamp(s.frictionAngle, 0.05f, 0.85f);
    const float delta = 0.66f * phi;                       // soil on steel
    const float alpha = Clamp(rakeAngle, 0.35f, 2.2f);     // from the horizontal, pi/2 = vertical face
    const float gamma = s.density * kGravity, loose = gamma / std::max(1.f, s.swell);
    const float cota = 1.f / std::tan(alpha), ad = alpha + delta;
    const float ca = 0.4f * s.cohesion;
    float force = 0.f;
    if (d > 1e-4f)
    {
        // McKyes: the soil fails along the plane (angle beta) that needs the least force.
        float best = 1e30f;
        for (float beta = 0.26f; beta < 1.05f; beta += 0.06f)
        {
            const float cotb = 1.f / std::tan(beta), cotbp = 1.f / std::tan(beta + phi);
            const float den = std::cos(ad) + std::sin(ad) * cotbp;
            if (den < 0.05f) continue;
            const float wedge = std::max(0.2f, cota + cotb);
            const float p = (0.5f * gamma * d * d * wedge + loose * q * d * wedge +
                             s.cohesion * d * (1.f + cotb * cotbp) + ca * d * std::max(0.f, 1.f - cota * cotbp) +
                             s.density * speed * speed * d * (std::tan(beta) + cotbp) / std::max(0.3f, 1.f + std::tan(beta) * cota)) / den;
            if (p > 0.f) best = std::min(best, p);
        }
        if (best < 1e29f)
        {
            // Side crescents: narrow teeth break out more soil than their own width.
            const float side = 1.f + std::min(2.f, 0.6f * d / w);
            force = best * std::max(0.3f, std::sin(std::min(ad, 2.6f))) * w * side;
        }
        // Rock-like ground (ore, dense gravel) must also be crushed by the edge.
        force += s.crushStrength * w * std::min(d, 0.3f);
    }
    // The heap in front slides over the ground: triangular prism at the angle of repose.
    const float heap = loose * q * q * 0.5f / std::tan(std::max(0.3f, s.reposeAngle)) * w;
    force += heap * std::tan(phi);
    return force;
}
} // namespace terra
