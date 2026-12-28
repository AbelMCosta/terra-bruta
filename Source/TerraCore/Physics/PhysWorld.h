// Internal to Physics/: the rigid body world behind IPhysics.
//
// One substep (1/120 s):
//   listeners -> external forces -> broadphase + narrowphase -> warm start -> velocity iterations
//   with position correction -> integrate positions -> iterations without correction (removes the
//   velocity the correction added) -> restitution -> breaking, sleeping.
// Single threaded and free of unordered iteration, so equal inputs give bit-identical results.
#pragma once

#include "PhysCollide.h"

namespace terra
{
namespace phys
{
constexpr float kStep = 1.f / 120.f;
constexpr int kMaxSubsteps = 8;
constexpr int kTerrainEvery = 4;       // 30 Hz
constexpr int kIterations = 10;
constexpr int kRelaxIterations = 4;
constexpr float kMargin = 0.03f;       // contacts are created this far before touching
constexpr float kSlop = 0.004f;        // penetration left alone, keeps contacts alive
constexpr float kSleepTime = 0.6f;
constexpr int kSoilSteps = 17;

struct Support { float x, y, h; }; // ground under a sleeping body

struct Body
{
    bool used = false;
    uint16_t gen = 0;
    BodyId id = 0;
    Transform xf;
    Vec3 v, w;
    float mass = 1.f, invMass = 1.f;
    Vec3 inertia, invInertia;
    Mat3 invI;                 // world
    std::vector<Shape> shapes;
    std::vector<WShape> world;
    Vec3 lo, hi;               // bounds of all shapes
    float volume = 0.f;
    Vec3 force, torque;
    float friction = 0.6f, restitution = 0.f, linDamp = 0.f, angDamp = 0.f;
    uint32_t flags = 0, group = 0, tag = 0;
    bool sleeping = false;
    bool inWater = false;
    float still = 0.f;         // seconds almost at rest
    uint32_t island = 0;       // bodies put to sleep together wake together
    std::vector<Support> supports;
    int groundFirst = 0, groundCount = 0; // range in the previous ground contacts

    bool Kinematic() const { return (flags & BodyKinematic) != 0; }
    bool Dynamic() const { return !Kinematic(); }
    Vec3 VelAt(const Vec3& r) const { return v + Cross(w, r); }
};

struct Contact
{
    uint64_t key = 0;       // (a << 32) | b, body-body only
    uint32_t feature = 0;
    int a = -1, b = -1;     // b = -1: terrain
    Vec3 p, n;              // n from b to a
    Vec3 localA;            // on body a, to match contacts between substeps
    float sep = 0.f, sepNow = 0.f;
    float mu = 0.f, rest = 0.f, vn0 = 0.f;
    float roll = 0.f;       // rolling resistance arm, m (round shapes on soil)
    float jn = 0.f, jnMax = 0.f, jt[2] = {0.f, 0.f};
    // Solver rows: normal, tangent 1, tangent 2.
    Vec3 dir[3], ra[3], rb[3], ia[3], ib[3];
    float m[3] = {0.f, 0.f, 0.f};
    float imA = 0.f, imB = 0.f;
};

struct Joint
{
    bool used = false;
    uint16_t gen = 0;
    JointDef def;
    int a = -1, b = -1;      // b = -1: world
    Quat ref;                // initial rotation of B in A
    Vec3 axisB;              // hinge axis in B space
    bool motor = false;
    float motorSpeed = 0.f, motorTorque = 0.f;
    float angle = 0.f, force = 0.f;
    // Accumulated impulses (kept for warm starting).
    Vec3 jp;
    float jang[2] = {0.f, 0.f}, jmotor = 0.f, jlo = 0.f, jhi = 0.f, jrope = 0.f;
    // Per substep.
    bool active = false;     // rope is taut
    Vec3 ra, rb, bias, u, ax, t1, t2;
    Mat3 kInv;
    float a11 = 0.f, a12 = 0.f, a22 = 0.f, bias1 = 0.f, bias2 = 0.f;
    float mAxis = 0.f, mRope = 0.f, gamma = 0.f, biasRope = 0.f;
};

class World final : public IPhysics
{
public:
    explicit World(ITerrain& t);

