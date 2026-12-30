// Internal to the terrain module (and its test). Everyone else uses ITerrain.
#pragma once

#include "ITerrain.h"
#include "Soil/SoilModel.h"
#include "TerrainPool.h"
#include "TerrainView.h"

#include <cstdlib>

namespace terra
{
constexpr float kDatum = -100.f;       // bedrock mass is counted from this elevation
constexpr float kSoilStorage = 0.12f;  // m of water held by the top soil at moisture 1 (0.3 m, 40% pores)
// Rain, infiltration and drying run this much faster than real time, so weather matters in a play
// session. Flowing water itself runs in real time.
constexpr float kHydroSpeed = 30.f;
constexpr int kBlock = 64;             // simulation block and render chunk, cells

struct SoilFast { float tanRepose, tanPhi, cohesion, kc, kphi, invN; };
struct SoilTable
{
    static constexpr int kLevels = 32;
    SoilFast fast[kSoilCount][kLevels + 1];
    float density[kSoilCount], swell[kSoilCount], shrink[kSoilCount], perm[kSoilCount];
    bool hard[kSoilCount];     // only canCutRock edges and Fracture remove it
    bool granular[kSoilCount];
    SoilTable();
    const SoilFast& Get(int s, float m) const { return fast[s][static_cast<int>(Clamp(m, 0.f, 1.f) * kLevels + 0.5f)]; }
};
const SoilTable& Soils();
void RefreshSoils();

constexpr int kMaxClods = 4000;
constexpr int kTileCells = 8;          // clods are indexed by 2 m tiles
constexpr float kToolDt = 1.f / 120.f; // CutEdge is called once per physics substep

inline uint8_t MarkAngle(float x, float y)
{
    float a = std::atan2(y, x);
    if (a < 0.f) a += kPi;
    return static_cast<uint8_t>(1.f + Clamp(a / kPi, 0.f, 1.f) * 254.f);
}

constexpr int kBankLayers = 4;
constexpr uint8_t kNoSoil = 255;
// Soils that can lie mixed in one column. With two of them a blade that pushed clay over sand on topsoil turned one into another.
constexpr int kLooseSoils = 4;

// One vertical column. Bank layers go from the top (0) down to bedrock and only ever shrink.
// Loose amounts are bank-equivalent metres: mass = amount * bank density, whatever the compaction.
struct Column
{
    float rock = 0.f;
    float bank[kBankLayers] = {};
    float loose[kLooseSoils] = {};
    uint8_t bankSoil[kBankLayers] = {};
    uint8_t looseSoil[kLooseSoils] = {kNoSoil, kNoSoil, kNoSoil, kNoSoil};
};
static_assert(sizeof(Column) == 44, "saved to disk");
inline float LooseSum(const Column& c) { return (c.loose[0] + c.loose[1]) + (c.loose[2] + c.loose[3]); }

struct Mix { float eq[kSoilCount] = {}; bool any = false; void Add(int s, float v) { eq[s] += v; any = true; } };

// All per-cell state. Separate from Terrain so that Load can build a new one and swap.
struct Grid
{
    int nx = 0, ny = 0;
    float cell = 0.25f;
    Vec3 origin;
    std::vector<Column> col;
    std::vector<float> h;        // cached top of the soil
    std::vector<float> water, moisture, comp;
    std::vector<uint8_t> grass;
    std::vector<int8_t> ground;  // ground water, -127 parched .. 0 .. 127 waterlogged; from the generator, never changes
    std::vector<uint8_t> stony;  // 1: big stones lie in the gravel of this column; from the generator
    std::vector<uint8_t> film;    // water that clings to the surface, 255 = just under water; for the look only, not saved
    std::vector<uint8_t> dir;     // direction of the marks left by tools, see TerrainVertex; not saved
    std::vector<uint8_t> touched; // differs from the generated world (saved)
    struct Spring { int cell; float depth; };
    std::vector<Spring> springs;
    void Allocate(const TerrainConfig& cfg);
};
// Moisture that the top of a column returns to between rains: what the soil holds, drier or wetter with the place.
float RestMoisture(int soil, int8_t ground);
void GenerateGrid(const TerrainConfig& cfg, Grid& g, TerrainPool& pool);

inline float LooseHeight(const Column& c, float comp)
{
    const SoilTable& t = Soils();
    float s = 0.f;
    for (int k = 0; k < kLooseSoils; ++k)
        if (c.loose[k] > 0.f) s += c.loose[k] * Lerp(t.swell[c.looseSoil[k]], t.shrink[c.looseSoil[k]], comp);
    return s;
}
inline float BankTop(const Column& c) { return c.rock + (c.bank[0] + c.bank[1] + c.bank[2] + c.bank[3]); }
inline float ColumnHeight(const Column& c, float comp) { return BankTop(c) + LooseHeight(c, comp); }
inline int TopBankSoil(const Column& c)
{
    for (int k = 0; k < kBankLayers; ++k) if (c.bank[k] > 0.f) return c.bankSoil[k];
    return static_cast<int>(ESoil::Bedrock);
}
inline int LooseSoil(const Column& c)
{
    int big = 0;
    for (int k = 1; k < kLooseSoils; ++k) if (c.loose[k] > c.loose[big]) big = k;
    return c.looseSoil[big];
}
inline int SurfaceSoil(const Column& c)
{
    return LooseSum(c) > 0.015f ? LooseSoil(c) : TopBankSoil(c);
}

void LayLoose(Column& c, int soil, float eq); // TerrainTools.cpp

class GrainSim;
class LaidDown;
class GrainField;
class Terrain final : public ITerrain
{
    friend class GrainSim; // takes soil out of the columns and puts it back
    friend class LaidDown;
public:
    explicit Terrain(const TerrainConfig& cfg);
    ~Terrain() override;                        // GrainTools.cpp
    // Loose soil as grains, when switched on: a field made for this terrain sets this. Null: all stays in columns.
    GrainSim* grains = nullptr;
    void OwnGrains(int capacity, int threads);
    void PourFrom(const Vec3& pos, float radius, const Vec3& vel, const SoilLoad& load); // vel: of grains only

