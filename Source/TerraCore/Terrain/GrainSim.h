// Internal to the grain solver (GrainSolve.cpp) and its exchange with the terrain (GrainExchange.cpp).
#pragma once

#include "GrainCrew.h"

#include "TerrainGrains.h"
#include "TerrainImpl.h"
#include "ToolSurfaces.h"

namespace terra
{
constexpr float kGrainMin = 0.026f, kGrainMax = 0.055f; // m, radius; crumbs and fines from the first, lumps up to the second
constexpr float kGrainFine = 0.036f, kGrainLump = 0.038f; // where the first end and the second begin
constexpr float kGrainPack = 0.5f;       // solid share of loose grains: a grain carries the pores around it
constexpr float kGrainStep = 1.f / 60.f; // neighbours are searched once per step
constexpr int kGrainSubsteps = 4;
constexpr float kGrainMargin = 0.010f;   // m, how far apart slow grains may be and still be paired
constexpr float kGrainBig = 0.066f;                    // in heaps of many m3
constexpr float kGrainCell = 2.f * kGrainBig + 0.018f; // search cell
constexpr int kTileSide = 4;             // cells; tiles of one colour never share a grain
constexpr int kTileLayers = 64;          // vertical cells, then they wrap round (harmless: distance decides)
constexpr int kTileSlots = kTileSide * kTileSide * kTileLayers;
inline float Sq(float v) { return v * v; }
inline float Ball(float r) { return 4.f / 3.f * kPi * r * r * r; }
constexpr float kGrainAsleep = 0.4f;     // s within a small spot before a grain is frozen

class GrainSim final : public GrainField
{
public:
    GrainSim(Terrain& terrain, int capacity, int threads);
    ~GrainSim() override { Finish(); if (attached && t.grains == this) t.grains = nullptr; }
    void Detach() { Finish(); attached = false; } // the terrain is going
    void Begin(float dt, const GrainTool* tools, int count) override;
    void Finish() override;
    const std::vector<Grain>& Grains() const override { return shown; }
    const std::vector<Vec3>& ToolForces() const override { return forces; }
    const GrainStats& Stats() const override { return stats; }
    double Mass() const override;
    void Pour(const Vec3& pos, float radius, const Vec3& vel, const SoilLoad& load) override;
    void MergeAll() override;
    int Capacity() const override { return capacity; }
    void AfterSolve(std::function<void()> work) override { Finish(); after = std::move(work); }

    // GrainTools.cpp: for the terrain while machines work. Amounts in bank m3 unless said otherwise.
    void SetMachine(const void* owner, const ToolPart* parts, int count);
    bool HasRoom() const;
    float Room();                               // loose m3 that Dump takes
    void Loosen(Mix& m, float moisture, const Vec3& lo, const Vec3& hi, const Vec3& vel); // empties m
    int perStep = 0;            // contacts in a step of the last solve
    void Fuse();
    void Lay(int soil);
    void PutDown();                             // all soil held here becomes ground; the grains are not removed
    void LoosenAhead(const EdgeStroke& st, const Vec3& f); // the heap that a blade runs into, where it lies
    float Coarse() const;                       // size of new grains by how much soil moves already
    float Dump(const Vec3& pos, float radius, const Vec3& vel, const Mix& m, float moisture); // starts with the next step; returns the share taken
    float Scoop(const EdgeStroke& st, const Vec3& f, float band, float room, SoilLoad& picked); // loose m3
    float Catch(const Transform& box, const Vec3& half, float room, SoilLoad& load);
    void Press(const Vec3& pos, float radius);
    void Smear(int i, float z, const Vec3& f);  // fills the hollow of column i up to z with soil from in front of the tool
    void Scrape(const EdgeStroke& st, const Vec3& f, float band, const Vec3& toolVel); // back in front of the edge
    float HeapAt(float x, float y);             // m of loose soil that lies there as grains
    float Under(float x, float y) const;        // lowest point of a machine above this place: ground never grows into it
    bool merging = true;                        // tests look at the grains alone

private:
    friend class LaidDown;
    struct Point { float x, y, z, r; };         // position, radius
    struct Prev { float x, y, z, w; };          // position before the substep, inverse mass
    struct alignas(16) Node { Point p; Prev q; }; // all that a contact touches
    struct Body                                 // what the solver seldom needs
    {
        Vec3 vel;
        float eq;                               // bank m3, exact share of the mass
        Vec3 anchor;                            // where it was when it last really moved
        float still, moisture;
        uint32_t id;
        uint8_t soil, asleep, grounded, wake, low; // low: only a grain above the ground at most
        uint8_t pad[3];
    };
    struct Grip { float mu, stick; };           // friction, cohesion as an acceleration (m/s2)
    struct Pair { int a, b; float mu, stick, carry; }; // carry: release of overlap that may become speed, m per substep
    struct alignas(16) Four { int a[4], b[4]; float mu[4], stick[4], carry[4]; int n, pad[3]; }; // no grain twice
    struct Tile { int first, count, x, y, awake; };
    struct Plate                                // a tool part during one substep
    {
        Vec3 half, posA, posB;
        Quat rotA, rotB;
        Vec3 lo, hi;                            // world box, inflated
        int thin;
    };

