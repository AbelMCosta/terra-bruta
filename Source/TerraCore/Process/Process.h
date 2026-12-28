// The processing plant: from dug earth to a gold bar. Every stage takes a batch, keeps what fits and hands on what it
// has finished; a stage whose output is not taken stops. Nothing appears or disappears: dry mass in kg, gold in g.
#pragma once

#include "Process/ProcessSettings.h"

#include <functional>

namespace terra
{
// Material inside the plant. The gold is part of the mass of its stones and is followed on its own.
struct TERRACORE_API Batch
{
    double mass[kSoilCount] = {};  // kg, dry
    double freeGold = 0.0;         // g that water can separate
    double lockedGold = 0.0;       // g still inside stones
    double moisture = 0.0;         // 0..1 of saturation, mean

    double Mass() const { double m = 0.0; for (double v : mass) m += v; return m; }
    double Gold() const { return freeGold + lockedGold; }
    double Volume() const;         // loose m3
    double Sticky() const;         // 0..1, how much of it clings: clay and earth from the plastic limit on
    void Add(const Batch& b);
    Batch Split(double share);     // takes this share away, mix unchanged
    Batch SplitVolume(double m3) { const double v = Volume(); return Split(v > m3 ? m3 / v : 1.0); }
    Batch SplitMass(double kg) { const double m = Mass(); return Split(m > kg ? kg / m : 1.0); }
    bool Empty() const { return Mass() < 1e-9; }

