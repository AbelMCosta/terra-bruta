// The material engine: what each soil is made of and how strong it is in the state it is in.
// Every number lives in a SoilMaterial. The defaults below are those of earth, the other materials are in SoilDefaults.cpp; the game replaces them
// with the Data Assets in /Game/Terra/Soils before the world is created.
//
// Dry, wet and compacted earth are not separate materials but states of the same earth: rain and rollers move it from
// one to the other and its mass stays. Fragmented rock is a material of its own, because broken rock never heals.
#pragma once

#include "ITerrain.h"

#include <string>

namespace terra
{
// Configurable properties of one material. Angles in degrees here, because people edit them.
struct SoilMaterial
{
    // Density and volume. Volumes are relative to undisturbed ("bank") material of the same mass.
    float density = 1500.f;      // kg/m3, undisturbed
    float swell = 1.25f;         // volume once dug, >= 1
    float shrink = 0.9f;         // volume at full compaction; above 1 for rock, which never packs back together
    float permeability = 8e-6f;  // m/s

    // Shear strength: tau = cohesion + normal pressure * tan(friction).
    float cohesion = 9000.f;     // Pa, dry
    float wetCohesion = 0.22f;   // factor when saturated
    float dampCohesion = 1000.f; // Pa added by water films, most at dampPeak
    float friction = 31.f;       // deg, dry
    float wetFriction = 0.62f;   // factor when saturated
    float repose = 36.f;         // deg, loose and dry
    float wetRepose = 0.55f;     // factor when saturated
    float dampRepose = 0.04f;    // steeper by this share when damp

    // Water content (0..1 of saturation) at which the strength changes.
    float plasticLimit = 0.25f;  // softens from here to saturation
    float dampPeak = 0.35f;      // strongest water films
    float dampEnd = 0.95f;       // films drowned
    float restMoisture = 0.28f;  // what it holds between rains
    float dryingTime = 700.f;    // s of play down to restMoisture
    float capillarity = 1.f;     // how much ground water it lifts, 0..1

    // Compaction: factors (friction: degrees added) when loose and at full compaction.
    float cohesionLoose = 0.7f, cohesionDense = 1.8f;
    float frictionLoose = -1.2032f, frictionDense = 2.8075f;
    float stiffLoose = 0.6f, stiffDense = 5.f;
    float slipLoose = 1.3f, slipDense = 0.5f;
    float packPressure = 90000.f; // Pa that brings it to 63 % of full compaction
    float packWetLoss = 0.6f;     // share of compaction lost when saturated: water has to leave first

    // Resistance to penetration, Pa at depth z: (nc * cohesion + nq * density * g * z) * (1 + dense * compaction^2) + crush.
    float penetrationNc = 6.f, penetrationNq = 25.f, penetrationDense = 3.f;
    float crushStrength = 15000.f; // Pa, to crush the grains themselves

    // Ruts under a wheel: stiffer by 1 + rutDense * compaction^2, of which water takes away the share rutWet.
    float rutDense = 4.f, rutWet = 0.7f;

    // Wheels: Bekker pressure-sinkage (kN, m) and Janosi-Hanamoto shear.
    float bekkerKc = 5.3f, bekkerKphi = 1050.f, bekkerN = 0.7f;
    float wetBekker = 0.3f;      // factor when saturated
    float shearK = 0.02f;        // m
    float wetShearK = 0.72f;     // longer by this share when saturated

