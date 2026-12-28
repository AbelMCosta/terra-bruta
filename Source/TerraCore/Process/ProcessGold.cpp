// Sluice and furnace: gold out of gravel, and a bar out of black sand.
#include "Process/ProcessBytes.h"
#include "Soil/SoilModel.h"

namespace terra
{
namespace
{
constexpr float kStep = 0.05f; // s
constexpr double kKelvin = 273.15;
int Index(ESoil s) { return static_cast<int>(s); }
} // namespace

// ---- sluice ----
float Sluice::Recovery(float water, float solids, float sticky, float filled)
{
    const SluiceSettings& set = GetProcessSettings().sluice;
    const float w = water / set.bestWater;
    if (w <= set.weakWater) return 0.f;
    // Too little water lets the bed set hard, too much washes fine gold out of the riffles.
    const float flowing = w < 1.f ? Smooth01((w - set.weakWater) / (1.f - set.weakWater)) : 1.f - set.scour * Clamp(w - 1.f, 0.f, 1.f);
    const float thick = solids / std::max(water, 0.01f);
    const float thin = 1.f - Smooth01((thick - set.bestDilution) / (set.maxDilution - set.bestDilution));
    const float room = 1.f - Smooth01((filled - set.riffleFrom) / (1.f - set.riffleFrom));
    return set.recovery * Clamp(flowing, 0.f, 1.f) * thin * (1.f - set.clayLoss * Clamp(sticky, 0.f, 1.f)) * room;
}

void Sluice::Take(Batch& io)
{
    const double room = Room();
    if (room > 0.0) feed.Add(io.SplitVolume(room));
}
float Sluice::Room() const { return std::max(0.f, GetProcessSettings().sluice.feedVolume - float(feed.Volume())); }

void Sluice::Step(float dt, const BatchSink& tail, const BatchSink& mud)
{
    const SluiceSettings& set = GetProcessSettings().sluice;
    double solids = 0.0;
    blocked = false;
    recovery = 0.f;
    for (float rest = dt; rest > 0.f; rest -= kStep)
    {
        const float h = std::min(rest, kStep), water = set.water * valve;
        if (!coarse.Empty()) tail(coarse);
        if (!fines.Empty()) mud(fines);
        spent += double(water) * h * (1.f - set.recycled);
        const bool full = coarse.Volume() + fines.Volume() >= set.outputVolume;
        blocked |= full;
        if (full || feed.Empty() || water < set.weakWater * set.bestWater * 0.5f) continue;
        // What lies in the box is taken along by the water; the box empties over about two seconds.
        const double pace = std::min({double(set.maxSolids), double(water) * set.maxDilution, feed.Mass() / 2.0 + 0.5});
        Batch part = feed.SplitMass(pace * h);
        const double kg = part.Mass();
        const float filled = float(riffles.sand / set.riffleLimit);
        recovery = Recovery(water, float(kg / h), float(part.Sticky()), filled);
        const double gold = part.freeGold * recovery + part.lockedGold * recovery * set.lockedRecovery;
        part.freeGold -= part.freeGold * recovery;
        part.lockedGold -= part.lockedGold * recovery * set.lockedRecovery;
        goldLost += part.Gold();
        // Black sand stays as long as the riffles have room.
        const double sand = std::min(kg * set.heavySand, std::max(0.0, set.riffleLimit - riffles.sand));
        riffles.sand += sand;
        riffles.gold += gold;
        const double kept = std::min(1.0, (sand + gold * 0.001) / kg);
        for (double& m : part.mass) m *= 1.0 - kept;
        // Fines leave with the water as mud. Washed ore is only gravel and sand: its gold and metal are counted here.
        Batch fine;
        for (int s = 0; s < kSoilCount; ++s)
        {
            if (part.mass[s] <= 0.0) continue;
            const SoilMaterial& m = GetSoilModel().material[s];
            const double light = part.mass[s] * m.grain[2][3];
            const bool clean = s == Index(ESoil::Sand);
            if (!clean) { fine.mass[Index(ESoil::Mud)] += light; part.mass[s] -= light; }
        }
        for (int s = 0; s < kSoilCount; ++s)
        {
            if (GetProcessSettings().goldGrade[s] <= 0.f || part.mass[s] <= 0.0) continue;
            const SoilMaterial& m = GetSoilModel().material[s];
            const double ore = part.mass[s], crumbs = ore * m.grain[2][2] / std::max(0.01f, 1.f - m.grain[2][3]);
            part.mass[s] = 0.0;
            part.mass[Index(ESoil::Sand)] += crumbs;
            part.mass[Index(ESoil::Gravel)] += ore - crumbs;
        }
        // Lost fine gold goes with the mud, gold in stones with the stones.
        fine.freeGold = part.freeGold;
        part.freeGold = 0.0;
        fine.moisture = 1.0;
        part.moisture = std::max(part.moisture, 0.8);
        if (fine.Empty()) { part.freeGold = fine.freeGold; fine.freeGold = 0.0; }
        coarse.Add(part);
        fines.Add(fine);
        solids += kg;
    }
    flow = dt > 0.f ? float(solids / dt) : 0.f;
}

Batch Sluice::Drain()
{
    Batch r = feed;
    r.Add(coarse);
    r.Add(fines);
    feed = coarse = fines = Batch();
    return r;
}
Concentrate Sluice::Collect() { const Concentrate c = riffles; riffles = Concentrate(); return c; }
double Sluice::TakeWater() { const double w = spent; spent = 0.0; return w; }
void Sluice::Write(ByteWriter& w) const { w.Put(feed); w.Put(coarse); w.Put(fines); w.Put(riffles); w.Put(valve); w.Put(spent); w.Put(goldLost); }
bool Sluice::Read(ByteReader& r)
{
    r.Get(feed); r.Get(coarse); r.Get(fines); r.Get(riffles); r.Get(valve, 0.0, 1.0); r.Get(spent, 0.0, 1e12); r.Get(goldLost, 0.0, 1e12);
    return r.good;
}

// ---- furnace ----
float Furnace::Fill() const { return Clamp(float(ConcentrateKg(charge) / GetProcessSettings().furnace.chargeLimit), 0.f, 1.f); }

bool Furnace::Charge(Concentrate& c)
{
    const FurnaceSettings& set = GetProcessSettings().furnace;
    const double have = ConcentrateKg(c), room = set.chargeLimit - ConcentrateKg(charge);
    if (have <= 0.0 || room <= 1e-6 || pouring || melted > 0.f) return false;
    // The mould has to hold the metal of one charge.
    const double metal = set.mouldLimit * set.fineness - charge.gold;
    const double share = std::min({1.0, room / have, c.gold > 0.0 ? std::max(0.0, metal / c.gold) : 1.0});
    if (share <= 1e-6) return false;
    charge.sand += c.sand * share;
    charge.gold += c.gold * share;
    c.sand -= c.sand * share;
    c.gold -= c.gold * share;
    if (share >= 1.0) c = Concentrate();
    return true;
}

bool Furnace::CanPour() const
{
    const FurnaceSettings& set = GetProcessSettings().furnace;
    return !pouring && melted >= 1.f && heat >= set.pourPoint && charge.gold > 0.0 && bar.gross <= 0.0 && charge.gold / set.fineness <= set.mouldLimit;
}

bool Furnace::StartPour()
{
    if (!CanPour()) return false;
    pouring = true;
    barHeat = heat;
    barSolid = 0.f;
    return true;
}

void Furnace::Heat(float dt)
{
    const FurnaceSettings& set = GetProcessSettings().furnace;
    const double k = heat + kKelvin, a = set.ambient + kKelvin;
    const double loss = set.lossLinear * (k - a) + set.lossRadiant * (k * k * k * k - a * a * a * a);
    const double power = burner ? set.burner * Clamp((set.setPoint - heat) / 25.f, 0.f, 1.f) : 0.0;
    const double body = set.crucibleMass * set.crucibleHeat + charge.sand * set.chargeHeat + charge.gold * set.goldHeat;
    const double latent = charge.sand * set.sandLatent + charge.gold * set.goldLatent;
    double energy = (power - loss) * dt;
    double t = heat + energy / body;
    // At the melting point the heat goes into melting or comes out of freezing.
    if (latent > 0.0 && ((energy > 0.0 && melted < 1.f && t > set.meltingPoint) || (energy < 0.0 && melted > 0.f && t < set.meltingPoint)))
    {
        const double spare = (t - set.meltingPoint) * body, part = spare / latent, was = melted;
        melted = Clamp(float(was + part), 0.f, 1.f);
        t = set.meltingPoint + (spare - (melted - was) * latent) / body;
    }
    heat = std::max(float(t), std::min(heat, set.ambient));
}

void Furnace::Pour(float dt)
{
    const FurnaceSettings& set = GetProcessSettings().furnace;
    if (!pouring) return;
    if (melted <= 0.f) { pouring = false; return; } // frozen in the crucible: heat it again
    const double all = ConcentrateKg(charge), share = all > 1e-9 ? std::min(1.0, double(set.pourRate) * dt / all) : 1.0;
    const double gold = charge.gold * share, sand = charge.sand * share;
    charge.gold -= gold;
    charge.sand -= sand;
    const double lost = gold * set.slagLoss, fine = gold - lost;
    // The metal of the black sand joins the gold as far as there is any.
    const double other = std::min(fine * (1.0 / set.fineness - 1.0), sand * 1000.0);
    bar.gold += fine;
    bar.gross += fine + other;
    slag += sand - other * 0.001;
    slagGold += lost;
    barHeat = std::max(barHeat, heat);
    barSolid = 0.f;
    if (share >= 1.0) { charge = Concentrate(); melted = 0.f; pouring = false; }
}

void Furnace::Cool(float dt)
{
    const FurnaceSettings& set = GetProcessSettings().furnace;
    if (bar.gross <= 0.0 || pouring) return;
    const double cool = (barHeat - set.ambient) / set.barCooling * dt; // K
    double t = barHeat - cool;
    if (barSolid < 1.f && t < set.meltingPoint)
    {
        const double share = (set.meltingPoint - t) * set.goldHeat / set.goldLatent, was = barSolid;
        barSolid = Clamp(float(was + share), 0.f, 1.f);
        t = set.meltingPoint - (share - (barSolid - was)) * set.goldLatent / set.goldHeat;
    }
    barHeat = float(t);
}

void Furnace::Step(float dt)
{
    for (float rest = dt; rest > 0.f; rest -= kStep)
    {
        const float h = std::min(rest, kStep);
        Heat(h);
        Pour(h);
        Cool(h);
    }
}

bool Furnace::BarReady() const { return bar.gross > 0.0 && !pouring && barSolid >= 1.f && barHeat <= GetProcessSettings().furnace.takeBelow; }
GoldBar Furnace::TakeBar()
{
    if (!BarReady()) return GoldBar();
    const GoldBar b = bar;
    bar = GoldBar();
    barHeat = GetProcessSettings().furnace.ambient;
    return b;
}
Concentrate Furnace::Unload() { if (melted > 0.f) return Concentrate(); const Concentrate c = charge; charge = Concentrate(); return c; }
double Furnace::TakeSlag() { const double m = slag + slagGold * 0.001; slag = slagGold = 0.0; return m; }
double Furnace::Mass() const { return ConcentrateKg(charge) + bar.gross * 0.001 + slag + slagGold * 0.001; }
double Furnace::Gold() const { return charge.gold + bar.gold + slagGold; }

void Furnace::Save(std::vector<uint8_t>& out) const
{
    ByteWriter w{out};
    w.Put(kProcessSave);
    w.Put(charge); w.Put(heat); w.Put(melted); w.Put(uint8_t(burner)); w.Put(uint8_t(pouring));
    w.Put(bar.gross); w.Put(bar.gold); w.Put(barHeat); w.Put(barSolid); w.Put(slag); w.Put(slagGold);
}
bool Furnace::Load(const uint8_t* data, size_t size)
{
    if (!data) return false;
    ByteReader r{data, size};
    Furnace f;
    uint8_t version = 0;
    r.Raw(version);
    r.Get(f.charge); r.Get(f.heat, -100.0, 5000.0); r.Get(f.melted, 0.0, 1.0); r.Get(f.burner); r.Get(f.pouring);
    r.Get(f.bar.gross, 0.0, 1e8); r.Get(f.bar.gold, 0.0, 1e8); r.Get(f.barHeat, -100.0, 5000.0); r.Get(f.barSolid, 0.0, 1.0); r.Get(f.slag, 0.0, 1e7); r.Get(f.slagGold, 0.0, 1e8);
    if (!r.good || version != kProcessSave || r.at != size || f.bar.gold > f.bar.gross * 1.0001) return false;
    *this = f;
    return true;
}
} // namespace terra