    int CellsX() const override { return g.nx; }
    int CellsY() const override { return g.ny; }
    float CellSize() const override { return g.cell; }
    Vec3 Origin() const override { return g.origin; }
    float HeightAt(float x, float y) const override;
    TerrainSample Sample(float x, float y) const override;
    TerrainHit Raycast(const Vec3& from, const Vec3& dir, float maxDistance) const override;
    ESoil SoilAtDepth(float x, float y, float depth) const override;

    EdgeResult CutEdge(const EdgeStroke& stroke) override;
    void Deposit(const Vec3& pos, float radius, const SoilLoad& load) override;
    float Compact(const Vec3& pos, float radius, float pressurePa, float dt) override;
    float Press(const Vec3& pos, float radius, float pressurePa, float packPa, float dt);
    void Shear(const Vec3& pos, float radius, const Vec3& slipVelocity, float normalForce, float dt) override;
    float Fracture(const Vec3& pos, float radius, float energyJ) override;
    void SetHeight(int cx, int cy, float height) override;

    void Step(float dt) override;
    void SetRain(float mmPerHour) override { rain = Clamp(mmPerHour, 0.f, 300.f); }
    float Rain() const override { return rain; }
    void AddWater(const Vec3& pos, float radius, float volume) override;

    int ChunkCells() const override { return kBlock; }
    void ConsumeDirtyChunks(std::vector<int>& out) override;
    const std::vector<Clod>& Clods() const override { return clods; }
    double TotalMass() const override;
    void Save(std::vector<uint8_t>& out) const override;
    std::function<void(std::vector<uint8_t>&)> SaveLater() const override;
    bool Load(const uint8_t* data, size_t size) override;