    // How it breaks and behaves in heaps.
    float hardness = 0.1f;       // 0 loose .. 1; from SoilGlobals::rockHardness on only rock tools cut it
    float stickiness = 0.35f;    // 0..1, clings to steel when moist
    float flow = 1.f;            // how easily it runs out of a bucket or bed, 0..1
    float bootDry = 0.95f, bootWet = 0.5f; // friction of a work boot
    bool granular = false;       // grains without binder: faces run instead of breaking off in slabs
    ESoil breaksInto = ESoil::Topsoil; // what a rock tool makes of it; itself = keeps its kind
    float grain[3][4] = {{0.05f, 0.20f, 0.35f, 0.40f}, {0.12f, 0.33f, 0.36f, 0.19f}, {0.25f, 0.37f, 0.25f, 0.13f}};
                                 // mass shares of clods, lumps, crumbs, fines at moisture 0, 0.4 and 1
    float grainFilm = 0.f;       // moisture below which no films hold grains together
    float splitSpeed[3] = {1.3f, 2.3f, 3.6f}; // m/s that breaks a 10 cm clod, at moisture 0, 0.4 and 1
    float bounce[3] = {0.12f, 0.06f, 0.f};    // restitution, same moistures
};

// Rules that are the same for every material.
struct SoilGlobals
{
    float rockHardness = 0.65f;      // from here on only rock tools and hammers remove it
    float fractureEnergy = 3.0e6f;   // J/m3 at hardness 1
    float tearEnergy = 4.0e6f;       // J/m3 a spinning wheel needs in loose soil
    float tearDense = 6.f;           // times (1 + this * compaction^2)
    float tearCohesion = 25000.f;    // Pa that adds one whole tearEnergy
    float maxFriction = 48.7014f;    // deg, no contact shears better
    float toolDense = 1.3f;          // cutting force: 1 + this * (compaction - 0.5), between the two limits
    float toolLoosest = 0.6f, toolDensest = 1.7f;
};

// The eight conditions players know by name. Several are the same material in another state.
enum class ESoilCondition : uint8_t { DryEarth, WetEarth, Clay, Sand, Gravel, Rubble, Mud, PackedEarth, Count };
constexpr int kSoilConditionCount = static_cast<int>(ESoilCondition::Count);
struct SoilState { ESoil soil = ESoil::Topsoil; float moisture = 0.f, compaction = 0.f; };

struct SoilModel
{
    SoilMaterial material[kSoilCount];
    SoilGlobals globals;
    SoilState condition[kSoilConditionCount]; // a typical example of each
    float wetFrom = 0.45f;                    // earth is called wet from this moisture on
    float packedFrom = 0.75f;                 // and compacted from this compaction on
};

// One material in one state. Everything that depends on water or compaction is worked out here, once.
struct SoilResponse
{
    float density = 0.f;          // kg/m3 as it lies: loose, natural or compacted
    float cohesion = 0.f;         // Pa
    float friction = 0.f;         // rad
    float repose = 0.f;           // rad
    float stiffness = 1.f;        // factor on the Bekker constants
    float slip = 1.f;             // factor on shearK
    float penetration0 = 0.f;     // Pa at the surface
    float penetrationZ = 0.f;     // Pa more per metre of depth
    float crush = 0.f;            // Pa, to crush the grains
    float ShearStrength(float normalPa) const { return cohesion + std::max(0.f, normalPa) * std::tan(friction); }
    float Bearing(float depth) const { return penetration0 + penetrationZ * std::max(0.f, depth); } // pushing soil aside
    float Penetration(float depth) const { return Bearing(depth) + crush; }                         // a cone or tooth
};

TERRACORE_API SoilModel DefaultSoilModel();
TERRACORE_API const SoilModel& GetSoilModel();
TERRACORE_API int SoilModelVersion(); // goes up with every change
// Refused, with the reason, if a value makes no physical sense or a terrain exists: changing the material under a
// running world would create or destroy mass. Game thread, before CreateTerrain.
TERRACORE_API bool SetSoilModel(const SoilModel& model, std::string* why = nullptr);
TERRACORE_API bool CheckSoilModel(const SoilModel& model, std::string* why = nullptr);

TERRACORE_API SoilResponse EvaluateSoil(ESoil soil, float moisture, float compaction);
inline SoilResponse EvaluateSoil(const SoilState& s) { return EvaluateSoil(s.soil, s.moisture, s.compaction); }
// Volume of one bank m3 at this compaction: swell when loose, shrink when fully compacted.
TERRACORE_API float SoilVolumeFactor(ESoil soil, float compaction);
// Compaction at which the material takes exactly its undisturbed volume.
TERRACORE_API float NaturalCompaction(ESoil soil);
// Compaction reached under a pressure held for long enough.
TERRACORE_API float PackedCompaction(ESoil soil, float moisture, float pressurePa);
// What to call it. False for bedrock and ores, which are none of the eight.
TERRACORE_API bool SoilConditionOf(ESoil soil, float moisture, float compaction, ESoilCondition& out);

// Terrains register, so that the model cannot change under them.
struct TERRACORE_API SoilModelUse { SoilModelUse(); ~SoilModelUse(); SoilModelUse(const SoilModelUse&) = delete; SoilModelUse& operator=(const SoilModelUse&) = delete; };
} // namespace terra
