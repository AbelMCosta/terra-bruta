// CONTRACT: owned by the integrator. Implemented by the terrain agent (Terrain/), used by everyone.
#pragma once

#include "TerraMath.h"

#include <functional>
#include <cstddef>
#include <memory>
#include <vector>

namespace terra
{
// Order is saved to disk: append only.
enum class ESoil : uint8_t
{
    Topsoil, Sand, Clay, Gravel, Mud, Bedrock,
    CoalOre, IronOre, CopperOre, GoldOre,
    Rubble, // fragmented rock
    Count
};
constexpr int kSoilCount = static_cast<int>(ESoil::Count);

// One material by moisture alone, in undisturbed ground. With compaction: EvaluateSoil in Soil/SoilModel.h, where all
// the numbers come from.
struct SoilProps
{
    float density;        // kg/m3, bank (undisturbed)
    float cohesion;       // Pa
    float frictionAngle;  // rad, internal friction
    float reposeAngle;    // rad, loose material
    float swell;          // loose volume / bank volume, >= 1
    float permeability;   // m/s
    float bekkerKc;       // kN/m^(n+1)
    float bekkerKphi;     // kN/m^(n+2)
    float bekkerN;        // exponent
    float shearK;         // m, Janosi-Hanamoto shear modulus
    float hardness;       // 0 loose .. 1 needs drilling/breaking
    float crushStrength;  // Pa, to crush the grains
};
// Implemented in Soil/. Moisture in 0..1 (1 = saturated) changes the returned values.
TERRACORE_API SoilProps GetSoilProps(ESoil soil, float moisture);

// Material carried by a blade, bucket, truck bed or conveyor. Loose volume in m3.
struct SoilLoad
{
    float volume[kSoilCount] = {};
    float moisture = 0.f;
    float Total() const { float t = 0.f; for (float v : volume) t += v; return t; }
    TERRACORE_API float Mass() const; // kg
};

struct TerrainSample
{
    float height = 0.f;      // m, top of the soil
    Vec3 normal{0.f, 0.f, 1.f};
    ESoil soil = ESoil::Topsoil;
    float moisture = 0.f;    // 0..1
    float compaction = 0.f;  // 0 loose .. 1 road-hard
    float looseDepth = 0.f;  // m of disturbed material on top
    float waterDepth = 0.f;  // m of free water above the soil
    float grass = 0.f;       // 0..1, destroyed by digging and traffic
};

struct TerrainHit { bool hit = false; float distance = 0.f; Vec3 point; Vec3 normal; };

// A cutting edge (dozer blade, loader/excavator bucket lip) swept during one substep.
struct EdgeStroke
{
    Vec3 prevA, prevB;    // edge end points at the previous substep
    Vec3 currA, currB;    // edge end points now
    Vec3 facing;          // unit, direction the blade/bucket face looks at
    float faceHeight = 1.f;   // m, height of the blade/bucket opening above the edge
    float capacity = 0.f;     // m3 loose that may go to `load`; 0 = pure pushing (dozer)
    bool canCutRock = false;
};
struct EdgeResult
{
    SoilLoad picked;          // moved into the tool (loose m3)
    float pushedVolume = 0.f; // m3 loose heaped in front, still part of the terrain
    float cutDepth = 0.f;     // m, mean depth of the edge below the surface
    float surcharge = 0.f;    // m, mean height of material against the face
    ESoil soil = ESoil::Topsoil;
    float moisture = 0.f;
    bool blockedByRock = false;
};

// Visual and light physical soil chunks: flung by tools and tyres, settle back into the terrain.
struct Clod { Vec3 pos; Vec3 vel; float radius; ESoil soil; float moisture; float age; };

class ITerrain
{
public:
    virtual ~ITerrain() = default;

    // Grid layout. World XY of cell (0,0) is Origin(); cells are vertices of the render mesh.
    virtual int CellsX() const = 0;
    virtual int CellsY() const = 0;
    virtual float CellSize() const = 0;
    virtual Vec3 Origin() const = 0;