    // GrainExchange.cpp, calling thread
    void Carve(const std::vector<GrainTool>& tools);
    void Merge();
    void MergeHeaps(float wait);
    void Spawn(int soil, float eq, float moisture, const Vec3& lo, const Vec3& hi, const Vec3& vel, const std::vector<GrainTool>* tools, float size = 1.f, bool within = false);
    void AddGrain(const Vec3& pos, const Vec3& vel, float radius, float eq, int soil, float moisture);
    void PutBack(const Vec3& pos, int soil, float eq, float moisture);
    void Window(float dt);
    Grip GripOf(int soil, float moisture) const;
    float Random() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return float(rng >> 8) / 16777216.f; }

    void AddMachines();
    void RunStreams();
    void Drop(size_t i);
    template <class F> float Take(F&& inside, float room, SoilLoad& load);
    void FindHeap();

    // GrainSolve.cpp, background
    void Solve(int steps);
    void Sort();
    void FindPairs(int tile);
    static void Pack(const std::vector<Pair>& in, std::vector<Four>& out);
    void Match(int a, int b, int end, std::vector<Pair>& out);
    void SolvePairs(int tile, float h, bool up);
    void SolveGround(int first, int last, int chunk, float h, bool lastSubstep);
    void Publish();
    float Ground(float x, float y, float& nx, float& ny, float& nz) const;

