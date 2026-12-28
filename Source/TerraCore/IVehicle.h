// CONTRACT: owned by the integrator. Implemented by the vehicle agent (Vehicle/), used by everyone.
#pragma once

#include "IPhysics.h"

namespace terra
{
// Saved to disk: append only.
enum class EVehicle : uint8_t { Dozer, WheelLoader, Excavator, ArticulatedTruck, Compactor, DirtBike, Trailer, Count };

struct VehicleInput
{
    float throttle = 0.f;   // -1..1 (negative = reverse/brake)
    float steer = 0.f;      // -1..1, right positive
    float brake = 0.f;      // 0..1
    bool handbrake = false;
    // Hydraulics, -1..1. Dozer: 0 blade lift, 1 tilt, 2 pitch, 3 ripper. Loader: 0 arm, 1 bucket.
    // Excavator: 0 boom, 1 stick, 2 bucket, 3 swing. Truck: 0 bed. Others: unused. Bike: 0 rider lean.
    float hydraulic[4] = {};
    bool toolAction = false; // drill/hammer, compactor vibration
    bool autoGrade = false;  // dozer follows gradeTarget
    Vec3 gradePoint;         // plane the blade edge follows when autoGrade
    Vec3 gradeNormal{0.f, 0.f, 1.f};
};

// Moving visual parts. Transforms are relative to the chassis model origin (ground level, centre).
enum class EPart : uint8_t
{
    Chassis, RearFrame, Cab, Wheel, TrackLeft, TrackRight, Blade, Ripper, Arm, Bucket,
    Boom, Stick, Bed, Drum, Fork, Handlebar, Swingarm, Piston
};
struct PartPose { EPart part; uint8_t index; Transform local; float spin; }; // spin: wheel rad or track travel m

struct VehicleTelemetry
{
    float speed = 0.f;        // m/s, signed
    float rpm = 0.f;
    float engineLoad = 0.f;   // 0..1
    int gear = 0;             // -1 reverse, 0 neutral
    float fuel = 1.f;         // 0..1
    float slip = 0.f;         // max over wheels/tracks
    float hydraulicPressure = 0.f; // 0..1
    float loadMass = 0.f;     // kg
    float loadFraction = 0.f; // 0..1 of the rated volume
    float bladeForce = 0.f;   // N
    float pitch = 0.f, roll = 0.f; // rad
    bool engineRunning = true;
};

class IVehicle
{
public:
    virtual ~IVehicle() = default;
    virtual EVehicle Type() const = 0;
    virtual void SetInput(const VehicleInput& in) = 0;
    virtual Transform ModelTransform() const = 0;      // world, chassis model origin
    virtual BodyId Chassis() const = 0;
    virtual const std::vector<PartPose>& Parts() const = 0;
    virtual VehicleTelemetry Telemetry() const = 0;
    virtual SoilLoad TakeLoad() = 0;                   // empties bucket/bed (selling)
    virtual const SoilLoad& Load() const = 0;
    virtual Vec3 SeatLocal() const = 0;                // driver hips, model space
    virtual Vec3 ExitLocal() const = 0;
    virtual Vec3 HitchLocal() const = 0;
    virtual void SetFuel(float fraction) = 0;
    virtual void Teleport(const Transform& model) = 0; // un-flip, respawn
    virtual void Save(std::vector<uint8_t>& out) const = 0;
    virtual bool Restore(const uint8_t* data, size_t size) = 0;
};
// Spawns with the model origin on the ground at `pos`. Registers itself as a substep listener.
TERRACORE_API std::unique_ptr<IVehicle> CreateVehicle(EVehicle type, IPhysics& physics, const Vec3& pos, float yaw);
} // namespace terra
