#include "SoilModel.h"

#include <atomic>
#include <initializer_list>

namespace terra
{
namespace
{
constexpr float kDeg = kPi / 180.f;
std::atomic<int> users{0}, version{0};

SoilModel& Current()
{
    static SoilModel m = DefaultSoilModel();
    return m;
}
const SoilMaterial& Of(ESoil soil)
{
    const int s = static_cast<int>(soil);
    return Current().material[s < kSoilCount ? s : 0];
}
// Strength is nearly flat up to the plastic limit, then drops quickly towards saturation.
float Wet(const SoilMaterial& r, float m) { return Smooth01((m - r.plasticLimit) / (1.f - r.plasticLimit)); }
float Damp(const SoilMaterial& r, float m)
{
    return m < r.dampPeak ? Smooth01(m / r.dampPeak) : 1.f - Smooth01((m - r.dampPeak) / (r.dampEnd - r.dampPeak));
}
} // namespace

const SoilModel& GetSoilModel() { return Current(); }
int SoilModelVersion() { return version.load(); }

SoilModelUse::SoilModelUse() { ++users; }
SoilModelUse::~SoilModelUse() { --users; }

bool SetSoilModel(const SoilModel& model, std::string* why)
{
    if (users.load() > 0)
    {
        if (why) *why = "a terrain is using the current materials";
        return false;
    }
    if (!CheckSoilModel(model, why)) return false;
    Current() = model;
    ++version;
    return true;
}

bool CheckSoilModel(const SoilModel& model, std::string* why)
{
    std::string at, bad;
    const auto need = [&](bool ok, const char* what) { if (!ok && bad.empty()) bad = at + what; };
    const auto in = [](float v, float lo, float hi) { return v >= lo && v <= hi; }; // false for NaN
    for (int s = 0; s < kSoilCount; ++s)
    {
        const SoilMaterial& m = model.material[s];
        at = "material " + std::to_string(s) + ": ";
        need(in(m.density, 300.f, 8000.f), "density out of range");
        need(in(m.swell, 1.f, 3.f), "swell must be 1 to 3");
        need(in(m.shrink, 0.5f, m.swell), "shrink must be 0.5 to swell");
        need(in(m.permeability, 1e-12f, 1.f), "permeability out of range");
        need(in(m.cohesion, 0.f, 1e8f) && in(m.dampCohesion, 0.f, 1e6f), "cohesion out of range");
        need(in(m.friction, 1.f, 60.f) && in(m.repose, 5.f, 60.f), "friction or angle of repose out of range");
        for (float f : {m.wetCohesion, m.wetFriction, m.wetRepose, m.wetBekker}) need(in(f, 0.01f, 1.f), "a wet factor must be 0.01 to 1");
        need(in(m.dampRepose, 0.f, 0.5f) && m.repose * (1.f + m.dampRepose) < 75.f, "dampRepose out of range");
        need(in(m.plasticLimit, 0.f, 0.95f) && in(m.dampPeak, 0.01f, 0.95f) && in(m.dampEnd, m.dampPeak + 0.01f, 1.f), "moisture limits out of order");
        need(in(m.restMoisture, 0.f, 1.f) && in(m.dryingTime, 1.f, 1e6f) && in(m.capillarity, 0.f, 1.f), "drying values out of range");
        need(m.cohesionLoose >= 0.f && in(m.cohesionDense, m.cohesionLoose, 100.f), "compaction must not lower cohesion");
        need(m.frictionLoose > -m.friction && in(m.frictionDense, m.frictionLoose, 30.f), "compaction must not lower friction");
        need(m.stiffLoose > 0.f && in(m.stiffDense, m.stiffLoose, 1000.f), "compaction must not lower stiffness");
        need(m.slipDense > 0.f && in(m.slipLoose, m.slipDense, 100.f), "compaction must not lengthen the shear curve");
        need(in(m.packPressure, 100.f, 1e8f) && in(m.packWetLoss, 0.f, 1.f), "packing values out of range");
        need(in(m.penetrationNc, 0.f, 1000.f) && in(m.penetrationNq, 0.f, 10000.f) && in(m.penetrationDense, 0.f, 100.f) && in(m.crushStrength, 0.f, 1e9f), "penetration values out of range");
        need(in(m.rutDense, 0.f, 100.f) && in(m.rutWet, 0.f, 1.f), "rut values out of range");
        need(in(m.bekkerKc, 0.f, 1e6f) && in(m.bekkerKphi, 1.f, 1e8f) && in(m.bekkerN, 0.1f, 3.f) && in(m.shearK, 1e-4f, 1.f) && in(m.wetShearK, 0.f, 10.f), "wheel values out of range");
        need(in(m.hardness, 0.f, 1.f) && in(m.stickiness, 0.f, 1.f) && in(m.flow, 0.05f, 1.f) && in(m.bootDry, 0.05f, 2.f) && in(m.bootWet, 0.05f, 2.f), "a share is out of range");
        need(static_cast<int>(m.breaksInto) < kSoilCount && m.breaksInto != ESoil::Bedrock, "breaksInto is not a loose material");
        for (const auto& row : m.grain)
        {
            float sum = 0.f;
            for (float f : row) { need(in(f, 0.f, 1.f), "a grain share is not 0 to 1"); sum += f; }
            need(in(sum, 0.999f, 1.001f), "grain shares do not add up to 1");
        }
        need(in(m.grainFilm, 0.f, 0.39f), "grainFilm out of range");
        for (float f : m.splitSpeed) need(in(f, 0.05f, 1000.f), "splitSpeed out of range");
        for (float f : m.bounce) need(in(f, 0.f, 0.95f), "bounce out of range");
    }
    at = "rules: ";
    const SoilGlobals& g = model.globals;
    need(in(g.rockHardness, 0.05f, 1.f) && in(g.fractureEnergy, 1e3f, 1e10f) && in(g.tearEnergy, 1e3f, 1e10f) && in(g.tearDense, 0.f, 100.f) && in(g.tearCohesion, 1.f, 1e8f)
         && in(g.maxFriction, 10.f, 80.f) && in(g.toolDense, 0.f, 10.f) && in(g.toolLoosest, 0.01f, 1.f) && in(g.toolDensest, 1.f, 10.f), "value out of range");
    need(model.material[static_cast<int>(ESoil::Bedrock)].hardness >= g.rockHardness, "bedrock must count as rock");
    need(in(model.wetFrom, 0.f, 1.f) && in(model.packedFrom, 0.f, 1.f), "names of the conditions out of range");
    for (const SoilState& c : model.condition) need(static_cast<int>(c.soil) < kSoilCount && in(c.moisture, 0.f, 1.f) && in(c.compaction, 0.f, 1.f), "condition out of range");
    if (why) *why = bad;
    return bad.empty();
}

SoilProps GetSoilProps(ESoil soil, float moisture)
{
    const SoilMaterial& r = Of(soil);
    const float m = Clamp(moisture, 0.f, 1.f), wet = Wet(r, m), damp = Damp(r, m);
    SoilProps p;
    p.density = r.density;
    p.swell = r.swell;
    p.permeability = r.permeability;
    p.hardness = r.hardness;
    p.crushStrength = r.crushStrength;
    p.cohesion = r.cohesion * Lerp(1.f, r.wetCohesion, wet) + r.dampCohesion * damp;
    p.frictionAngle = r.friction * kDeg * Lerp(1.f, r.wetFriction, wet);
    p.reposeAngle = r.repose * kDeg * Lerp(1.f, r.wetRepose, wet) * (1.f + r.dampRepose * damp);
    const float k = Lerp(1.f, r.wetBekker, wet);
    p.bekkerKc = r.bekkerKc * k;
    p.bekkerKphi = r.bekkerKphi * k;
    p.bekkerN = r.bekkerN;
    p.shearK = r.shearK * (1.f + r.wetShearK * wet);
    return p;
}

float SoilVolumeFactor(ESoil soil, float compaction)
{
    const SoilMaterial& r = Of(soil);
    return Lerp(r.swell, r.shrink, Clamp(compaction, 0.f, 1.f));
}

float NaturalCompaction(ESoil soil)
{
    const SoilMaterial& r = Of(soil);
    return r.swell - r.shrink > 1e-4f ? Clamp((r.swell - 1.f) / (r.swell - r.shrink), 0.f, 1.f) : 1.f;
}

float PackedCompaction(ESoil soil, float moisture, float pressurePa)
{
    const SoilMaterial& r = Of(soil);
    return (1.f - std::exp(-std::max(0.f, pressurePa) / r.packPressure)) * (1.f - r.packWetLoss * Wet(r, Clamp(moisture, 0.f, 1.f)));
}

SoilResponse EvaluateSoil(ESoil soil, float moisture, float compaction)
{
    const SoilMaterial& r = Of(soil);
    const SoilProps p = GetSoilProps(soil, moisture);
    const float c = Clamp(compaction, 0.f, 1.f), dense = 1.f + r.penetrationDense * c * c;
    SoilResponse o;
    o.density = r.density / SoilVolumeFactor(soil, c);
    o.cohesion = p.cohesion * Lerp(r.cohesionLoose, r.cohesionDense, c);
    o.friction = Clamp(p.frictionAngle + Lerp(r.frictionLoose, r.frictionDense, c) * kDeg, 0.f, Current().globals.maxFriction * kDeg);
    o.repose = p.reposeAngle;
    o.stiffness = Lerp(r.stiffLoose, r.stiffDense, c);
    o.slip = Lerp(r.slipLoose, r.slipDense, c);
    o.penetration0 = r.penetrationNc * p.cohesion * dense;
    o.penetrationZ = r.penetrationNq * r.density * kGravity * dense;
    o.crush = r.crushStrength;
    return o;
}

bool SoilConditionOf(ESoil soil, float moisture, float compaction, ESoilCondition& out)
{
    const SoilModel& m = Current();
    switch (soil)
    {
    case ESoil::Topsoil: out = moisture >= m.wetFrom ? ESoilCondition::WetEarth : (compaction >= m.packedFrom ? ESoilCondition::PackedEarth : ESoilCondition::DryEarth); return true;
    case ESoil::Clay: out = ESoilCondition::Clay; return true;
    case ESoil::Sand: out = ESoilCondition::Sand; return true;
    case ESoil::Gravel: out = ESoilCondition::Gravel; return true;
    case ESoil::Rubble: out = ESoilCondition::Rubble; return true;
    case ESoil::Mud: out = ESoilCondition::Mud; return true;
    default: return false;
    }
}

float SoilLoad::Mass() const
{
    float kg = 0.f;
    for (int i = 0; i < kSoilCount; ++i) kg += volume[i] * Of(static_cast<ESoil>(i)).density / Of(static_cast<ESoil>(i)).swell;
    return kg;
}
} // namespace terra