    // Extra access for the test.
    Grid& Data() { return g; }
    void Refresh(int i) { if (undo) { g.touched[i] = 1; return; } g.h[i] = ColumnHeight(g.col[i], g.comp[i]); Changed(i); }
    double WaterLost() const { return waterLost; } // m3 evaporated, percolated or gone over the border
    int AwakeWaterBlocks() const { return awakeCount; }
    void ReadPatch(int x0, int y0, int countX, int countY, int stride, TerrainVertex* out) const;
    uint32_t SoilVersion(int chunk) const { return soilVersion[chunk]; }
    uint32_t LookVersion(int chunk) const { return lookVersion[chunk]; }
    const std::vector<ClodMotion>& Motion() const { return motion; }
    void TakeEvents(std::vector<SoilEvent>& out) { out.clear(); out.swap(events); }
    void Spawn(const Vec3& pos, const Vec3& vel, float radius, ESoil soil, float moisture) { AddClod(pos, vel, radius, static_cast<int>(soil), moisture); }
    size_t QueuedCells() const { return queue.size(); }

private:
    struct Block
    {
        double lastHydro = 0.0;   // simulation time of the last moisture update
        float focusUntil = -1.f;  // tools worked here: water gets priority
        float waterDrift = 0.f, moistDrift = 0.f, soaked = 0.f;
        float erodeDebt = 0.f;
        float maxH = 0.f;         // upper bound of h, for ray casts
        float maxWater = 10.f;    // deepest cell at the last scan
        double waterSum = -1.0;   // total depth when the water was last sent to the renderer
        bool anyWet = false;
        uint8_t wetLo[kBlock] = {}, wetHi[kBlock] = {}; // wet cells of each row, [lo, hi), local
        uint8_t runLo[kBlock] = {}, runHi[kBlock] = {}; // cells to compute: the wet ones and their neighbours
        uint8_t awake = 0, quiet = 0, processed = 0;
        uint8_t soft = 0;         // something disturbed ground in it: running water can take it
        uint8_t settled = 0;      // dry and at its resting moisture: nothing to update until disturbed
    };

    void ResetRuntime();
    int CellAt(float x, float y) const;
    int BlockOf(int i) const { return (i / g.nx / kBlock) * bx + (i % g.nx) / kBlock; }
    template <class F> void ForDisc(const Vec3& p, float r, F&& fn) const; // fn(index, distance)
    void MarkDirty(int x, int y, bool onlyWater = false);
    void Changed(int i);        // height or surface changed: render, save, collapse and water wake up
    void Push(int i) { if (!queued[i]) { queued[i] = 1; queue.push_back(i); } }
    void WakeFar(int i);        // crest cells whose stability depends on this one
    float TakeTop(int i, float height, bool cutRock, Mix& out, bool& hitRock); // returns height removed
    void AddLoose(int i, const Mix& m, float moisture);
    void WearGrass(int i, float amount);
    void AddLooseOne(int i, int soil, float eq, float moisture);
    void Spread(const Vec3& pos, float radius, const Mix& volumes, float moisture); // bank m3 per soil
    // TerrainClods.cpp
    void AddClod(const Vec3& pos, const Vec3& vel, float radius, int soil, float moisture);
    void Shed(Mix& bankVolumes, float share, const GrainMix* mix, const Vec3& pos, const Vec3& vel, float spread, float moisture);
    void Report(SoilEvent::Kind kind, const Vec3& pos, const Vec3& vel, float spread, float volume, int soil, float moisture);
    void SpreadThin(const Vec3& pos, const Mix& volumes, float moist);
    void FlushPockets(bool all);
    void SettleClod(size_t k);
    void CrumbleClod(size_t k, float rise = 0.03f); // rise: m that a cell may come up in a step
    void PressClods(const Vec3& pos, float radius);
    void SweepClods(const EdgeStroke& st, const Vec3& f, float band, const Vec3& toolVel, float& room, SoilLoad& picked, float& moistSum);
    void IndexClods();
    template <class F> void ForClods(const Vec3& p, float r, F&& fn);
    float Random();             // 0..1, deterministic

    void Collapse(int budget);
    float RoomUnder(int i) const;               // m that the ground may still rise there: 1e9 unless a machine stands over it
    void CollapseCell(int i);
    float Raised(int i);                        // m that a column is higher than when first asked for since the last slides
    void StepClods(float dt);
    void StepHydrology();
    void StepWater(float dt);
    float WaterDt() const;
    void WakeWater(int block);
    void SeepMud(int i, float seconds);
    void FluxPass(int b, float dt);
    void LimitPass(int b, float dt);
    void MovePass(int b, float dt, float& maxChange, float& maxFlux);
    void FindRuns(int b);
    void SoakBanks(int i, const float* cap);
    // TerrainErosion.cpp
    float* SiltOf(int soil);
    double SiltMass() const;
    void CarrySilt(float dt);
    void ErodeAndSettle(float step);
    float Scour(int i, float amount, Mix& out);
    void Undercut(int j, int i, float amount);

