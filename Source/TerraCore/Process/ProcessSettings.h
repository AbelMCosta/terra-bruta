// Every number of the processing plant, with its default, in one place. The game reads them from the Data Asset
// /Game/Terra/Process/DA_Process. What the soils themselves are like comes from Soil/SoilModel.h, never from here.
#pragma once

#include "ITerrain.h"

#include <string>

namespace terra
{
struct HopperSettings
{
    float gridGap = 0.28f;         // m between the bars
    float pileVolume = 7.f;        // loose m3 that fit on and above the grid
    float binVolume = 6.f;         // loose m3 under the grid
    float passRate = 900.f;        // kg/s through a clean, dry grid
    float softPass = 0.35f;        // share of that speed for soft clods that have to break on the bars
    float hardFrom = 0.28f;        // hardness from which a piece too big stays on the bars
    float oversizeLimit = 2200.f;  // kg of big pieces that close the grid
    float stickyLoss = 0.75f;      // share of the speed that wet, sticky soil takes away, in grid and feeder
    float feedRate[3] = {30.f, 60.f, 120.f}; // kg/s, the three gates
};
struct CrusherSettings
{
    float feedVolume = 6.f;        // loose m3 in the feed box
    float power = 110000.f;        // W at the jaws
    float maxRate = 90.f;          // kg/s the opening lets through
    float workFactor = 3.f;        // energy per kg = this * crushing strength / density
    float stickyLoss = 0.6f;       // share of the rate lost to wet, sticky soil
    float liberation = 0.9f;       // share of the locked gold that comes free
    float outputVolume = 0.4f;     // loose m3 on the outlet before the jaws stop
    float spinUp = 1.5f;           // s to start and stop
};
struct ConveyorSettings
{
    float length = 8.297f;         // m along the belt
    float rise = 2.2f;             // m
    float cell = 0.25f;            // m, step of the calculation
    float speed = 1.6f;            // m/s
    float section = 0.11f;         // m2 of loose material on the belt
    float power = 11000.f;         // W
    float rolling = 0.035f;        // resistance of the rollers, share of the weight
    float emptyMass = 220.f;       // kg of belt that moves too
    float spinUp = 0.8f;           // s
};
struct SluiceSettings
{
    float feedVolume = 1.6f;       // loose m3 in the feed box
    float water = 240.f;           // l/s with the valve open
    float recycled = 0.9f;         // share of the water that the settling tank gives back
    float bestWater = 240.f;       // l/s for which the riffles are set
    float weakWater = 0.35f;       // share of bestWater under which nothing is separated
    float scour = 0.8f;            // recovery lost at twice bestWater
    float maxSolids = 100.f;       // kg/s
    float bestDilution = 0.26f;    // kg of solids per litre up to which recovery stays full
    float maxDilution = 0.7f;      // kg per litre the water can carry
    float recovery = 0.93f;        // of free gold, when everything is right
    float lockedRecovery = 0.35f;  // of gold still inside the stones
    float clayLoss = 0.7f;         // recovery lost to wet clay that rolls into balls
    float heavySand = 0.0004f;     // share of the solids that stays in the riffles as black sand
    float riffleLimit = 15.f;      // kg of black sand that fills them
    float riffleFrom = 0.7f;       // filled so far, recovery begins to fall
    float outputVolume = 0.4f;     // loose m3 at the end before it stops
};
struct FurnaceSettings
{
    float chargeLimit = 15.f;      // kg in the crucible
    float ambient = 20.f;          // C
    float burner = 420000.f;       // W that reach the crucible: about ten times a real one, so that nobody waits half an hour
    float setPoint = 1200.f;       // C, where the burner is throttled
    float crucibleMass = 14.f;     // kg
    float crucibleHeat = 1100.f;   // J/kgK
    float chargeHeat = 850.f;      // J/kgK, black sand
    float goldHeat = 0.13f;        // J/gK
    float goldLatent = 64.f;       // J/g
    float sandLatent = 300000.f;   // J/kg, sand that turns into slag
    float meltingPoint = 1064.f;   // C
    float pourPoint = 1120.f;      // C, below it is too thick
    float lossLinear = 40.f;       // W/K
    float lossRadiant = 1.1e-8f;   // W/K4
    float pourRate = 0.9f;         // kg/s
    float slagLoss = 0.004f;       // share of the gold that stays in the slag
    float fineness = 0.90f;        // gold in the bar; the rest is silver and copper out of the black sand
    float mouldLimit = 2000.f;     // g of metal
    float barCooling = 26.f;       // s, time constant in the mould
    float takeBelow = 60.f;        // C
};
struct ProcessSettings
{
    HopperSettings hopper;
    CrusherSettings crusher;
    ConveyorSettings conveyor;
    SluiceSettings sluice;
    FurnaceSettings furnace;
    float goldGrade[kSoilCount] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 20.f, 0}; // g of gold per tonne, dry
    float freeGold = 0.35f;        // share of it that is free without crushing
};