    static Batch FromLoad(const SoilLoad& load); // gold by the grade of each soil
    SoilLoad ToLoad() const;                     // the gold is no longer followed
};
// Whoever receives: takes what it can out of the batch and leaves the rest in it.
using BatchSink = std::function<void(Batch&)>;

struct ByteWriter;
struct ByteReader;

class TERRACORE_API ProcessStage
{
public:
    virtual ~ProcessStage() = default;
    virtual void Take(Batch& io) = 0;
    virtual void Step(float dt, const BatchSink& out) = 0;
    virtual double Mass() const = 0;
    virtual double Gold() const = 0;
    virtual Batch Drain() = 0;     // everything inside, for a machine that is removed
    void Save(std::vector<uint8_t>& out) const;
    bool Load(const uint8_t* data, size_t size); // false = bad data, unchanged
protected:
    virtual void Write(ByteWriter& w) const = 0;
    virtual bool Read(ByteReader& r) = 0;
};

class TERRACORE_API Hopper : public ProcessStage
{
public:
    void Take(Batch& io) override;
    void Step(float dt, const BatchSink& out) override;
    double Mass() const override { return pile.Mass() + oversize.Mass() + bin.Mass(); }
    double Gold() const override { return pile.Gold() + oversize.Gold() + bin.Gold(); }
    Batch Drain() override;
    Batch ClearGrid() { return oversize.Split(1.0); } // big pieces taken off the bars
    float Room() const;            // loose m3 it still takes
    float Closed() const;          // share of the grid that big pieces cover
    void SetGate(int g) { gate = g < 0 ? 0 : (g > 2 ? 2 : g); }
    int Gate() const { return gate; }
    const Batch& Pile() const { return pile; }
    const Batch& Oversize() const { return oversize; }
    const Batch& Bin() const { return bin; }
    float flow = 0.f;              // kg/s leaving, for drawing and sound
    bool blocked = false;          // the machine behind takes nothing
protected:
    void Write(ByteWriter& w) const override;
    bool Read(ByteReader& r) override;
private:
    Batch pile, oversize, bin;
    int gate = 1;
};

class TERRACORE_API Crusher : public ProcessStage
{
public:
    void Take(Batch& io) override;
    void Step(float dt, const BatchSink& out) override;
    double Mass() const override { return feed.Mass() + done.Mass(); }
    double Gold() const override { return feed.Gold() + done.Gold(); }
    Batch Drain() override;
    float Room() const;
    const Batch& Feed() const { return feed; }
    float speed = 0.f;             // 0..1 of the flywheel
    float load = 0.f;              // 0..1 of the motor
    float flow = 0.f;              // kg/s through the jaws
    bool blocked = false;
    double crushedM3 = 0.0;        // loose m3 of crushed stone since it was built; the owner reads and resets it
protected:
    void Write(ByteWriter& w) const override;
    bool Read(ByteReader& r) override;
private:
    Batch feed, done;
};

class TERRACORE_API Conveyor : public ProcessStage
{
public:
    Conveyor();
    void Take(Batch& io) override; // at the tail
    void Step(float dt, const BatchSink& out) override;
    double Mass() const override;
    double Gold() const override;
    Batch Drain() override;
    float Room() const;            // loose m3 the tail takes now
    int Cells() const { return int(cells.size()); }
    const Batch& Cell(int i) const { return cells[size_t(i)]; }
    float CellLength() const { return cell; }
    float Phase() const { return phase; }   // m the cells have moved from their place
    float Travel() const { return travel; } // m the belt has run
    float speed = 0.f;             // m/s
    float load = 0.f;              // 0..1 of the motor
    float flow = 0.f;              // kg/s over the head
    bool blocked = false;
protected:
    void Write(ByteWriter& w) const override;
    bool Read(ByteReader& r) override;
private:
    std::vector<Batch> cells;      // tail first
    float cell = 0.25f, phase = 0.f, travel = 0.f;
};

struct Concentrate { double sand = 0.0; double gold = 0.0; }; // kg of black sand, g of gold among it
inline double ConcentrateKg(const Concentrate& c) { return c.sand + c.gold * 0.001; }

class TERRACORE_API Sluice : public ProcessStage
{
public:
    void Take(Batch& io) override;
    void Step(float dt, const BatchSink& tail) override { Step(dt, tail, tail); }
    void Step(float dt, const BatchSink& tail, const BatchSink& mud); // stones and sand at the end, fines with the water
    double Mass() const override { return feed.Mass() + coarse.Mass() + fines.Mass() + ConcentrateKg(riffles); }
    double Gold() const override { return feed.Gold() + coarse.Gold() + fines.Gold() + riffles.gold; }
    Batch Drain() override;        // the riffles are emptied apart, with Collect
    Concentrate Collect();
    float Room() const;
    void SetValve(float open) { valve = Clamp(open, 0.f, 1.f); }
    float Valve() const { return valve; }
    const Concentrate& Riffles() const { return riffles; }
    const Batch& Feed() const { return feed; }
    double TakeWater();            // litres that left for good since the last call
    // Share of the free gold kept at this water (l/s), these solids (kg/s), clay (0..1) and filling of the riffles (0..1).
    static float Recovery(float water, float solids, float sticky, float filled);
    float recovery = 0.f;          // now
    float flow = 0.f;              // kg/s of solids
    bool blocked = false;
    double goldLost = 0.0;         // g that went out with the tailings, in all
protected:
    void Write(ByteWriter& w) const override;
    bool Read(ByteReader& r) override;
private:
    Batch feed, coarse, fines;
    Concentrate riffles;
    float valve = 0.f;
    double spent = 0.0;            // l
};

struct GoldBar { double gross = 0.0; double gold = 0.0; }; // g

class TERRACORE_API Furnace
{
public:
    // Takes what fits into the crucible; the rest stays in `c`. Only while cold enough to reach in, or empty.
    bool Charge(Concentrate& c);
    void SetBurner(bool on) { burner = on; }
    bool Burner() const { return burner; }
    bool CanPour() const;
    bool StartPour();              // false: not liquid, too cold, or the mould is not free
    void Step(float dt);
    bool BarReady() const;         // solid and cool enough to touch
    GoldBar TakeBar();
    Concentrate Unload();          // a charge that has never melted, for a furnace that is removed
    double TakeSlag();             // kg of cold slag
    double Mass() const;           // kg: charge, metal, slag
    double Gold() const;           // g: charge, metal, slag
    float Temperature() const { return heat; }     // C
    float Melted() const { return melted; }        // 0..1
    float Fill() const;                            // 0..1 of the crucible
    bool Pouring() const { return pouring; }
    const Concentrate& Inside() const { return charge; }
    const GoldBar& Mould() const { return bar; }
    float BarTemperature() const { return barHeat; }
    float BarSolid() const { return barSolid; }    // 0..1
    double Slag() const { return slag; }
    void Save(std::vector<uint8_t>& out) const;
    bool Load(const uint8_t* data, size_t size);
private:
    void Heat(float dt);
    void Pour(float dt);
    void Cool(float dt);
    Concentrate charge;
    float heat = GetProcessSettings().furnace.ambient, melted = 0.f;
    bool burner = false, pouring = false;
    GoldBar bar;
    float barHeat = GetProcessSettings().furnace.ambient, barSolid = 1.f;
    double slag = 0.0, slagGold = 0.0; // kg, g
};
} // namespace terra