    SoilModelUse materials;              // first: they cannot change from here on
    TerrainConfig cfg;
    TerrainPool pool;
    Grid g;
    // Water flux per unit width (qy has one row of padding first), outflow limiter, last depth change.
    std::vector<float> qx, qy, limit, dw;
    // Soil in the water, kg/m2 per cell and soil. Made when a soil first gets into the water; pages never used cost nothing.
    struct Freed { void operator()(float* p) const { std::free(p); } };
    std::unique_ptr<float[], Freed> silt[kSoilCount];
    std::vector<uint16_t> siltIn;        // per block: bit for every soil in its water
    std::vector<int> carryList;
    std::vector<float> carried;
    std::vector<uint8_t> queued, blocked;
    std::vector<int> queue, working, blockedCells;
    std::vector<Block> blocks;
    int bx = 0, by = 0;                  // simulation blocks (cover every cell)
    int chunksX = 0, chunksY = 0;        // render chunks (cover every quad)
    std::vector<uint8_t> dirtyFlag;
    std::vector<uint32_t> lookVersion;   // per render chunk: only moisture changed
    std::vector<uint32_t> soilVersion;   // per render chunk
    std::vector<int> dirtyList, processList;
    std::vector<Clod> clods;
    std::vector<ClodMotion> motion;      // parallel to clods
    std::vector<SoilEvent> events;
    std::vector<int> clodHead, clodNext, usedTiles;
    std::vector<float> crumbs;           // m that crumbling pieces have raised each cell in this step
    std::vector<int> crumbled;           // the cells where that is not zero
    int tilesX = 0, tilesY = 0;
    uint32_t clodId = 0;
    // Broken soil waiting to make up a whole piece; [soil][0 clods, 1 lumps].
    struct Pocket { float volume = 0.f, next = 0.f, moisture = 0.f; Vec3 pos; double last = 0.0; };
    Pocket pockets[kSoilCount][2];
    // A cohesive face that starts to fail takes its surroundings along: a slab, not single cells.
    struct Slab { float x, y, radius; double until;  double from; };
    struct Fresh { float x0, y0, x1, y1; double until; };
    std::vector<Fresh> fresh;            // ground that was a heap of grains a moment ago: too steep faces slide, never jump
    std::vector<Slab> slabs;
    double time = 0.0, waterLost = 0.0;
    float waterDebt = 0.f;               // calm water is simulated at half rate
    float deepest = 10.f;                // m, awake water at the last scan
    bool calmWater = false;
    // Wheels standing on a cell, to tell a new pass from a parked machine.
    static constexpr int kContacts = 1021;
    struct Contact { int cell = -1; float held = 0.f; double last = 0.0; };
    std::vector<Contact> contacts = std::vector<Contact>(kContacts);
    unsigned waterTick = 0;
    float rain = 0.f;
    static constexpr float kRaise = 0.06f;      // m a step: soil takes its time to fall, a hole does not fill at once
    struct Raise { uint32_t round = 0; float from = 0.f; };
    std::vector<Raise> raised;
    uint32_t round = 1;
    int hydroCursor = 0, waterCursor = 0, awakeCount = 0;
    uint32_t rng = 0x9E3779B9u;
    // While a save copies the grains as ground: what each cell held before, put back right after (LaidDown in GrainSim.h).
    struct Before { int cell; Column col; float comp, moisture, water; uint8_t grass, touched; };
    std::vector<Before>* undo = nullptr;
    std::unique_ptr<GrainField> ownGrains;      // last: gives its soil back to nobody, needs the rest
};

template <class F> void Terrain::ForDisc(const Vec3& p, float r, F&& fn) const
{
    const float cx = (p.x - g.origin.x) / g.cell, cy = (p.y - g.origin.y) / g.cell, rc = r / g.cell;
    const int x0 = std::max(0, static_cast<int>(std::ceil(Clamp(cx - rc, -1.f, 1e6f))));
    const int y0 = std::max(0, static_cast<int>(std::ceil(Clamp(cy - rc, -1.f, 1e6f))));
    const int x1 = static_cast<int>(std::floor(Clamp(cx + rc, -1.f, float(g.nx - 1))));
    const int y1 = static_cast<int>(std::floor(Clamp(cy + rc, -1.f, float(g.ny - 1))));
    bool any = false;
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            const float d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d2 <= rc * rc) { any = true; fn(y * g.nx + x, std::sqrt(d2) * g.cell); }
        }
    if (!any) fn(CellAt(p.x, p.y), 0.f); // smaller than a cell, or outside the map
}
} // namespace terra