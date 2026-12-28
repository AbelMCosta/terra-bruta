// Machine data. One table per machine in VehicleSpec.cpp; the simulation and the meshes read the same
// numbers. All positions are in "design space": the machine standing straight on flat ground, origin
// at ground level in the centre, X forward, Y right, Z up. Articulated machines have two bodies that
// share this space (body 0 = main frame with the cab, body 1 = the other half).
#pragma once

#include "IVehicle.h"

namespace terra
{
namespace veh
{
struct EngineSpec
{
    float maxTorque = 900.f;     // Nm
    float idle = 80.f, rated = 220.f, limit = 235.f; // rad/s
    float curve[5] = {0.62f, 0.92f, 1.f, 0.93f, 0.74f}; // torque fraction, evenly from idle to rated
    float inertia = 3.f;         // kg m2, flywheel and converter included
    float tank = 300.f;          // litres
};

// Anything that turns: a wheel, a drum or a whole track (radius 1: omega is then the belt speed).
struct UnitSpec
{
    float radius = 1.f;
    float inertia = 100.f;       // kg m2 (kg for tracks), driveline share included
    bool driven = true;
    float brake = 0.f;           // Nm (N for tracks)
    bool hand = true;            // the handbrake acts on it
};

struct ContactSpec
{
    int body = 0, unit = 0;
    Vec3 pos;                    // wheel centre, or point on the bottom of the track
    float radius = 0.f;          // 0 = flat track segment
    float width = 0.5f, length = 0.4f;
    float lug = 1.f;
    float knobs = 0.f;           // extra grip of soft motocross knobs, which also cut through a wet skin to firmer soil
    float load = 10000.f;        // N, static
    float sag = 0.05f;           // m, deflection under `load`
    float bump = 0.15f;          // m of travel above the static position
    float damping = 0.35f;       // ratio
    float share = 1.f;           // tracks: 1 / segments, the shear builds up over the whole length
    bool steered = false;
    bool oscillating = false;    // axle pivots: both sides carry the same load
    int beam = -1;               // contact at the other end of a pivoting beam (bogie, swinging axle): both carry the same load
    float swing = 0.f;           // m, how far each end can move from the middle position
    bool gap = false;            // idlers and sprockets: no static load
};

// Mass lumps give the true centre of gravity while booms, loads and the house move.
struct Lump { int body; float mass; Vec3 pos; };

struct BoxSpec { int body; Vec3 centre; Vec3 half; };

struct BodySpec
{
    float mass = 0.f;
    Vec3 com;
    Vec3 size;                   // equivalent box for the inertia
};

enum class ETrans : uint8_t { Converter, Hydrostatic, Clutch, None };

struct ToolSpec
{
    int body = 0;
    float width = 0.f;           // cutting edge
    float faceHeight = 1.f;
    float capacity = 0.f;        // m3 loose, heaped. Dozer: rated blade load
    float rake = 1.f;            // rad from the horizontal
    float downForce = 80000.f;   // N the cylinders can press with
    Vec3 pivot;                  // blade arms, loader arms, boom (in the house), bed hinge
    float len1 = 0.f, len2 = 0.f, len3 = 0.f; // boom/arm, stick, pin to edge
    Vec3 edge;                   // blade edge from the arm pivot; loader edge from the bucket pin
    float lo[4] = {}, hi[4] = {}, rate[4] = {}; // joint limits and full-flow speeds
    float torque[4] = {};        // Nm (N for blades) at relief pressure
    float start[4] = {};
    float power = 0.f;           // W, hydraulic at full demand
};

struct Spec
{
    EVehicle type = EVehicle::Dozer;
    bool articulated = false, tracked = false;
    BodySpec body[2];
    EngineSpec engine;
    ETrans trans = ETrans::Converter;
    std::vector<float> gears;    // engine rad/s per unit rad/s, first gear first
    float reverse = 100.f;       // same, reverse
    float stall = 160.f;         // rad/s, converter stall speed at full torque
    float maxSpeed = 3.f;        // m/s, hydrostatic target or design top speed
    float driveForce = 0.f;      // N per track, hydrostatic
    float steerForce = 0.f;      // N, tracked steering differential; Nm for wheel diff locks
    float shaftLock = 0.f;       // Nm that the drive shafts carry from one axle to the next; 0: each axle gets the same torque
    float coastBrake = 0.f;      // fraction of the brakes when the pedals are released
    float dragArea = 4.f;        // m2, Cd * A
    float artMax = 0.f, artRate = 0.f, artTorque = 0.f;
    float artSign = 1.f;         // +1: body 1 is in front
    Vec3 hinge;
    std::vector<UnitSpec> units;
    std::vector<ContactSpec> contacts;
    std::vector<Lump> lumps;     // fixed masses; tools add theirs
    std::vector<BoxSpec> boxes;  // collision
    std::vector<Vec3> hull[2];   // points that rest on the ground when the machine rolls or grounds
    ToolSpec tool;
    float bed[6] = {};           // carrying volume: min x,y,z, max x,y,z
    Vec3 seat, exit, hitch;
    int hitchBody = 0;
};

TERRACORE_API const Spec& GetSpec(EVehicle type);
} // namespace veh
} // namespace terra
