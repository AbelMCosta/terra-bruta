// Internal to Vehicle/: one class simulates every machine, driven by its Spec.
//
// Each substep: read bodies -> hydraulics and tools (cut, fill, spill) -> suspension and ground
// contact -> engine and transmission -> implicit solve of wheel/track speeds with the soil shear
// curve -> forces on the bodies -> soil compaction and shear.
#pragma once

#include <mutex>
#include <vector>
#include "Vehicle/VehicleLoad.h"
#include "Vehicle/VehicleSpec.h"

namespace terra
{
namespace veh
{
inline Quat PitchUp(float a) { return Quat::FromAxisAngle({0.f, -1.f, 0.f}, a); }  // X towards Z
inline Quat YawRight(float a) { return Quat::FromAxisAngle({0.f, 0.f, 1.f}, a); }  // X towards Y
inline Quat RollRight(float a) { return Quat::FromAxisAngle({-1.f, 0.f, 0.f}, a); } // right side down
inline float Approach(float v, float to, float step) { return v < to ? std::min(v + step, to) : std::max(v - step, to); }

class Machine final : public IVehicle, public ISubstepListener
{
public:
    Machine(EVehicle type, IPhysics& physics, const Vec3& pos, float yaw);
    ~Machine() override;
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    EVehicle Type() const override { return S.type; }
    void SetInput(const VehicleInput& in) override;
    Transform ModelTransform() const override { return Model(0); }
    BodyId Chassis() const override { return Ids[0]; }
    const std::vector<PartPose>& Parts() const override;
    VehicleTelemetry Telemetry() const override;
    SoilLoad TakeLoad() override;
    float Fill(SoilLoad& from); // straight into the tool
    float BackLoad() const { return BackForce.z; } // N, what the ground carries through the back of the bucket
    float Receive(SoilLoad& from, const Vec3& at) { Machine* m = BedUnder(at); return m ? m->Fill(from) : 0.f; } // takes what fits
    Machine* BedUnder(const Vec3& at) const; // truck or trailer below `at`
    const SoilLoad& Load() const override { return St.load; }
    float FrontAxle() const { return C[0].N + C[1].N; } // N, wheels of the first axle
    Vec3 SeatLocal() const override;
    Vec3 ExitLocal() const override { return S.exit; }
    Vec3 HitchLocal() const override;
    void SetFuel(float fraction) override { if (std::isfinite(fraction)) St.fuel = Clamp(fraction, 0.f, 1.f); }
    void Teleport(const Transform& model) override;
    void Save(std::vector<uint8_t>& out) const override;
    bool Restore(const uint8_t* data, size_t size) override;
    void PreSubstep(float dt) override;

    LoadProfile DrawnLoad() const { return Profile(); }

private:
    static constexpr int kMaxUnits = 6;
    static constexpr int kMaxContacts = 16;

    // Everything that is saved. Plain data only.
    struct State
    {
        Transform body[2];
        Vec3 vel[2], ang[2];
        SoilLoad load;
        float joint[4] = {};
        float omega[kMaxUnits] = {}, angle[kMaxUnits] = {};
        float engine = 0.f, fuel = 1.f;
        int gear = 0, dir = 0;
        float steer = 0.f;
        float slope = 0.f;       // rad, surface of the load against the horizontal, + = higher at the lip
        uint32_t coupled = 0;
    };
    struct Body { Transform model; Vec3 com, v, w; float mass = 0.f; };
    struct Contact
    {
        bool on = false;
        float e = 0.f, spring = 0.f, damper = 0.f, down = 0.f; // compression from the static position
        float N = 0.f;
        bool known = false;
        float level = 0.f;       // ground height the wheel feels: flowing mud changes the real one in jumps
        float wet = 0.f;         // 1 = liquid mud
        Vec3 seen;               // where that was
        Vec3 p, n, f, r, stick;
        float vf = 0.f, vl = 0.f;
        float f0 = 0.f, c = 0.f, lateral = 0.f, limit = 0.f, rolling = 0.f, slip = 0.f;
        TerrainSample ground;
    };
    struct Edge // a cutting edge moving through the soil
    {
        bool valid = false;
        Vec3 a, b;
        float strain = 0.f;      // m of elastic soil displacement
        float sunk = 0.f;        // m of elastic bearing under the edge
        Vec3 force;              // on the tool, world, N
        float draft = 0.f, up = 0.f;
        bool inSoil = false;
        EdgeResult soil;
    };
    struct EdgePose { Vec3 a, b, facing; };
    struct BackPoint // of the outside of a bucket
    {
        Vec3 last;              // world, one substep ago
        float press = 0.f;      // m of elastic soil displacement
        float force = 0.f;      // N
        float level = 0.f, bears = 0.f, wet = 0.f; // height and strength (Pa) of the ground it feels; 1 = liquid mud
        bool valid = false;
    };
    static constexpr int kBackPoints = 40;