    // Queries: safe anywhere, positions outside the map are clamped to the border.
    virtual float HeightAt(float x, float y) const = 0;
    virtual TerrainSample Sample(float x, float y) const = 0;
    virtual TerrainHit Raycast(const Vec3& from, const Vec3& dir, float maxDistance) const = 0;
    // Material `depth` metres below the surface (ore detection, drilling).
    virtual ESoil SoilAtDepth(float x, float y, float depth) const = 0;

    // Mutations. All conserve mass (bank/loose swell accounted for).
    virtual EdgeResult CutEdge(const EdgeStroke& stroke) = 0;
    virtual void Deposit(const Vec3& pos, float radius, const SoilLoad& load) = 0;
    // Tyre, track or roller pressing down. Returns sinkage in m caused by this call.
    virtual float Compact(const Vec3& pos, float radius, float pressurePa, float dt) = 0;
    // Slip shears the surface: digs ruts, throws clods along -slipVelocity.
    virtual void Shear(const Vec3& pos, float radius, const Vec3& slipVelocity, float normalForce, float dt) = 0;
    // Break hard rock into loose gravel/ore (drill, hammer). Returns bank m3 broken.
    virtual float Fracture(const Vec3& pos, float radius, float energyJ) = 0;
    // World generation and tests only: set the top height keeping layers.
    virtual void SetHeight(int cx, int cy, float height) = 0;

    // Simulation: slope collapse, water flow, infiltration, drying, clods.
    virtual void Step(float dt) = 0;
    virtual void SetRain(float millimetresPerHour) = 0;
    virtual float Rain() const = 0;
    virtual void AddWater(const Vec3& pos, float radius, float volume) = 0;

    // Rendering: chunks of ChunkCells() x ChunkCells() cells changed since the last call.
    virtual int ChunkCells() const = 0;
    virtual void ConsumeDirtyChunks(std::vector<int>& outChunkIndices) = 0; // cy * chunksX + cx
    virtual const std::vector<Clod>& Clods() const = 0;

    // Conservation check: total solid mass in kg, clods included.
    virtual double TotalMass() const = 0;

    virtual void Save(std::vector<uint8_t>& out) const = 0;
    // The same in two parts: this call only copies what is saved; the function it returns packs the copy, on any thread.
    virtual std::function<void(std::vector<uint8_t>&)> SaveLater() const
    {
        std::vector<uint8_t> all;
        Save(all);
        return [all](std::vector<uint8_t>& out) { out = all; };
    }
    virtual bool Load(const uint8_t* data, size_t size) = 0; // false = unchanged, bad data
};

struct TerrainConfig
{
    int cellsX = 2049, cellsY = 2049; // 512 m x 512 m at 0.25 m
    float cellSize = 0.25f;
    uint32_t seed = 1;
    bool flat = false;                // flat topsoil over clay over bedrock, for tests
    float flatCompaction = 0.45f;     // 0.45 meadow, 0.9 rolled road
};
// Implemented in Terrain/. Generates the full mining valley unless cfg.flat.
TERRACORE_API std::unique_ptr<ITerrain> CreateTerrain(const TerrainConfig& cfg);

// Points of interest produced by the generator, used by missions, spawning and vegetation.
struct MapPoi { enum Type : uint8_t { Depot, Shop, SellPoint, Crusher, Cliff, Bog, TrackSite, OreDeposit, WetGround, DryGround, SandGround, GravelPit, StonyGround } type; Vec3 pos; float radius; ESoil ore; };
struct MapScatter { enum Type : uint8_t { Pine, Birch, Bush, Rock } type; Vec3 pos; float yaw; float scale; };
TERRACORE_API void GetMapLayout(const TerrainConfig& cfg, const ITerrain& terrain,
                                std::vector<MapPoi>& pois, std::vector<MapScatter>& scatter);
} // namespace terra
