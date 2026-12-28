#include "Process/ProcessSettings.h"

#include "Soil/SoilModel.h"

namespace terra
{
namespace { ProcessSettings& Now() { static ProcessSettings s; return s; } }

bool CheckProcessSettings(const ProcessSettings& s, std::string* why)
{
    std::string bad;
    ForProcessSettings(s, [&](const char* name, float v, float lo, float hi)
    {
        if (!(v >= lo && v <= hi) && bad.empty()) bad = std::string(name) + " must be " + std::to_string(lo) + " to " + std::to_string(hi); // NaN fails too
    });
    const auto need = [&](bool ok, const char* what) { if (!ok && bad.empty()) bad = what; };
    need(s.hopper.feedRate[0] <= s.hopper.feedRate[1] && s.hopper.feedRate[1] <= s.hopper.feedRate[2], "the feed rates must rise from gate to gate");
    need(s.conveyor.rise < 0.6f * s.conveyor.length, "the belt is too steep: the load would roll back");
    need(s.conveyor.cell * 4.f <= s.conveyor.length, "the belt is too short for its calculation step");
    need(s.sluice.bestDilution < s.sluice.maxDilution, "the sluice cannot separate more than the water carries");
    need(s.furnace.meltingPoint < s.furnace.pourPoint && s.furnace.pourPoint < s.furnace.setPoint, "furnace temperatures must rise: melting, pouring, burner limit");
    need(s.furnace.ambient < s.furnace.takeBelow && s.furnace.takeBelow < s.furnace.meltingPoint, "a bar can never be taken at this temperature");
    // The burner has to win against the losses at its limit, or nothing ever melts.
    const double k = s.furnace.setPoint + 273.15, a = s.furnace.ambient + 273.15;
    need(s.furnace.burner > s.furnace.lossLinear * (k - a) + s.furnace.lossRadiant * (k * k * k * k - a * a * a * a), "the burner is too weak for the losses of the furnace");
    // Broken rock and washed ore become gravel, sand and mud: gold in them would appear out of nothing.
    for (ESoil e : {ESoil::Gravel, ESoil::Sand, ESoil::Mud}) need(s.goldGrade[static_cast<int>(e)] == 0.f, "gravel, sand and mud come out of the plant and must carry no gold");
    if (why) *why = bad;
    return bad.empty();
}

const ProcessSettings& GetProcessSettings() { return Now(); }

bool SetProcessSettings(const ProcessSettings& s, std::string* why)
{
    if (!CheckProcessSettings(s, why)) return false;
    Now() = s;
    return true;
}
} // namespace terra