    // VehicleCore.cpp
    Transform Model(int body) const;
    void ReadBodies();
    Vec3 VelAt(int body, const Vec3& p) const { return B[body].v + Cross(B[body].w, p - B[body].com); }
    float TailLoad = 1e9f;       // N on the rear of a dozer's tracks, smoothed over a tenth of a second
    bool TailUp() const { return S.type == EVehicle::Dozer && TailLoad < 0.03f * B[0].mass * kGravity; }
    void Push(int body, const Vec3& force, const Vec3& at) { P.AddForce(Ids[body], force, at); }
    void UpdateMass();
    void UpdateShapes();
    void ApplyLumps();
    void ApplyHull(float dt);
    void MakeHinge();
    void ToggleCoupling(bool automatic);
    void Uncouple();
    BodyId HitchBody() const { return Ids[S.hitchBody]; }
    float ExtraMass() const { return LoadMass; }

    // VehicleDrive.cpp
    void FindContacts(float dt);
    void ShearCurve(int i, float dt);
    void Engine(float dt);
    void Shift(float turbine, float dt);
    void SolveUnits(float dt);
    void ApplyTraction(float dt);
    void PressSoil(float dt);
    void Articulate(float dt);

    // VehicleBike.cpp
    void BikeControl(float dt);

    // VehicleTools.cpp
    void Tools(float dt);
    void ToolLumps(std::vector<Lump>& out) const;
    void Cut(Edge& e, int body, const EdgePose& pose, float room, float dt);
    void Dozer(float dt);
    void LoaderTool(float dt);
    float ArmSpeed(float wanted, float dt); // of a loader whose bucket may rest on the ground
    void ExcavatorTool(float dt);
    void Bed(float dt);
    void Hammer(const Vec3& tip, const Vec3& dir, float dt);
    float Flow(float dt);                         // pump: share of the full speed available now
    bool MoveJoint(int i, float speed, float dt);
    void Pour(float volume, const Vec3& at, const Vec3& rest, float radius, const Vec3& lip, const Vec3& vel); // out of the tool, into a bed or on the ground; `lip`: half its width

    void Transfer(SoilLoad& from, SoilLoad& to, float volume) const;
    // The bucket or bed as a container (VehicleLoad.h).
    bool Shell(Section& out) const;
    P2 ShellUp() const;
    LoadProfile Profile() const;
    float Room(bool supported) const;            // m3 it may hold now; supported = soil in front of the lip
    // VehicleSoil.cpp: loose soil as grains
    void TouchSoil();
    void Gather(float dt);
    float BedLevel() const;
    void Spill(float dt);                        // moves what does not fit into DumpDebt
    // Poses in design space of the tool's body.
    EdgePose BladePose() const;
    EdgePose BucketPose() const;
    Transform ArmPose() const;    // loader arms or blade push arms
    Transform ToolPose() const;   // blade, bucket (origin: edge centre, resp. pin)
    Transform HousePose() const;  // excavator upper structure
    Transform BoomPose() const;
    Transform StickPose() const;
    Transform BedPose() const;
    Vec3 TailLip() const; // world
    // VehicleBack.cpp: back, heel and floor of a bucket on the ground
    void PressBack(float dt);
    void ForgetBack();
    Vec3 BackTorque(const Vec3& pivot) const;