    ITerrain& Terrain() override { return Ground; }
    BodyId CreateBody(const BodyDef& def) override;
    void DestroyBody(BodyId id) override;
    bool IsValid(BodyId id) const override { return Find(id) >= 0; }
    BodyState GetState(BodyId id) const override;
    void SetTransform(BodyId id, const Transform& t, bool resetVelocity) override;
    void SetVelocity(BodyId id, const Vec3& vel, const Vec3& angVel) override;
    void SetMass(BodyId id, float mass, const Vec3& inertia) override;
    void SetShapes(BodyId id, const std::vector<Shape>& shapes) override;
    Vec3 PointVelocity(BodyId id, const Vec3& worldPoint) const override;
    void AddForce(BodyId id, const Vec3& force, const Vec3& worldPoint) override;
    void AddTorque(BodyId id, const Vec3& torque) override;

    JointId CreateJoint(const JointDef& def) override;
    void DestroyJoint(JointId id) override;
    bool IsJointValid(JointId id) const override { return FindJoint(id) >= 0; }
    void SetHingeMotor(JointId id, bool enabled, float targetVelocity, float maxTorque) override;
    float HingeAngle(JointId id) const override;
    void SetRopeLength(JointId id, float length) override;
    float JointForce(JointId id) const override;

    BodyHit Raycast(const Vec3& from, const Vec3& dir, float maxDistance, BodyId ignore) const override;
    Vec3 ResolveCapsule(const Vec3& p0, const Vec3& p1, float radius, Vec3& outGroundNormal,
                        BodyId& outGroundBody, bool& outGrounded, BodyId ignore) const override;

    void AddListener(ISubstepListener* l) override;
    void RemoveListener(ISubstepListener* l) override;
    void Tick(float frameDt) override;
    const std::vector<ContactEvent>& Contacts() const override { return Events; }

private:
    int Find(BodyId id) const;
    int FindJoint(JointId id) const;
    static void UpdateMass(Body& b, float mass, const Vec3& inertia);
    static void UpdateWorld(Body& b);
    void Wake(int index);
    void WakeTouching(const Vec3& lo, const Vec3& hi);
    void RebuildNoCollide();

    void Substep(float h);
    // PhysContacts.cpp
    void ApplyExternalForces(float h);
    void FindGroundContacts();
    void FindPairs();
    void FindBodyContacts();
    void AddContact(int a, int b, const ManifoldPoint& m, uint32_t feature);
    void GroundBox(int index, uint32_t shape);
    void GroundRound(int index, uint32_t shape);
    float SoilGrip(ESoil soil, float moisture) const;
    void PressSoil(float h);
    void CheckSupports();
    void UpdateSleep(float h);
    void EmitEvents();
    // PhysSolver.cpp
    void PrepareContact(Contact& c);
    void SolveContact(Contact& c, float h, bool correct);
    void PrepareJoint(Joint& j, float h);
    void SolveJoint(Joint& j, float h, bool correct);
    void FinishJoints(float h);
    void Solve(float h);

    ITerrain& Ground;
    std::vector<Body> Bodies;
    std::vector<int> FreeBodies;
    std::vector<Joint> Joints;
    std::vector<int> FreeJoints;
    std::vector<uint64_t> NoCollide;            // sorted pairs linked by ball or hinge
    std::vector<ISubstepListener*> Listeners;

    std::vector<Contact> GroundC, GroundPrev;   // in body order
    std::vector<Contact> PairC, PairPrev;       // in key order
    std::vector<uint64_t> Pairs;
    struct CellEntry { int cx, cy, body; };
    std::vector<CellEntry> Cells;
    std::vector<int> Large, Parent;
    std::vector<float> IslandStill;
    std::vector<ContactEvent> Events;
    float Grip[kSoilCount][kSoilSteps];         // max friction the soil itself can carry
    double Accumulator = 0.0;
    int StepCount = 0;
    uint32_t NextIsland = 1;
};
} // namespace phys
} // namespace terra