    Terrain& t;
    GrainCrew crew;
    int capacity;
    std::vector<Node> node, node2;
    std::vector<float> reach[4];                  // half-way position and search radius, for this step
    std::vector<Body> body, body2;
    std::vector<Grip> grip, grip2;
    std::vector<float> burden;                   // see Pair::carry
    std::vector<uint8_t> held;                  // rests on something, found with the pairs
    // Sorting
    std::vector<int> tileOf, tileMap, order;
    std::vector<Tile> tiles;
    std::vector<int> usedTiles, colour[4];
    std::vector<uint16_t> starts;               // per tile kTileSlots + 1
    std::vector<uint16_t> slotOf;
    std::vector<std::vector<Pair>> pairs;
    std::vector<std::vector<Four>> fours;
    int mapX = 0, mapY = 0;
    unsigned tick = 0, rounds = 0;
    // Terrain heights around the grains, copied at Begin
    std::vector<float> ground;
    int gx0 = 0, gy0 = 0, gnx = 0, gny = 0;
    float cell = 0.25f;
    Vec3 corner;                                // world position of ground[0]
    // Tools
    std::vector<GrainTool> pending;             // prev kept until a step really runs
    std::vector<GrainTool> moving;
    std::vector<Plate> plates;
    std::vector<Vec3> chunkForce;               // [chunk][tool]
    std::vector<Vec3> forces;
    struct Stream { Vec3 pos, vel; float radius = 0.f, moisture = 0.f, loose = 0.f; Mix mix; }; // poured since the last step
    std::vector<Stream> streams;
    struct Landing { Vec3 pos; float reach; double until; float loose; }; // soil is still arriving here; m3 so far
    std::vector<Landing> landings;
    struct Machine { const void* owner = nullptr; std::vector<GrainTool> parts; int tools = 0; bool seen = false; }; // the tools first, then its body
    std::vector<Machine> machines;
    std::vector<GrainTool> bodies;              // of the machines, at the last step
    std::vector<float> heap;                    // loose depth held as grains, per column of the window
    int hx0 = 0, hy0 = 0, hnx = 0, hny = 0;
    bool heapKnown = false, attached = true;
    // Soil too little for a grain yet
    struct Rest { double eq = 0.0; Vec3 pos; float moisture = 0.f; double last = 0.0; float next = 0.f; }; // next: radius of the grain that is waited for
    Rest rest[kSoilCount];
    std::vector<Grain> shown;
    std::function<void()> after;
    GrainStats stats;
    struct Spot { int grains = 0, busy = 0, fast = 0, heap = 0; float top = -1e9f; bool growing = false, tool = false, still = false, go = false; }; // a tool moves here, one stands here
    struct Sum { int soil, next; float eq, wet; };
    std::vector<Spot> spots;                    // scratch of MergeHeaps
    std::vector<Sum> sums;
    std::vector<int> flood, piles;
    std::vector<float> fits;                    // m of soil that a column still takes
    std::vector<float> crest;                   // of the merged grains, per column
    std::vector<float> low;                     // scratch of Carve
    struct Work { float x0, y0, x1, y1; double until; };
    std::vector<Work> works;    // soil that blades are pushing: it would come loose again at once, so it does not become ground
    bool Worked(float x, float y) const { for (const Work& w : works) if (x > w.x0 && x < w.x1 && y > w.y0 && y < w.y1) return true; return false; }
    double carried = 0.0;                          // loose m3 in grains, at the last step
    float debt = 0.f, step = kGrainStep / kGrainSubsteps;
    float toolSpeed = 0.f, topGrain = 0.f; // m/s of the fastest tool, m of the highest grain: what a grain can owe its speed to
    double time = 0.0;
    uint32_t rng = 0x2545F491u, nextId = 0;
    bool solving = false, wakeAll = false;      // wakeAll: a tool that may have carried soil is gone
};

// For as long as it lives the columns hold the grains too, as a file needs it. Afterwards the world is what it was: the
// grains lie, fall and are pushed on, nothing was woken or drawn again. Heights are not kept up to date meanwhile.
class LaidDown
{
public:
    explicit LaidDown(GrainSim* grains) : s(grains)
    {
        if (!s) return;
        s->Finish();
        rng = s->t.rng;
        waterLost = s->t.waterLost;
        s->t.undo = &before;
        s->PutDown();
        s->t.undo = nullptr;
    }
    ~LaidDown()
    {
        if (!s) return;
        Grid& g = s->t.g;
        for (size_t k = before.size(); k-- > 0;) // backwards: a cell that took several grains ends as it began
        {
            const Terrain::Before& b = before[k];
            g.col[b.cell] = b.col; g.comp[b.cell] = b.comp; g.moisture[b.cell] = b.moisture; g.water[b.cell] = b.water;
            g.grass[b.cell] = b.grass; g.touched[b.cell] = b.touched;
        }
        s->t.waterLost = waterLost;
        s->t.rng = rng;
    }
    LaidDown(const LaidDown&) = delete;
    LaidDown& operator=(const LaidDown&) = delete;

private:
    GrainSim* s;
    std::vector<Terrain::Before> before;
    double waterLost = 0.0;
    uint32_t rng = 0;
};
} // namespace terra
