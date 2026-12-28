// Batches, hopper with grid, crusher and conveyor.
#include "Process/ProcessBytes.h"
#include "Soil/SoilModel.h"

namespace terra
{
namespace
{
const SoilMaterial& Of(int s) { return GetSoilModel().material[s]; }
double Loose(int s) { return double(Of(s).density) / Of(s).swell; } // kg per loose m3, as SoilLoad::Mass counts it

// Sizes of the four grain classes of the soil model in m: clods, lumps, crumbs, fines.
constexpr float kSizes[5] = {0.4f, 0.1f, 0.03f, 0.005f, 0.f};

float Row(const SoilMaterial& m, int size, float moisture)
{
    return moisture < 0.4f ? Lerp(m.grain[0][size], m.grain[1][size], Clamp(moisture / 0.4f, 0.f, 1.f))
                           : Lerp(m.grain[1][size], m.grain[2][size], Clamp((moisture - 0.4f) / 0.6f, 0.f, 1.f));
}
// Share of the mass in pieces wider than the gap; inside a class the sizes are spread evenly by their logarithm.
float Bigger(const SoilMaterial& m, float gap, float moisture)
{
    float r = 0.f;
    for (int k = 0; k < 3; ++k)
    {
        const float hi = kSizes[k], lo = kSizes[k + 1];
        if (gap <= lo) r += Row(m, k, moisture);
        else if (gap < hi) r += Row(m, k, moisture) * std::log(hi / gap) / std::log(hi / lo);
    }
    return Clamp(r, 0.f, 1.f);
}
float Toward(float v, float to, float step) { return v < to ? std::min(to, v + step) : std::max(to, v - step); }
constexpr float kStep = 0.05f; // s, longest step of the machines
} // namespace

double Batch::Volume() const
{
    double v = 0.0;
    for (int s = 0; s < kSoilCount; ++s) if (mass[s] > 0.0) v += mass[s] / Loose(s);
    return v;
}

double Batch::Sticky() const
{
    double sum = 0.0, all = 0.0;
    for (int s = 0; s < kSoilCount; ++s)
    {
        if (mass[s] <= 0.0) continue;
        all += mass[s];
        sum += mass[s] * Of(s).stickiness * Clamp(float(moisture) / std::max(0.05f, Of(s).plasticLimit), 0.f, 1.f);
    }
    return all > 0.0 ? sum / all : 0.0;
}

void Batch::Add(const Batch& b)
{
    const double a = Mass(), n = b.Mass();
    if (a + n > 0.0) moisture = (moisture * a + b.moisture * n) / (a + n);
    for (int s = 0; s < kSoilCount; ++s) mass[s] += b.mass[s];
    freeGold += b.freeGold;
    lockedGold += b.lockedGold;
}

Batch Batch::Split(double share)
{
    Batch r;
    r.moisture = moisture;
    if (!(share > 0.0)) return r;
    if (share >= 1.0) { r = *this; *this = Batch(); return r; }
    const auto part = [share](double& from, double& to) { to = from * share; from -= to; };
    for (int s = 0; s < kSoilCount; ++s) part(mass[s], r.mass[s]);
    part(freeGold, r.freeGold);
    part(lockedGold, r.lockedGold);
    return r;
}

Batch Batch::FromLoad(const SoilLoad& load)
{
    const ProcessSettings& set = GetProcessSettings();
    Batch r;
    r.moisture = Clamp(load.moisture, 0.f, 1.f);
    double gold = 0.0;
    for (int s = 0; s < kSoilCount; ++s)
    {
        if (!(load.volume[s] > 0.f)) continue;
        r.mass[s] = load.volume[s] * Loose(s);
        gold += r.mass[s] * 0.001 * set.goldGrade[s];
    }
    r.freeGold = gold * set.freeGold;
    r.lockedGold = gold - r.freeGold;
    return r;
}

SoilLoad Batch::ToLoad() const
{
    SoilLoad l;
    l.moisture = float(moisture);
    for (int s = 0; s < kSoilCount; ++s) l.volume[s] = float(mass[s] / Loose(s));
    return l;
}

void ProcessStage::Save(std::vector<uint8_t>& out) const
{
    ByteWriter w{out};
    w.Put(kProcessSave);
    Write(w);
}

bool ProcessStage::Load(const uint8_t* data, size_t size)
{
    std::vector<uint8_t> before;
    Save(before);
    const auto read = [this](const uint8_t* d, size_t n)
    {
        ByteReader r{d, n};
        uint8_t version = 0;
        r.Raw(version);
        return r.good && version == kProcessSave && Read(r) && r.good && r.at == n;
    };
    if (data && read(data, size)) return true;
    read(before.data(), before.size()); // back to what it was
    return false;
}

// ---- hopper ----
void Hopper::Take(Batch& io)
{
    const double room = Room();
    if (room > 0.0) pile.Add(io.SplitVolume(room));
}

float Hopper::Room() const
{
    return std::max(0.f, GetProcessSettings().hopper.pileVolume - float(pile.Volume() + oversize.Volume()));
}

float Hopper::Closed() const { return Clamp(float(oversize.Mass()) / GetProcessSettings().hopper.oversizeLimit, 0.f, 1.f); }

void Hopper::Step(float dt, const BatchSink& out)
{
    const HopperSettings& set = GetProcessSettings().hopper;
    double left = 0.0;
    blocked = false;
    for (float rest = dt; rest > 0.f; rest -= kStep)
    {
        const float h = std::min(rest, kStep);
        // Through the grid: every soil at its own pace, big hard pieces stay.
        const double all = pile.Mass(), room = set.binVolume - bin.Volume();
        if (all > 1e-9 && room > 1e-9 && Closed() < 1.f)
        {
            const double pace = set.passRate * (1.f - Closed()) * (1.0 - set.stickyLoss * pile.Sticky()) * h;
            Batch part = pile.SplitMass(pace);
            for (int s = 0; s < kSoilCount; ++s)
            {
                if (part.mass[s] <= 0.0) continue;
                const float big = Bigger(Of(s), set.gridGap, float(part.moisture));
                Batch back;
                back.moisture = part.moisture;
                if (Of(s).hardness >= set.hardFrom) { back.mass[s] = part.mass[s] * big; }
                else
                {
                    // Soft clods break up on the bars, which takes time: the rest of them goes back on the heap.
                    back.mass[s] = part.mass[s] * big * (1.f - set.softPass);
                }
                part.mass[s] -= back.mass[s];
                // Gold goes with the stones that carry it.
                const double grade = GetProcessSettings().goldGrade[s];
                double carried = 0.0;
                for (int k = 0; k < kSoilCount; ++k) carried += (part.mass[k] + (k == s ? back.mass[s] : 0.0)) * GetProcessSettings().goldGrade[k];
                const double share = carried > 0.0 ? back.mass[s] * grade / carried : 0.0;
                back.freeGold = part.freeGold * share; part.freeGold -= back.freeGold;
                back.lockedGold = part.lockedGold * share; part.lockedGold -= back.lockedGold;
                (Of(s).hardness >= set.hardFrom ? oversize : pile).Add(back);
            }
            Batch fits = part.SplitVolume(room);
            bin.Add(fits);
            pile.Add(part);
        }
        // Feeder belt under the bin.
        Batch give = bin.SplitMass(set.feedRate[gate] * (1.0 - set.stickyLoss * bin.Sticky()) * h);
        const double want = give.Mass();
        if (want > 0.0)
        {
            out(give);
            left += want - give.Mass();
            if (give.Mass() > 0.5 * want) blocked = true;
            bin.Add(give);
        }
    }
    flow = dt > 0.f ? float(left / dt) : 0.f;
}

Batch Hopper::Drain()
{
    Batch r;
    for (Batch* b : {&pile, &oversize, &bin}) { r.Add(*b); *b = Batch(); }
    return r;
}

void Hopper::Write(ByteWriter& w) const { w.Put(pile); w.Put(oversize); w.Put(bin); w.Put(uint8_t(gate)); }
bool Hopper::Read(ByteReader& r)
{
    uint8_t g = 0;
    r.Get(pile); r.Get(oversize); r.Get(bin); r.Get(g, 0, 2);
    gate = g;
    return r.good;
}

// ---- crusher ----
void Crusher::Take(Batch& io)
{
    const double room = Room();
    if (room > 0.0) feed.Add(io.SplitVolume(room));
}
float Crusher::Room() const { return std::max(0.f, GetProcessSettings().crusher.feedVolume - float(feed.Volume())); }

void Crusher::Step(float dt, const BatchSink& out)
{
    const CrusherSettings& set = GetProcessSettings().crusher;
    double through = 0.0;
    load = 0.f;
    blocked = false;
    for (float rest = dt; rest > 0.f; rest -= kStep)
    {
        const float h = std::min(rest, kStep);
        if (!done.Empty()) out(done);
        const bool full = done.Volume() >= set.outputVolume;
        blocked |= full;
        speed = Toward(speed, feed.Mass() > 1.0 && !full ? 1.f : 0.f, h / set.spinUp);
        const double have = feed.Mass();
        if (full || have <= 0.0) { if (have <= 0.0) feed = Batch(); continue; }
        // Work for one kg of this mix; strong rock is limited by the motor, the rest by the opening.
        double work = 0.0;
        for (int s = 0; s < kSoilCount; ++s) work += feed.mass[s] / have * set.workFactor * Of(s).crushStrength / Of(s).density;
        const double most = set.maxRate * (1.0 - set.stickyLoss * feed.Sticky()), rate = std::min(most, work > 0.0 ? set.power / work : most) * speed;
        load = std::max(load, float(std::min(1.0, rate * work / set.power)));
        Batch part = feed.SplitMass(rate * h);
        through += part.Mass();
        const int gravel = static_cast<int>(ESoil::Gravel);
        for (int s : {static_cast<int>(ESoil::Bedrock), static_cast<int>(ESoil::Rubble)}) { part.mass[gravel] += part.mass[s]; part.mass[s] = 0.0; }
        crushedM3 += part.mass[gravel] / Loose(gravel);
        for (int s = static_cast<int>(ESoil::CoalOre); s <= static_cast<int>(ESoil::GoldOre); ++s) crushedM3 += part.mass[s] / Loose(s);
        const double freed = part.lockedGold * set.liberation;
        part.freeGold += freed;
        part.lockedGold -= freed;
        done.Add(part);
        out(done);
    }
    flow = dt > 0.f ? float(through / dt) : 0.f;
}

Batch Crusher::Drain()
{
    Batch r = feed;
    r.Add(done);
    feed = done = Batch();
    return r;
}
void Crusher::Write(ByteWriter& w) const { w.Put(feed); w.Put(done); w.Put(speed); }
bool Crusher::Read(ByteReader& r) { r.Get(feed); r.Get(done); r.Get(speed, 0.0, 1.0); return r.good; }

// ---- conveyor ----
Conveyor::Conveyor()
{
    const ConveyorSettings& set = GetProcessSettings().conveyor;
    const int n = std::max(4, int(std::lround(set.length / set.cell)));
    cells.resize(size_t(n));
    cell = set.length / float(n);
}

float Conveyor::Room() const
{
    // The tail lies under the chute for two cells.
    const double full = GetProcessSettings().conveyor.section * cell;
    double r = 0.0;
    for (int i = 0; i < 2; ++i) r += std::max(0.0, full - cells[size_t(i)].Volume());
    return float(r);
}

void Conveyor::Take(Batch& io)
{
    const double full = GetProcessSettings().conveyor.section * cell;
    for (int i = 1; i >= 0 && !io.Empty(); --i)
    {
        const double room = full - cells[size_t(i)].Volume();
        if (room > 0.0) cells[size_t(i)].Add(io.SplitVolume(room));
    }
}

void Conveyor::Step(float dt, const BatchSink& out)
{
    const ConveyorSettings& set = GetProcessSettings().conveyor;
    double left = 0.0;
    blocked = false;
    for (float rest = dt; rest > 0.f; rest -= kStep)
    {
        const float h = std::min(rest, kStep);
        const double m = Mass();
        // The motor lifts the load and turns the rollers: too heavy a load runs slower.
        const double pull = kGravity * (m * set.rise / set.length + (m + set.emptyMass) * set.rolling);
        const float top = std::min(set.speed, float(set.power / std::max(1.0, pull)));
        load = Clamp(float(pull * speed / set.power), 0.f, 1.f);
        speed = Toward(speed, blocked ? 0.f : top, set.speed * h / set.spinUp);
        phase += speed * h;
        travel += speed * h;
        while (phase >= cell)
        {
            Batch& head = cells.back();
            const double was = head.Mass();
            if (!head.Empty()) out(head);
            left += was - head.Mass();
            if (!head.Empty()) // nobody takes it: the belt stands
            {
                travel -= phase - cell;
                phase = cell;
                speed = 0.f;
                blocked = true;
                break;
            }
            for (size_t i = cells.size() - 1; i > 0; --i) cells[i] = cells[i - 1];
            cells[0] = Batch();
            phase -= cell;
        }
    }
    if (travel > 4096.f) travel -= 4096.f;
    flow = dt > 0.f ? float(left / dt) : 0.f;
}

double Conveyor::Mass() const { double m = 0.0; for (const Batch& b : cells) m += b.Mass(); return m; }
double Conveyor::Gold() const { double m = 0.0; for (const Batch& b : cells) m += b.Gold(); return m; }
Batch Conveyor::Drain()
{
    Batch r;
    for (Batch& b : cells) { r.Add(b); b = Batch(); }
    return r;
}
void Conveyor::Write(ByteWriter& w) const
{
    w.Put(uint32_t(cells.size())); w.Put(phase); w.Put(speed);
    for (const Batch& b : cells) w.Put(b);
}
bool Conveyor::Read(ByteReader& r)
{
    uint32_t n = 0;
    r.Get(n, 1, 4096); r.Get(phase, 0.0, 2.0); r.Get(speed, 0.0, 10.0);
    if (!r.good) return false;
    // A belt of another length: the load is spread from the tail, what is too much lies on the last cell.
    for (Batch& b : cells) b = Batch();
    for (uint32_t i = 0; i < n && r.good; ++i) { Batch b; r.Get(b); if (r.good) cells[std::min(size_t(i), cells.size() - 1)].Add(b); }
    phase = std::min(phase, cell);
    return r.good;
}
} // namespace terra