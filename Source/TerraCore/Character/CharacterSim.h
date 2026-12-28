// Deterministic on-foot controller on top of IPhysics / ITerrain. Positions are the feet, metres.
#pragma once

#include "IPhysics.h"

namespace terra
{
enum class ECharMove : uint8_t { Ground, Air, Slide, Swim, Climb, Mantle };

struct CharInput
{
    float moveX = 0.f, moveY = 0.f; // wanted world direction, length 0..1
    bool run = false;
    bool crouch = false;
    bool jump = false;              // held state; the controller detects the press
};

struct CharState
{
    Vec3 pos;                       // feet
    Vec3 vel;                       // own velocity, excluding the body stood on
    Vec3 baseVel;                   // velocity of the body stood on
    float carryYaw = 0.f;           // rad turned with the ground body during the last Step
    ECharMove mode = ECharMove::Air;
    bool crouched = false;
    float height = 1.78f;           // current capsule height
    BodyId groundBody = 0;
    Vec3 groundNormal{0.f, 0.f, 1.f};
    ESoil soil = ESoil::Topsoil;
    float moisture = 0.f;
    float waterDepth = 0.f;         // m of water above the feet
    float sink = 0.f;               // m the boots sink into the soil (visual and speed)
    float maxSlope = 0.8f;          // rad, walkable limit where standing
    float impact = 0.f;             // m/s of the last landing
    float severity = 0.f;           // 0..1 of the last landing
    uint32_t landings = 0;          // counts landings, so the view can react once
    uint32_t steps = 0;             // counts footfalls
    float mantle = 0.f;             // 0..1 progress while mantling
    float mantleHeight = 0.f;       // m of the ledge being climbed
};

class TERRACORE_API CharacterSim
{
public:
    static constexpr float kRadius = 0.3f;
    static constexpr float kStepUp = 0.4f;    // obstacles walked over
    static constexpr float kSnap = 0.35f;     // stays glued to the ground going down
    static constexpr float kMaxLedge = 2.3f;  // highest ledge that can be grabbed
    static constexpr float kWalkSpeed = 1.6f;
    static constexpr float kRunSpeed = 4.6f;
    static constexpr float kCrouchSpeed = 0.9f;
    static constexpr float kSwimSpeed = 1.1f;
    static constexpr float kJumpSpeed = 3.2f;

    explicit CharacterSim(IPhysics& physics) : P(physics) {}

    void SetBody(float standingHeight, float massKg);
    void Teleport(const Vec3& feet);
    void Step(float dt, const CharInput& in);
    const CharState& State() const { return S; }

    // Walkable slope limit on a soil, radians.
    static float SlopeLimit(ESoil soil, float moisture, float compaction, float looseDepth);

private:
    struct Probe { bool hit = false; float z = 0.f; Vec3 normal{0.f, 0.f, 1.f}; BodyId body = 0; };
    Probe FindGround(const Vec3& feet, float snap) const;
    void Substep(float h, const CharInput& in, bool jumpPressed);
    void GroundMove(float h, const CharInput& in, const Vec3& wish, bool jumpPressed);
    void AirMove(float h, const Vec3& wish);
    void SwimMove(float h, const CharInput& in, const Vec3& wish);
    void ClimbMove(float h, const CharInput& in, const Vec3& wish);
    void MantleMove(float h);
    bool TryMantle(const Vec3& dir);
    void MoveHorizontal(float h);
    bool Resolve(Vec3& feet, float bottom) const;
    bool HeadRoom(float height) const;
    void Push(const Vec3& dir, float h);
    void Land(float speed, float softness);
    void Footfall(float h, float speed);
    void LeaveGround(ECharMove to);

    IPhysics& P;
    CharState S;
    Vec3 Facing{1.f, 0.f, 0.f};
    float StandHeight = 1.78f;
    float Mass = 85.f;
    float Stride = 0.f;
    float AirTime = 0.f;
    float WaterSurface = -1e9f;   // held briefly so that sloshing water does not flicker
    float JumpBuffer = 0.f;
    bool JumpHeld = false;
    bool LeftFoot = false;
    Vec3 RideLocal;               // feet in the ground body's frame
    Quat RideRot;
    BodyId RideBody = 0;
    Vec3 MantleFrom, MantleTo;    // world, or local to MantleBody
    BodyId MantleBody = 0;
    float MantleTime = 0.f, MantleDuration = 1.f;
};
} // namespace terra
