// The processing plant: each machine alone, then the whole way from dug ore to a bar.
//   powershell -ExecutionPolicy Bypass -File Tools\test_core.ps1 -Test process -Dirs Process,Terrain
#include "Process/Process.h"
#include "Soil/SoilModel.h"

#include <cstdio>
#include <limits>

using namespace terra;

namespace
{
int failed = 0;
void Check(bool ok, const char* what) { if (!ok) ++failed; std::printf("    %s %s\n", ok ? "ok  " : "FAIL", what); }
bool Near(double a, double b, double rel = 1e-6) { return std::abs(a - b) <= rel * std::max(1.0, std::max(std::abs(a), std::abs(b))); }
const BatchSink kWall = [](Batch&) {};

struct Heap
{
    Batch got;
    double kg = 0.0;
    BatchSink Sink() { return [this](Batch& b) { got.Add(b.Split(1.0)); }; }
};
Batch Of(ESoil s, double kg, float moisture = 0.05f)
{
    SoilLoad l;
    const SoilMaterial& m = GetSoilModel().material[int(s)];
    l.volume[int(s)] = float(kg / (m.density / m.swell));
    l.moisture = moisture;
    return Batch::FromLoad(l);
}
double At(const Batch& b, ESoil s) { return b.mass[int(s)]; }

void Batches()
{
    std::printf("batches\n");
    SoilLoad l;
    l.volume[int(ESoil::GoldOre)] = 3.f; l.volume[int(ESoil::Clay)] = 1.f; l.moisture = 0.3f;
    Batch b = Batch::FromLoad(l);
    Check(Near(b.Mass(), l.Mass(), 1e-5) && Near(b.Volume(), l.Total(), 1e-5), "a load keeps its mass and volume");
    Check(Near(b.Gold(), 0.001 * At(b, ESoil::GoldOre) * GetProcessSettings().goldGrade[int(ESoil::GoldOre)]), "gold follows the grade of the ore");
    const Batch whole = b;
    Batch part = b.Split(0.37);
    Check(Near(part.Mass() + b.Mass(), whole.Mass()) && Near(part.Gold() + b.Gold(), whole.Gold()), "splitting loses nothing");
    b.Add(part);
    const SoilLoad back = b.ToLoad();
    Check(Near(back.volume[int(ESoil::GoldOre)], 3.0, 1e-5) && Near(back.moisture, 0.3, 1e-5), "and it goes back into a load unchanged");
}

void HopperTest()
{
    std::printf("hopper with grid\n");
    Hopper h;
    Batch rock = Of(ESoil::Rubble, 6000.0);
    h.Take(rock);
    const double in = h.Mass();
    Heap out;
    double fastest = 0.0;
    for (int i = 0; i < 60 * 300; ++i) { h.Step(1.f / 60.f, out.Sink()); fastest = std::max(fastest, double(h.flow)); }
    std::printf("    %.0f kg in, %.0f kg through, %.0f kg on the bars (%.0f %% closed), at most %.0f kg/s\n", in, out.got.Mass(), h.Oversize().Mass(), 100.f * h.Closed(), fastest);
    Check(h.Oversize().Mass() > 0.05 * in && h.Oversize().Mass() < 0.2 * in, "big stones stay on the bars");
    Check(Near(out.got.Mass() + h.Mass(), in), "mass is kept");
    Check(fastest < GetProcessSettings().hopper.feedRate[1] * 1.01, "the feeder limits the flow");
    const Batch cleared = h.ClearGrid();
    Check(cleared.Mass() > 0.0 && h.Closed() == 0.f && Near(cleared.Mass() + out.got.Mass(), in), "the grid can be cleared");

    // Too many stones close the grid.
    Hopper shut;
    double fed = 0.0;
    Heap less;
    for (int i = 0; i < 60 * 1200; ++i)
    {
        Batch more = Of(ESoil::Rubble, 40.0);
        const double had = more.Mass();
        shut.Take(more);
        fed += had - more.Mass();
        shut.Step(1.f / 60.f, less.Sink());
    }
    Check(shut.Closed() > 0.99f && shut.flow < 0.1f, "a grid full of stones lets nothing through");
    Check(Near(fed, shut.Mass() + less.got.Mass()), "and nothing is lost");

    // More than fits is refused.
    Hopper small;
    Batch lot = Of(ESoil::Sand, 60000.0);
    small.Take(lot);
    Check(lot.Mass() > 40000.0 && Near(lot.Mass() + small.Mass(), 60000.0, 1e-5), "what does not fit stays outside");

    Hopper dry, wet;
    Batch a = Of(ESoil::Clay, 4000.0, 0.02f), b = Of(ESoil::Clay, 4000.0, 0.6f);
    dry.Take(a); wet.Take(b);
    Heap d, w;
    for (int i = 0; i < 60 * 20; ++i) { dry.Step(1.f / 60.f, d.Sink()); wet.Step(1.f / 60.f, w.Sink()); }
    std::printf("    clay in 20 s: %.0f kg dry, %.0f kg wet\n", d.got.Mass(), w.got.Mass());
    Check(w.got.Mass() < 0.5 * d.got.Mass(), "wet clay clings and comes slowly");
    Check(dry.Oversize().Empty(), "soft clods break on the bars");

    Hopper stuck;
    Batch s = Of(ESoil::Sand, 3000.0);
    stuck.Take(s);
    for (int i = 0; i < 600; ++i) stuck.Step(1.f / 60.f, kWall);
    Check(stuck.blocked && stuck.flow == 0.f && Near(stuck.Mass(), 3000.0, 1e-5), "with nobody behind, everything stays in the bin");
}

void CrusherTest()
{
    std::printf("crusher\n");
    double rate[2];
    int k = 0;
    for (ESoil s : {ESoil::Bedrock, ESoil::Rubble})
    {
        Crusher c;
        Batch rock = Of(s, 3000.0);
        c.Take(rock);
        const double in = c.Mass();
        Heap out;
        float load = 0.f;
        for (int i = 0; i < 60 * 12; ++i) { c.Step(1.f / 60.f, out.Sink()); load = std::max(load, c.load); }
        rate[k++] = out.got.Mass() / 12.0;
        std::printf("    %s: %.0f kg/s, motor %.0f %%\n", s == ESoil::Bedrock ? "rock" : "rubble", rate[k - 1], load * 100.f);
        Check(At(out.got, ESoil::Bedrock) == 0.0 && At(out.got, ESoil::Rubble) == 0.0 && At(out.got, ESoil::Gravel) > 0.0, "rock comes out as gravel");
        Check(Near(out.got.Mass() + c.Mass(), in), "mass is kept");
        Check(c.crushedM3 > 0.0, "and is counted");
    }
    Check(rate[0] < 0.8 * rate[1], "solid rock takes longer than rubble");
    Crusher ore;
    Batch g = Of(ESoil::GoldOre, 2000.0);
    ore.Take(g);
    const double gold = ore.Gold();
    Heap out;
    for (int i = 0; i < 60 * 60; ++i) ore.Step(1.f / 60.f, out.Sink());
    Check(At(out.got, ESoil::GoldOre) > 1999.0 && Near(out.got.Gold(), gold), "ore stays ore and keeps its gold");
    Check(out.got.freeGold > 0.9 * gold, "crushing frees the gold");
    Check(ore.speed == 0.f, "empty, it runs down");
    Crusher stuck;
    Batch r = Of(ESoil::Rubble, 5000.0);
    stuck.Take(r);
    for (int i = 0; i < 60 * 60; ++i) stuck.Step(1.f / 60.f, kWall);
    Check(stuck.blocked && stuck.speed == 0.f && Near(stuck.Mass(), 5000.0, 1e-5), "a blocked outlet stops the jaws and keeps the load");
    Batch flood = Of(ESoil::Rubble, 50000.0);
    stuck.Take(flood);
    Check(stuck.Room() < 0.01f && flood.Mass() > 35000.0, "an overfull feed box takes no more");
}

void ConveyorTest()
{
    std::printf("conveyor\n");
    const ConveyorSettings& set = GetProcessSettings().conveyor;
    Conveyor a, b, c;
    Heap out;
    const BatchSink toB = [&](Batch& x) { b.Take(x); }, toC = [&](Batch& x) { c.Take(x); };
    double fed = 0.0, first = -1.0;
    for (int i = 0; i < 60 * 60; ++i)
    {
        Batch x = Of(ESoil::Sand, 5.0); // 300 kg/s offered
        const double had = x.Mass();
        a.Take(x);
        fed += had - x.Mass();
        a.Step(1.f / 60.f, toB); b.Step(1.f / 60.f, toC); c.Step(1.f / 60.f, out.Sink());
        if (first < 0.0 && out.got.Mass() > 0.0) first = i / 60.0;
    }
    const double most = set.section * set.speed * GetSoilModel().material[int(ESoil::Sand)].density / GetSoilModel().material[int(ESoil::Sand)].swell;
    std::printf("    three belts: first sand after %.1f s, %.0f kg/s of %.0f possible\n", first, out.got.Mass() / (60.0 - first), most);
    Check(first > 3.0 * set.length / set.speed * 0.8 && first < 3.0 * set.length / set.speed * 1.4, "the load travels at the speed of the belt");
    Check(out.got.Mass() / (60.0 - first) < 1.02 * most && out.got.Mass() / (60.0 - first) > 0.85 * most, "and no faster than the belt can carry");
    Check(Near(fed, a.Mass() + b.Mass() + c.Mass() + out.got.Mass()), "mass is kept over three belts");
    // The last belt meets a wall: all three stop, full, and start again.
    for (int i = 0; i < 60 * 30; ++i)
    {
        Batch x = Of(ESoil::Sand, 5.0);
        const double had = x.Mass();
        a.Take(x);
        fed += had - x.Mass();
        a.Step(1.f / 60.f, toB); b.Step(1.f / 60.f, toC); c.Step(1.f / 60.f, kWall);
    }
    Check(a.blocked && b.blocked && c.blocked && a.speed == 0.f && a.Room() < 1e-4f, "a blocked end stops the whole line");
    Check(Near(fed, a.Mass() + b.Mass() + c.Mass() + out.got.Mass()), "and nothing falls off");
    for (int i = 0; i < 60 * 60; ++i) { a.Step(1.f / 60.f, toB); b.Step(1.f / 60.f, toC); c.Step(1.f / 60.f, out.Sink()); }
    Check(Near(out.got.Mass(), fed) && a.Mass() + b.Mass() + c.Mass() < 1e-6, "then it runs empty");
    ProcessSettings weak = GetProcessSettings(), old = weak;
    weak.conveyor.power = 1500.f;
    SetProcessSettings(weak);
    Conveyor slow;
    float speed = 0.f;
    for (int i = 0; i < 60 * 30; ++i) { Batch x = Of(ESoil::Gravel, 5.0); slow.Take(x); slow.Step(1.f / 60.f, out.Sink()); speed = slow.speed; }
    SetProcessSettings(old);
    std::printf("    with a 1.5 kW motor: %.2f m/s\n", speed);
    Check(speed > 0.05f && speed < 0.8f * set.speed, "a heavy load slows a weak motor");
    // The size of the step must not matter much.
    Conveyor coarse;
    Batch x = Of(ESoil::Sand, 60.0);
    const double had = x.Mass();
    coarse.Take(x);
    Heap end;
    for (int i = 0; i < 20; ++i) coarse.Step(0.5f, end.Sink());
    Check(Near(end.got.Mass() + x.Mass(), had), "long frames lose nothing");
}

struct Washed { double got = 0, in = 0, share = 0; };
Washed Wash(double perSecond, float valve, ESoil with, double part, float moisture, bool crush)
{
    Sluice s;
    s.SetValve(valve);
    Heap out;
    Washed r;
    double kg = 0.0;
    for (int i = 0; i < 60 * 40; ++i)
    {
        Batch b = Of(ESoil::GoldOre, perSecond / 60.0 * (1.0 - part), moisture);
        if (part > 0.0) b.Add(Of(with, perSecond / 60.0 * part, moisture));
        if (crush) { b.freeGold += 0.9 * b.lockedGold; b.lockedGold *= 0.1; }
        const double g = b.Gold(), m = b.Mass();
        s.Take(b);
        r.in += g - b.Gold();
        kg += m - b.Mass();
        s.Step(1.f / 60.f, out.Sink());
    }
    if (!Near(kg, s.Mass() + out.got.Mass()) || !Near(r.in, s.Gold() + out.got.Gold())) Check(false, "the sluice loses mass or gold");
    r.got = s.Riffles().gold;
    r.share = r.in - s.Feed().Gold() > 0 ? r.got / (r.in - s.Feed().Gold()) : 0;
    return r;
}

void SluiceTest()
{
    std::printf("sluice\n");
    const Washed good = Wash(55, 1.f, ESoil::Clay, 0, 0.1f, true), raw = Wash(55, 1.f, ESoil::Clay, 0, 0.1f, false);
    const Washed fast = Wash(140, 1.f, ESoil::Clay, 0, 0.1f, true), little = Wash(55, 0.5f, ESoil::Clay, 0, 0.1f, true);
    const Washed dryClay = Wash(55, 1.f, ESoil::Clay, 0.5, 0.02f, true), clay = Wash(55, 1.f, ESoil::Clay, 0.5, 0.5f, true), off = Wash(55, 0.f, ESoil::Clay, 0, 0.1f, true);
    std::printf("    kept: %.0f %% crushed, %.0f %% uncrushed, %.0f %% fed too fast, %.0f %% with half the water, %.0f / %.0f %% with dry / wet clay\n",
        100 * good.share, 100 * raw.share, 100 * fast.share, 100 * little.share, 100 * dryClay.share, 100 * clay.share);
    Check(good.share > 0.8 && good.share < 0.95, "crushed ore, right feed: most gold is kept");
    Check(raw.share < good.share - 0.15, "uncrushed ore gives much less");
    Check(fast.share < good.share - 0.05, "feeding too fast loses gold");
    Check(little.share < 0.5 * good.share, "so does too little water");
    Check(clay.share < 0.8 * dryClay.share, "and wet clay");
    Check(off.got == 0.0, "without water nothing happens");
    ProcessSettings flood = GetProcessSettings(), old = flood;
    flood.sluice.water = 480.f;
    SetProcessSettings(flood);
    const Washed torrent = Wash(55, 1.f, ESoil::Clay, 0, 0.1f, true);
    SetProcessSettings(old);
    Check(torrent.share < 0.5 * good.share, "too much water washes the gold out");

    // Tailings: washed ore is no ore any more, the fines leave as mud, the water is counted.
    Sluice s;
    s.SetValve(1.f);
    Heap tail, mud;
    double in = 0.0;
    int full = -1;
    for (int i = 0; i < 60 * 1500; ++i)
    {
        Batch b = Of(ESoil::GoldOre, 1.0);
        const double had = b.Mass();
        s.Take(b);
        in += had - b.Mass();
        s.Step(1.f / 60.f, tail.Sink(), mud.Sink());
        if (full < 0 && s.Riffles().sand >= GetProcessSettings().sluice.riffleLimit) full = i / 60;
    }
    Check(At(tail.got, ESoil::GoldOre) == 0.0 && At(tail.got, ESoil::Gravel) > 0.0 && At(tail.got, ESoil::Sand) > 0.0 && At(mud.got, ESoil::Mud) > 0.0 && mud.got.Mass() == At(mud.got, ESoil::Mud),
        "tailings are gravel, sand and mud, never ore");
    Check(Near(in, s.Mass() + tail.got.Mass() + mud.got.Mass()), "and weigh what went in");
    std::printf("    riffles full after %d s, recovery then %.0f %%\n", full, 100.f * s.recovery);
    Check(full > 0 && s.recovery < 0.01f, "full riffles keep no more gold");
    Check(Near(s.TakeWater(), GetProcessSettings().sluice.water * 0.1 * 1500.0, 1e-3) && s.TakeWater() == 0.0, "the water that leaves is counted once");
    const double before = s.Riffles().gold;
    const Concentrate c = s.Collect();
    Check(c.gold == before && c.sand > 0.0 && s.Riffles().sand == 0.0, "the concentrate can be collected");
    Sluice stuck;
    stuck.SetValve(1.f);
    for (int i = 0; i < 6000; ++i) { Batch b = Of(ESoil::GoldOre, 1.0); stuck.Take(b); stuck.Step(1.f / 60.f, kWall); }
    Check(stuck.blocked && stuck.Room() < 0.01f, "blocked tailings stop it");
}

void FurnaceTest()
{
    std::printf("furnace\n");
    Furnace f;
    Concentrate c;
    c.sand = 12.0; c.gold = 500.0;
    const double kg = ConcentrateKg(c);
    Check(f.Charge(c) && ConcentrateKg(c) == 0.0, "the crucible is charged");
    Check(!f.StartPour(), "cold metal cannot be poured");
    f.SetBurner(true);
    double t = 0.0, melt = -1.0;
    bool steady = true;
    while (!f.CanPour() && t < 2000.0)
    {
        f.Step(1.f / 60.f);
        t += 1.0 / 60.0;
        if (melt < 0.0 && f.Melted() > 0.f) melt = t;
        if (f.Melted() > 0.01f && f.Melted() < 0.99f) steady = steady && std::abs(f.Temperature() - GetProcessSettings().furnace.meltingPoint) < 1.f;
    }
    std::printf("    melting starts after %.0f s, ready to pour after %.0f s at %.0f C\n", melt, t, f.Temperature());
    Check(melt > 10.0 && t < 240.0, "it melts in a reasonable time");
    Check(steady, "the temperature stands still while it melts");
    for (int i = 0; i < 60 * 120; ++i) f.Step(1.f / 60.f);
    Check(f.Temperature() < GetProcessSettings().furnace.setPoint + 1.f, "the burner is throttled at its limit");
    Check(f.StartPour(), "it can be poured");
    int n = 0;
    while (f.Pouring() && n < 6000) { f.Step(1.f / 60.f); ++n; }
    Check(!f.BarReady() && f.TakeBar().gross == 0.0, "a hot bar cannot be taken");
    double cool = 0.0;
    while (!f.BarReady() && cool < 2000.0) { f.Step(1.f / 60.f); cool += 1.0 / 60.0; }
    std::printf("    poured in %.0f s, cold after %.0f s\n", n / 60.0, cool);
    Check(Near(f.Mass(), kg) && Near(f.Gold(), 500.0), "metal and slag weigh what was charged");
    const GoldBar bar = f.TakeBar();
    std::printf("    bar %.1f g with %.1f g of gold, slag %.2f kg\n", bar.gross, bar.gold, f.Slag());
    Check(bar.gold > 490.0 && bar.gold < 500.0 && Near(bar.gold / bar.gross, GetProcessSettings().furnace.fineness), "the bar has the right fineness");
    Check(Near(bar.gross * 0.001 + f.TakeSlag(), kg), "nothing is lost");

    Furnace cold;
    c.sand = 12.0; c.gold = 100.0;
    cold.Charge(c);
    cold.SetBurner(true);
    for (int i = 0; i < 60 * 25; ++i) cold.Step(1.f / 60.f);
    cold.SetBurner(false);
    const float hot = cold.Temperature();
    for (int i = 0; i < 60 * 3000; ++i) cold.Step(1.f / 60.f);
    Check(hot > 300.f && cold.Temperature() < 40.f && cold.Melted() == 0.f, "without the burner it cools down again");
    Concentrate more;
    more.sand = 100.0;
    cold.Charge(more);
    Check(cold.Fill() >= 0.999f && more.sand > 90.0, "an overfull crucible takes no more");
}

void Chain()
{
    std::printf("whole chain: 30 t of ore\n");
    Hopper hopper; Crusher crusher; Conveyor one, two; Sluice sluice; Furnace furnace;
    sluice.SetValve(1.f);
    Batch truck = Of(ESoil::GoldOre, 28000.0, 0.1f);
    truck.Add(Of(ESoil::Topsoil, 2000.0, 0.2f));
    const double kg = truck.Mass(), gold = truck.Gold();
    Heap tail, mud;
    double t = 0.0;
    int cleared = 0;
    Concentrate all;
    for (; t < 3600.0; t += 1.0 / 60.0)
    {
        hopper.Take(truck);
        hopper.Step(1.f / 60.f, [&](Batch& b) { one.Take(b); });
        one.Step(1.f / 60.f, [&](Batch& b) { crusher.Take(b); });
        crusher.Step(1.f / 60.f, [&](Batch& b) { two.Take(b); });
        two.Step(1.f / 60.f, [&](Batch& b) { sluice.Take(b); });
        sluice.Step(1.f / 60.f, tail.Sink(), mud.Sink());
        if (hopper.Closed() > 0.9f || (truck.Empty() && hopper.Pile().Mass() < 1.0 && !hopper.Oversize().Empty())) // the player takes the stones off and tips them into the crusher
        {
            Batch stones = hopper.ClearGrid();
            crusher.Take(stones);
            hopper.Take(stones);
            ++cleared;
        }
        if (sluice.Riffles().sand > 9.0) { const Concentrate c = sluice.Collect(); all.sand += c.sand; all.gold += c.gold; }
        if (truck.Empty() && hopper.Mass() + one.Mass() + crusher.Mass() + two.Mass() + sluice.Feed().Mass() < 0.5) break;
    }
    const Concentrate c = sluice.Collect();
    all.sand += c.sand; all.gold += c.gold;
    const double rest = truck.Mass() + hopper.Mass() + one.Mass() + crusher.Mass() + two.Mass() + sluice.Mass();
    const double restGold = truck.Gold() + hopper.Gold() + one.Gold() + crusher.Gold() + two.Gold() + sluice.Gold();
    Check(Near(kg, rest + tail.got.Mass() + mud.got.Mass() + ConcentrateKg(all), 1e-7), "mass: tailings, mud and concentrate weigh what was dug");
    Check(Near(gold, restGold + tail.got.Gold() + mud.got.Gold() + all.gold, 1e-7), "gold: every gram is accounted for");
    std::printf("    %.0f s, grid cleared %d times; %.0f g of gold in the ground, %.0f g collected (%.0f %%), %.1f kg of black sand\n", t, cleared, gold, all.gold, 100 * all.gold / gold, all.sand);
    Check(rest < 1.0 && all.gold > 0.7 * gold, "the plant runs empty and keeps most of the gold");
    double bars = 0.0, gross = 0.0;
    const double collected = all.gold;
    for (int k = 0; k < 4 && ConcentrateKg(all) > 1e-6; ++k)
    {
        furnace.Charge(all);
        furnace.SetBurner(true);
        for (int i = 0; i < 60 * 400 && !furnace.StartPour(); ++i) furnace.Step(1.f / 60.f);
        for (int i = 0; i < 60 * 400 && !furnace.BarReady(); ++i) furnace.Step(1.f / 60.f);
        const GoldBar b = furnace.TakeBar();
        bars += b.gold; gross += b.gross;
        furnace.SetBurner(false);
    }
    std::printf("    bars: %.0f g, %.0f g of gold\n", gross, bars);
    Check(Near(bars, collected * (1.0 - GetProcessSettings().furnace.slagLoss), 1e-6), "the bars hold the collected gold less the slag");
}

void SaveTest()
{
    std::printf("saving\n");
    Hopper h; Crusher c; Conveyor b; Sluice s; Furnace f;
    s.SetValve(1.f);
    h.SetGate(2);
    Batch ore = Of(ESoil::GoldOre, 9000.0);
    h.Take(ore);
    Heap out;
    const auto run = [&](float seconds)
    {
        for (int i = 0; i < int(seconds * 60.f); ++i)
        {
            h.Step(1.f / 60.f, [&](Batch& x) { c.Take(x); });
            c.Step(1.f / 60.f, [&](Batch& x) { b.Take(x); });
            b.Step(1.f / 60.f, [&](Batch& x) { s.Take(x); });
            s.Step(1.f / 60.f, out.Sink());
            f.Step(1.f / 60.f);
        }
    };
    Concentrate k;
    k.sand = 5.0; k.gold = 80.0;
    f.Charge(k);
    f.SetBurner(true);
    run(25.f);
    std::vector<uint8_t> data[5];
    h.Save(data[0]); c.Save(data[1]); b.Save(data[2]); s.Save(data[3]); f.Save(data[4]);
    Hopper h2; Crusher c2; Conveyor b2; Sluice s2; Furnace f2;
    Check(h2.Load(data[0].data(), data[0].size()) && c2.Load(data[1].data(), data[1].size()) && b2.Load(data[2].data(), data[2].size()) && s2.Load(data[3].data(), data[3].size())
        && f2.Load(data[4].data(), data[4].size()), "every machine loads what it saved");
    Check(Near(h2.Mass(), h.Mass(), 1e-12) && Near(c2.Mass(), c.Mass(), 1e-12) && Near(b2.Mass(), b.Mass(), 1e-12) && Near(s2.Mass(), s.Mass(), 1e-12) && Near(f2.Mass(), f.Mass(), 1e-12)
        && Near(s2.Gold(), s.Gold(), 1e-12) && h2.Gate() == 2 && f2.Temperature() == f.Temperature() && f2.Burner(), "with the same contents");
    std::vector<uint8_t> cut(data[3].begin(), data[3].end() - 3), bad = data[0];
    const double nan = std::numeric_limits<double>::quiet_NaN();
    std::memcpy(bad.data() + 1, &nan, sizeof nan);
    const double was = s2.Mass(), had = h2.Mass();
    Check(!s2.Load(cut.data(), cut.size()) && s2.Mass() == was && !h2.Load(bad.data(), bad.size()) && h2.Mass() == had && !f2.Load(nullptr, 0), "bad data is refused and changes nothing");
}

void Settings()
{
    std::printf("settings\n");
    const ProcessSettings good;
    std::string why;
    Check(CheckProcessSettings(good, &why), "the defaults are valid");
    int count = 0, refused = 0;
    // Every number, one after the other, made impossible.
    ForProcessSettings(good, [&](const char*, float, float, float) { ++count; });
    for (int i = 0; i < count; ++i)
        for (int way = 0; way < 3; ++way)
        {
            ProcessSettings s;
            int k = 0;
            ForProcessSettings(s, [&](const char*, float& v, float lo, float hi) { if (k++ == i) v = way == 0 ? lo - 1.f : way == 1 ? hi * 2.f + 1.f : std::numeric_limits<float>::quiet_NaN(); });
            refused += CheckProcessSettings(s) ? 0 : 1;
        }
    std::printf("    %d numbers, %d of %d impossible values refused\n", count, refused, 3 * count);
    Check(refused == 3 * count, "every impossible number is refused");
    ProcessSettings s = good;
    s.furnace.burner = 2000.f;
    Check(!CheckProcessSettings(s, &why) && why.find("burner") != std::string::npos, "a burner too weak to melt gold");
    s = good; s.furnace.pourPoint = s.furnace.setPoint + 10.f;
    Check(!CheckProcessSettings(s), "a pouring point that is never reached");
    s = good; s.conveyor.rise = s.conveyor.length;
    Check(!CheckProcessSettings(s), "a vertical belt");
    s = good; s.sluice.bestDilution = 0.9f;
    Check(!CheckProcessSettings(s), "a sluice that separates more than its water carries");
    s = good; s.goldGrade[int(ESoil::Gravel)] = 5.f;
    Check(!CheckProcessSettings(s), "gold in the gravel that the crusher makes");
    s = good; s.crusher.maxRate = -5.f;
    Check(!SetProcessSettings(s, &why) && GetProcessSettings().crusher.maxRate == good.crusher.maxRate && !why.empty(), "refused settings leave the old ones in use");
}
} // namespace

int main()
{
    Batches();
    HopperTest();
    CrusherTest();
    ConveyorTest();
    SluiceTest();
    FurnaceTest();
    Chain();
    SaveTest();
    Settings();
    std::printf("%s: %d failed\n", failed ? "FAILED" : "PASSED", failed);
    return failed;
}