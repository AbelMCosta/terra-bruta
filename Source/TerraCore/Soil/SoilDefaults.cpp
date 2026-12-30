// The one place with material numbers. Bekker constants follow the published LLL/WES tables (Wong, Theory of Ground
// Vehicles); densities, swell, shrinkage and permeability are typical earthmoving handbook values.
#include "SoilModel.h"

namespace terra
{
namespace
{
void Grains(SoilMaterial& m, std::initializer_list<float> v)
{
    int i = 0;
    for (float f : v) { m.grain[i / 4][i % 4] = f; ++i; }
    // One row given: the same whatever the moisture.
    if (v.size() == 4) for (int k = 4; k < 12; ++k) m.grain[k / 4][k % 4] = m.grain[0][k % 4];
}
void Three(float (&to)[3], float a, float b, float c) { to[0] = a; to[1] = b; to[2] = c; }

SoilMaterial Sand()
{
    SoilMaterial m;
    m.density = 1650.f; m.swell = 1.12f; m.shrink = 0.95f; m.permeability = 1.2e-4f;
    m.cohesion = 300.f; m.wetCohesion = 0.10f; m.dampCohesion = 2200.f;
    m.friction = 34.f; m.wetFriction = 0.85f; m.repose = 33.f; m.wetRepose = 0.65f; m.dampRepose = 0.18f;
    m.restMoisture = 0.10f; m.dryingTime = 200.f; m.capillarity = 0.35f;
    m.crushStrength = 1350.f;
    m.bekkerKc = 0.99f; m.bekkerKphi = 1528.f; m.bekkerN = 1.10f; m.wetBekker = 0.60f; m.shearK = 0.025f; m.wetShearK = 0.776f;
    m.hardness = 0.03f; m.stickiness = 0.f; m.granular = true; m.breaksInto = ESoil::Sand; m.bootDry = 0.70f; m.bootWet = 0.75f;
    Grains(m, {0.00f, 0.00f, 0.02f, 0.98f, 0.03f, 0.14f, 0.23f, 0.60f, 0.00f, 0.02f, 0.08f, 0.90f});
    m.grainFilm = 0.12f; Three(m.splitSpeed, 0.4f, 0.9f, 0.6f); Three(m.bounce, 0.f, 0.f, 0.f);
    return m;
}
SoilMaterial Clay()
{
    SoilMaterial m;
    m.density = 1850.f; m.swell = 1.32f; m.shrink = 0.90f; m.permeability = 1.5e-8f;
    m.cohesion = 42000.f; m.wetCohesion = 0.14f; m.dampCohesion = 0.f;
    m.friction = 23.f; m.wetFriction = 0.45f; m.repose = 39.f; m.wetRepose = 0.42f;
    m.restMoisture = 0.32f; m.dryingTime = 1500.f;
    m.crushStrength = 93750.f;
    m.bekkerKc = 13.2f; m.bekkerKphi = 692.f; m.bekkerN = 0.50f; m.wetBekker = 0.20f; m.shearK = 0.010f; m.wetShearK = 0.60f;
    m.hardness = 0.25f; m.stickiness = 1.f; m.breaksInto = ESoil::Clay; m.bootDry = 1.00f; m.bootWet = 0.32f;
    Grains(m, {0.28f, 0.36f, 0.21f, 0.15f, 0.45f, 0.34f, 0.14f, 0.07f, 0.66f, 0.25f, 0.07f, 0.02f});
    Three(m.splitSpeed, 2.0f, 4.5f, 10.f); Three(m.bounce, 0.22f, 0.08f, 0.f); // brittle when dry, plastic when wet
    return m;
}
SoilMaterial Gravel()
{
    SoilMaterial m;
    m.density = 1950.f; m.swell = 1.13f; m.shrink = 0.97f; m.permeability = 2e-3f;
    m.cohesion = 500.f; m.wetCohesion = 1.f; m.dampCohesion = 300.f;
    m.friction = 39.f; m.wetFriction = 0.95f; m.repose = 37.f; m.wetRepose = 0.92f;
    m.restMoisture = 0.08f; m.dryingTime = 120.f; m.capillarity = 0.35f; m.packWetLoss = 0.1f;
    m.crushStrength = 21600.f;
    m.bekkerKc = 10.f; m.bekkerKphi = 5500.f; m.bekkerN = 1.15f; m.wetBekker = 0.90f; m.shearK = 0.018f; m.wetShearK = 0.704f;
    m.hardness = 0.12f; m.stickiness = 0.f; m.flow = 0.8f; m.granular = true; m.breaksInto = ESoil::Gravel; m.bootDry = 0.80f; m.bootWet = 0.70f;
    Grains(m, {0.03f, 0.35f, 0.52f, 0.10f});
    Three(m.splitSpeed, 14.f, 14.f, 14.f); Three(m.bounce, 0.35f, 0.35f, 0.35f);
    return m;
}
// Angular pieces of all sizes from broken rock: they interlock, so it stands steeper and carries more than gravel.
SoilMaterial Rubble()
{
    SoilMaterial m = Gravel();
    m.density = 2050.f; m.swell = 1.15f; m.shrink = 0.95f; m.permeability = 1e-2f;
    m.cohesion = 800.f; m.dampCohesion = 0.f; m.friction = 42.f; m.repose = 40.f; m.wetFriction = 0.97f; m.wetRepose = 0.96f; m.dampRepose = 0.f;
    m.restMoisture = 0.05f; m.dryingTime = 90.f; m.capillarity = 0.1f;
    m.crushStrength = 135000.f;
    m.bekkerKc = 14.f; m.bekkerKphi = 7500.f; m.wetBekker = 0.95f; m.shearK = 0.022f; m.wetShearK = 0.56f;
    m.hardness = 0.30f; m.flow = 0.7f; m.breaksInto = ESoil::Rubble; m.bootDry = 0.85f; m.bootWet = 0.70f;
    Grains(m, {0.40f, 0.35f, 0.17f, 0.08f});
    Three(m.splitSpeed, 16.f, 16.f, 16.f); Three(m.bounce, 0.36f, 0.36f, 0.36f);
    return m;
}
SoilMaterial Mud()
{
    SoilMaterial m;
    m.density = 1650.f; m.swell = 1.20f; m.shrink = 0.92f; m.permeability = 1e-7f;
    m.cohesion = 9000.f; m.wetCohesion = 0.10f; m.dampCohesion = 0.f;
    m.friction = 27.f; m.wetFriction = 0.228f; m.repose = 30.f; m.wetRepose = 0.22f;
    m.restMoisture = 0.60f; m.dryingTime = 1800.f;
    m.crushStrength = 600.f;
    m.bekkerKc = 6.f; m.bekkerKphi = 900.f; m.bekkerN = 0.70f; m.wetBekker = 0.09f; m.shearK = 0.045f; m.wetShearK = 0.784f;
    m.hardness = 0.02f; m.stickiness = 0.8f; m.breaksInto = ESoil::Mud; m.bootDry = 0.55f; m.bootWet = 0.30f;
    Grains(m, {0.15f, 0.30f, 0.30f, 0.25f, 0.12f, 0.22f, 0.22f, 0.44f, 0.04f, 0.10f, 0.16f, 0.70f});
    Three(m.splitSpeed, 1.5f, 3.0f, 30.f); Three(m.bounce, 0.05f, 0.f, 0.f);
    return m;
}
SoilMaterial Bedrock()
{
    SoilMaterial m;
    m.density = 2600.f; m.swell = 1.50f; m.shrink = 1.f; m.permeability = 1e-9f;
    m.cohesion = 4.0e6f; m.wetCohesion = 1.f; m.dampCohesion = 0.f;
    m.friction = 48.f; m.wetFriction = 1.f; m.repose = 40.f; m.wetRepose = 1.f;
    m.restMoisture = 0.05f; m.dryingTime = 90.f;
    m.crushStrength = 1.5e6f;
    m.bekkerKc = 1000.f; m.bekkerKphi = 1.0e6f; m.bekkerN = 1.f; m.wetBekker = 1.f; m.shearK = 0.004f; m.wetShearK = 0.f;
    m.hardness = 1.f; m.stickiness = 0.f; m.flow = 0.8f; m.breaksInto = ESoil::Rubble; m.bootDry = 1.10f; m.bootWet = 0.75f;
    Grains(m, {0.45f, 0.30f, 0.15f, 0.10f});
    Three(m.splitSpeed, 16.f, 16.f, 16.f); Three(m.bounce, 0.38f, 0.38f, 0.38f);
    return m;
}
SoilMaterial Ore(ESoil self, float density, float cohesion, float friction, float kc, float kphi, float hardness, float crush)
{
    SoilMaterial m;
    m.density = density; m.swell = 1.45f; m.shrink = 1.f; m.permeability = 1e-7f;
    m.cohesion = cohesion; m.wetCohesion = 1.f; m.dampCohesion = 0.f;
    m.friction = friction; m.wetFriction = 0.98f; m.repose = 38.f; m.wetRepose = 0.95f;
    m.restMoisture = 0.10f; m.dryingTime = 200.f;
    m.crushStrength = crush;
    m.bekkerKc = kc; m.bekkerKphi = kphi; m.bekkerN = 1.f; m.wetBekker = 0.95f; m.shearK = 0.008f; m.wetShearK = 0.8f * (1.f - hardness);
    m.hardness = hardness; m.stickiness = 0.f; m.flow = 0.8f; m.breaksInto = self;
    Grains(m, {0.35f, 0.35f, 0.20f, 0.10f});
    Three(m.splitSpeed, 14.f, 14.f, 14.f); Three(m.bounce, 0.35f, 0.35f, 0.35f);
    return m;
}
} // namespace

SoilModel DefaultSoilModel()
{
    SoilModel r;
    const auto at = [&r](ESoil s) -> SoilMaterial& { return r.material[static_cast<int>(s)]; };
    at(ESoil::Topsoil) = SoilMaterial();
    at(ESoil::Sand) = Sand();
    at(ESoil::Clay) = Clay();
    at(ESoil::Gravel) = Gravel();
    at(ESoil::Rubble) = Rubble();
    at(ESoil::Mud) = Mud();
    at(ESoil::Bedrock) = Bedrock();
    SoilMaterial& coal = at(ESoil::CoalOre) = Ore(ESoil::CoalOre, 1350.f, 90000.f, 36.f, 40.f, 9000.f, 0.50f, 375000.f);
    coal.swell = 1.35f; coal.permeability = 1e-6f; coal.wetCohesion = 0.90f; coal.wetFriction = 0.95f; coal.repose = 37.f; coal.wetRepose = 0.92f;
    coal.wetBekker = 0.90f; coal.shearK = 0.015f; coal.restMoisture = 0.15f; coal.dryingTime = 500.f;
    Grains(coal, {0.20f, 0.35f, 0.30f, 0.15f});
    Three(coal.splitSpeed, 3.5f, 3.5f, 3.5f); Three(coal.bounce, 0.25f, 0.25f, 0.25f);
    at(ESoil::IronOre) = Ore(ESoil::IronOre, 3300.f, 9.0e5f, 42.f, 200.f, 80000.f, 0.85f, 1083750.f);
    Three(at(ESoil::IronOre).splitSpeed, 16.f, 16.f, 16.f);
    at(ESoil::CopperOre) = Ore(ESoil::CopperOre, 2800.f, 7.0e5f, 41.f, 160.f, 60000.f, 0.78f, 912600.f);
    at(ESoil::GoldOre) = Ore(ESoil::GoldOre, 2700.f, 6.0e5f, 41.f, 160.f, 60000.f, 0.74f, 821400.f);
    Grains(at(ESoil::GoldOre), {0.30f, 0.35f, 0.23f, 0.12f});

    const auto when = [&r](ESoilCondition c) -> SoilState& { return r.condition[static_cast<int>(c)]; };
    when(ESoilCondition::DryEarth) = {ESoil::Topsoil, 0.08f, 0.45f};
    when(ESoilCondition::WetEarth) = {ESoil::Topsoil, 0.65f, 0.45f};
    when(ESoilCondition::Clay) = {ESoil::Clay, 0.30f, 0.50f};
    when(ESoilCondition::Sand) = {ESoil::Sand, 0.05f, 0.30f};
    when(ESoilCondition::Gravel) = {ESoil::Gravel, 0.06f, 0.40f};
    when(ESoilCondition::Rubble) = {ESoil::Rubble, 0.05f, 0.30f};
    when(ESoilCondition::Mud) = {ESoil::Mud, 0.90f, 0.10f};
    when(ESoilCondition::PackedEarth) = {ESoil::Topsoil, 0.20f, 0.95f};
    return r;
}
} // namespace terra