// Calls f(name, value, least, most) for every single number: the check, the Data Asset and the tests share it.
template <class S, class F> void ForProcessSettings(S& s, F&& f)
{
    auto& h = s.hopper;
    f("hopper.gridGap", h.gridGap, 0.03f, 0.4f); f("hopper.pileVolume", h.pileVolume, 0.1f, 100.f); f("hopper.binVolume", h.binVolume, 0.1f, 100.f);
    f("hopper.passRate", h.passRate, 1.f, 10000.f); f("hopper.softPass", h.softPass, 0.01f, 1.f); f("hopper.hardFrom", h.hardFrom, 0.f, 1.f);
    f("hopper.oversizeLimit", h.oversizeLimit, 1.f, 50000.f); f("hopper.stickyLoss", h.stickyLoss, 0.f, 0.99f);
    f("hopper.feedRate0", h.feedRate[0], 0.1f, 2000.f); f("hopper.feedRate1", h.feedRate[1], 0.1f, 2000.f); f("hopper.feedRate2", h.feedRate[2], 0.1f, 2000.f);
    auto& c = s.crusher;
    f("crusher.feedVolume", c.feedVolume, 0.1f, 100.f); f("crusher.power", c.power, 100.f, 1e7f); f("crusher.maxRate", c.maxRate, 0.1f, 5000.f);
    f("crusher.workFactor", c.workFactor, 0.01f, 100.f); f("crusher.stickyLoss", c.stickyLoss, 0.f, 0.99f); f("crusher.liberation", c.liberation, 0.f, 1.f);
    f("crusher.outputVolume", c.outputVolume, 0.01f, 10.f); f("crusher.spinUp", c.spinUp, 0.01f, 60.f);
    auto& b = s.conveyor;
    f("conveyor.length", b.length, 1.f, 200.f); f("conveyor.rise", b.rise, 0.f, 80.f); f("conveyor.cell", b.cell, 0.05f, 1.f);
    f("conveyor.speed", b.speed, 0.05f, 8.f); f("conveyor.section", b.section, 0.001f, 2.f); f("conveyor.power", b.power, 10.f, 1e7f);
    f("conveyor.rolling", b.rolling, 0.001f, 1.f); f("conveyor.emptyMass", b.emptyMass, 1.f, 1e5f); f("conveyor.spinUp", b.spinUp, 0.01f, 60.f);
    auto& w = s.sluice;
    f("sluice.feedVolume", w.feedVolume, 0.05f, 100.f); f("sluice.water", w.water, 0.1f, 5000.f); f("sluice.recycled", w.recycled, 0.f, 1.f);
    f("sluice.bestWater", w.bestWater, 0.1f, 5000.f); f("sluice.weakWater", w.weakWater, 0.f, 0.95f); f("sluice.scour", w.scour, 0.f, 1.f);
    f("sluice.maxSolids", w.maxSolids, 0.1f, 5000.f); f("sluice.bestDilution", w.bestDilution, 0.001f, 2.f); f("sluice.maxDilution", w.maxDilution, 0.002f, 3.f);
    f("sluice.recovery", w.recovery, 0.f, 1.f); f("sluice.lockedRecovery", w.lockedRecovery, 0.f, 1.f); f("sluice.clayLoss", w.clayLoss, 0.f, 1.f);
    f("sluice.heavySand", w.heavySand, 1e-6f, 0.2f); f("sluice.riffleLimit", w.riffleLimit, 0.01f, 5000.f); f("sluice.riffleFrom", w.riffleFrom, 0.f, 0.99f);
    f("sluice.outputVolume", w.outputVolume, 0.01f, 10.f);
    auto& o = s.furnace;
    f("furnace.chargeLimit", o.chargeLimit, 0.01f, 2000.f); f("furnace.ambient", o.ambient, -60.f, 60.f); f("furnace.burner", o.burner, 100.f, 1e8f);
    f("furnace.setPoint", o.setPoint, 100.f, 2500.f); f("furnace.crucibleMass", o.crucibleMass, 0.01f, 5000.f); f("furnace.crucibleHeat", o.crucibleHeat, 50.f, 5000.f);
    f("furnace.chargeHeat", o.chargeHeat, 50.f, 5000.f); f("furnace.goldHeat", o.goldHeat, 0.01f, 5.f); f("furnace.goldLatent", o.goldLatent, 1.f, 1000.f);
    f("furnace.sandLatent", o.sandLatent, 1.f, 5e6f); f("furnace.meltingPoint", o.meltingPoint, 100.f, 2000.f); f("furnace.pourPoint", o.pourPoint, 100.f, 2400.f);
    f("furnace.lossLinear", o.lossLinear, 0.f, 1e5f); f("furnace.lossRadiant", o.lossRadiant, 0.f, 1e-5f); f("furnace.pourRate", o.pourRate, 0.001f, 1000.f);
    f("furnace.slagLoss", o.slagLoss, 0.f, 0.5f); f("furnace.fineness", o.fineness, 0.3f, 1.f); f("furnace.mouldLimit", o.mouldLimit, 1.f, 1e6f);
    f("furnace.barCooling", o.barCooling, 0.1f, 1e5f); f("furnace.takeBelow", o.takeBelow, 0.f, 500.f);
    static const char* const kGrade[kSoilCount] = {"grade.Topsoil", "grade.Sand", "grade.Clay", "grade.Gravel", "grade.Mud", "grade.Bedrock",
        "grade.CoalOre", "grade.IronOre", "grade.CopperOre", "grade.GoldOre", "grade.Rubble"};
    for (int i = 0; i < kSoilCount; ++i) f(kGrade[i], s.goldGrade[i], 0.f, 5000.f);
    f("freeGold", s.freeGold, 0.f, 1.f);
}

// False, with the reason, for values that are out of range or contradict each other.
TERRACORE_API bool CheckProcessSettings(const ProcessSettings& s, std::string* why = nullptr);
TERRACORE_API const ProcessSettings& GetProcessSettings();
// Refused like above; the settings in use then stay. Machines read them at every step, except the length of a belt.
TERRACORE_API bool SetProcessSettings(const ProcessSettings& s, std::string* why = nullptr);
} // namespace terra