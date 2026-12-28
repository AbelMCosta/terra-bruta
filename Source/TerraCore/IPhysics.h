// CONTRACT: owned by the integrator. Implemented by the physics agent (Physics/), used by everyone.
#pragma once

#include "ITerrain.h"

namespace terra
{
using BodyId = uint32_t;   // 0 = invalid
using JointId = uint32_t;  // 0 = invalid

struct Shape
{
    enum Type : uint8_t { Sphere, Capsule, Box } type = Sphere;
    Transform local;            // relative to the body's centre of mass
    float radius = 0.5f;        // sphere, capsule
    float halfHeight = 0.5f;    // capsule: half length of the segment, along local X
    Vec3 halfExtents{0.5f, 0.5f, 0.5f}; // box
};

enum BodyFlags : uint32_t
{
    BodyNone = 0,
    BodyKinematic = 1u << 0,      // moved by its owner, infinite mass
    BodyNoTerrain = 1u << 1,      // owner handles terrain contact itself (wheels, tracks)
};

struct BodyDef
{
    float mass = 1.f;
    Vec3 inertia{1.f, 1.f, 1.f};  // principal, body axes, kg m2
    Transform transform;          // of the centre of mass
    std::vector<Shape> shapes;
    float friction = 0.6f;
    float restitution = 0.05f;
    float linearDamping = 0.02f;
    float angularDamping = 0.05f;
    uint32_t flags = BodyNone;
    uint32_t group = 0;           // bodies sharing a non-zero group never collide
    uint32_t userTag = 0;         // see EBodyTag
};
enum EBodyTag : uint32_t { TagNone, TagVehicle, TagRock, TagTree, TagLog, TagCharacter, TagStatic, TagTrailer };

struct BodyState { Transform transform; Vec3 vel; Vec3 angVel; float mass = 0.f; Vec3 inertia; uint32_t userTag = 0; bool sleeping = false; };

struct JointDef
{
    enum Type : uint8_t
    {
        Ball,    // hitch ball
        Hinge,   // about `axis`; optional limits and motor (articulation, booms)
        Rope     // max distance `length`, pulls only (tow chain)
    } type = Ball;
    BodyId a = 0, b = 0;           // b = 0 anchors to the world
    Vec3 localA, localB;
    Vec3 axis{0.f, 0.f, 1.f};      // in body A space
    float length = 5.f;
    bool hasLimits = false;
    float minAngle = 0.f, maxAngle = 0.f;
    float breakForce = 0.f;        // N, 0 = unbreakable
};

struct ContactEvent { BodyId a = 0, b = 0; Vec3 point; Vec3 normal; float impulse = 0.f; }; // b = 0: terrain
struct BodyHit { bool hit = false; BodyId body = 0; float distance = 0.f; Vec3 point; Vec3 normal; }; // body 0 = terrain

class ISubstepListener
{
public:
    virtual ~ISubstepListener() = default;
    // Called before every fixed substep. Apply forces and move tools here.
    virtual void PreSubstep(float dt) = 0;
};

class IPhysics
{
public:
    virtual ~IPhysics() = default;
    virtual ITerrain& Terrain() = 0;

    virtual BodyId CreateBody(const BodyDef& def) = 0;
    virtual void DestroyBody(BodyId id) = 0;        // also removes its joints
    virtual bool IsValid(BodyId id) const = 0;
    virtual BodyState GetState(BodyId id) const = 0;
    virtual void SetTransform(BodyId id, const Transform& t, bool resetVelocity) = 0;
    virtual void SetVelocity(BodyId id, const Vec3& vel, const Vec3& angVel) = 0;
    virtual void SetMass(BodyId id, float mass, const Vec3& inertia) = 0; // loads change mass
    virtual void SetShapes(BodyId id, const std::vector<Shape>& shapes) = 0; // moving booms
    virtual Vec3 PointVelocity(BodyId id, const Vec3& worldPoint) const = 0;
    virtual void AddForce(BodyId id, const Vec3& force, const Vec3& worldPoint) = 0; // this substep
    virtual void AddTorque(BodyId id, const Vec3& torque) = 0;                       // this substep

    virtual JointId CreateJoint(const JointDef& def) = 0;
    virtual void DestroyJoint(JointId id) = 0;
    virtual bool IsJointValid(JointId id) const = 0; // false after breaking
    virtual void SetHingeMotor(JointId id, bool enabled, float targetVelocity, float maxTorque) = 0;
    virtual float HingeAngle(JointId id) const = 0;
    virtual void SetRopeLength(JointId id, float length) = 0; // winch
    virtual float JointForce(JointId id) const = 0;

    virtual BodyHit Raycast(const Vec3& from, const Vec3& dir, float maxDistance, BodyId ignore = 0) const = 0;
    // Pushes a capsule (segment p0-p1) out of terrain and bodies; returns the correction.
    virtual Vec3 ResolveCapsule(const Vec3& p0, const Vec3& p1, float radius, Vec3& outGroundNormal,
                                BodyId& outGroundBody, bool& outGrounded, BodyId ignore = 0) const = 0;

    virtual void AddListener(ISubstepListener* l) = 0;
    virtual void RemoveListener(ISubstepListener* l) = 0;

    // Advances by a frame. Fixed 1/120 s substeps, at most 8 per call; terrain steps at 30 Hz.
    virtual void Tick(float frameDt) = 0;
    virtual const std::vector<ContactEvent>& Contacts() const = 0; // since the start of the last Tick
};
// Implemented in Physics/. The terrain must outlive the physics.
TERRACORE_API std::unique_ptr<IPhysics> CreatePhysics(ITerrain& terrain);

// ---- Terramechanics, implemented in Physics/ ----
struct TractionInput
{
    TerrainSample ground;
    float normalLoad = 0.f;    // N on this wheel or track segment
    float width = 0.5f;        // m, contact width
    float length = 0.3f;       // m, contact length
    float surfaceSpeed = 0.f;  // m/s, tread speed (omega * radius)
    float forwardSpeed = 0.f;  // m/s, ground speed along the wheel
    float lateralSpeed = 0.f;  // m/s
    float lugFactor = 1.f;     // 1 = street tyre, 1.4 = tractor lugs, 1.8 = steel grousers
};
struct TractionOutput
{
    float longitudinal = 0.f;  // N, already includes slip, positive pushes forward
    float lateral = 0.f;       // N
    float rolling = 0.f;       // N, resistance opposing motion (compaction + bulldozing)
    float sinkage = 0.f;       // m
    float slip = 0.f;          // -1..1
};
// Bekker-Wong pressure/sinkage with Janosi-Hanamoto shear.
TERRACORE_API TractionOutput ComputeTraction(const TractionInput& in);

// Fundamental earthmoving equation (Reece/McKyes). Returns draft force in N resisting the tool.
TERRACORE_API float ComputeCuttingForce(const EdgeResult& cut, float edgeWidth, float rakeAngle, float speed);
} // namespace terra