    IPhysics& P;
    ITerrain& T;
    const Spec& S;
    BodyId Ids[2] = {0, 0};
    int Count = 1;
    JointId Hinge = 0, Coupling = 0;
    Machine* Towing = nullptr;  // trailer behind, or the tractor in front of a trailer
    uint32_t Group = 0;
    Body B[2];
    State St;
    VehicleInput In;
    float Throttle = 0.f, Brake = 0.f;
    float Hyd[4] = {};          // smoothed levers
    float Jv[4] = {};           // joint speeds of this substep
    Contact C[kMaxContacts];
    float UnitTorque[kMaxUnits] = {}, UnitBrake[kMaxUnits] = {}, UnitTarget[kMaxUnits] = {}, UnitGov[kMaxUnits] = {};
    float PairDiff = 0.f, PairForce = 0.f, ShaftForce = 0.f;
    float LockTimer = 0.f; // s, differential locks stay in for a moment after a wheel has spun
    float TrackTarget[2] = {};
    float CrestTimer = 0.f, Fuelling = 0.f, EngineLoad = 0.f, HydPower = 0.f, HydPressure = 0.f, ShiftTimer = 0.f;
    float HoldSlope = 0.f; bool Holding = false; // dozer: the way the blade is kept on while its lever is at rest
    float FinalTorque = 0.f, IdleTimer = 0.f;
    bool Running = true, Hold = false, LastToolAction = false;
    float Speed = 0.f, MaxSlip = 0.f;
    float LoadMass = 0.f, AppliedMass = 0.f;
    float BladeRise = 0.f, BedTimer = 0.f, VibPhase = 0.f, SteerAngle = 0.f, FallTimer = 0.f, CoupleTimer = 0.f;
    float Forward = 0.f; // rider over the bars by himself, 0..1
    float Lean = 0.f, Heading = 0.f; // rider: the turn he is asking for (-1..1) and the line he holds when he asks for none
    bool OnLine = false;
    float DumpDebt = 0.f;
    float Catching = 0.f; // s, a bucket was emptied over this bed as grains
    float Buried = 0.f; // m, height of the heap outside above the lip of a raised bed
    float LastTilt = 0.f, Shake = 0.f, LastJv = 0.f;
    float GroundN = 0.f;
    float HammerWork = 0.f;
    BodyId HammerTarget = 0;
    Edge Blade, Ripper;
    BackPoint Back[kBackPoints];
    Vec3 BackForce, BackMoment; // of the ground on it, last substep; moment about the centre of mass
    // Loader arms on the ground. Lowering stops pushing at the ground, letting go floats, lowering again pushes in full.
    enum class EArms : uint32_t { Held, Lowering, Floating, Pushing };
    EArms Arms = EArms::Held;
    bool LowReverse = true;     // loader and truck: the short reverse gear, for starting off and climbing
    float ArmContact = 0.f;     // s, the ground has carried the bucket within this time
    float BackTouching = 0.f;   // points in contact, smoothed: the stiffness is shared among them
    Transform LastGood;
    uint32_t Steps = 0;
    bool ShapesDirty = true;
    std::vector<Lump> Extra;
    std::vector<Shape> ShapeBuf;
    mutable std::vector<PartPose> PartList;
};

// Machines of one simulation, in creation order: buckets find truck beds, tractors find trailers.
// Simulations may run on several threads: hold the lock while using the list.
std::vector<Machine*>& Fleet();
std::recursive_mutex& FleetLock();
} // namespace veh
} // namespace terra
