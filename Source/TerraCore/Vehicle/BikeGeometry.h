// Where the parts of the motocross bike stand for a given steering angle and wheel travel. Drawing only: the contacts of the
// physics turn about an upright axis and move straight up, a real front wheel turns about the raked steering head and slides
// along the fork. Here the wheel always sits on its axle; the fork slides and the swingarm turns just as far as the tyre
// needs to stand on the ground that the contact found.
#pragma once

#include <algorithm>
#include <cmath>
#include "Vehicle/VehicleSim.h"

namespace terra
{
namespace bike
{
constexpr float kRake = 0.47f;                 // rad, steering head against the vertical
constexpr float kOffset = 0.024f;              // m, axle ahead of the steering axis
constexpr float kLeg = 0.74f;                  // m, axle below the middle of the steering head, along the axis, at rest
constexpr float kRadius[2] = {0.35f, 0.34f};   // m, front and rear, over the knobs
constexpr float kRound[2] = {0.050f, 0.070f};  // m, roundness of the tread across the tyre
constexpr float kDroop = 0.095f, kBump = 0.21f; // m, wheel travel down and up from rest; beyond it the tyre gives
constexpr float kPivotX = -0.18f, kPivotZ = 0.42f; // swingarm bearing

struct Pose { Transform head, fork, arm, wheel[2]; float slide = 0.f; };

inline Vec3 Head() // middle of the steering head
{
    return {0.74f - kOffset * std::cos(kRake) - kLeg * std::sin(kRake), 0.f, kRadius[0] - kOffset * std::sin(kRake) + kLeg * std::cos(kRake)};
}

// Travel: of the two contacts, m up. Ground: its normal under each wheel in the space of the bike.
inline Pose Place(float steer, const float (&travel)[2], const Vec3 (&ground)[2])
{
    // Height of a wheel centre above the ground it touches: the thin disc of the physics, the round tyre that is drawn.
    const auto disc = [](int i, float across) { return kRadius[i] * std::sqrt(std::max(0.05f, 1.f - across * across)); };
    const auto tyre = [](int i, float across) { return (kRadius[i] - kRound[i]) * std::sqrt(std::max(0.05f, 1.f - across * across)) + kRound[i]; };
    Pose r;
    r.head.pos = Head();
    r.head.rot = veh::PitchUp(kRake) * veh::YawRight(steer);
    const Vec3 along = r.head.rot.Rotate({0.f, 0.f, 1.f}), across = r.head.rot.Rotate({0.f, 1.f, 0.f});
    const Vec3 rest = r.head.ToWorld({kOffset, 0.f, -kLeg});
    Vec3 n = ground[0];
    if (Dot(along, n) < 0.35f) n = {0.f, 0.f, 1.f};
    const Vec3 front(0.74f, 0.f, kRadius[0] + travel[0]);
    const float want = Dot(front - rest, n) - disc(0, Dot(veh::YawRight(steer).Rotate({0.f, 1.f, 0.f}), n)) + tyre(0, Dot(across, n));
    r.slide = Clamp(want / Dot(along, n), -kDroop / std::cos(kRake), kBump / std::cos(kRake));
    r.fork = Compose(r.head, {{0.f, 0.f, r.slide}, Quat()});
    r.wheel[0] = {r.head.ToWorld({kOffset, 0.f, r.slide - kLeg}), r.head.rot};

    n = ground[1].z < 0.35f ? Vec3(0.f, 0.f, 1.f) : ground[1];
    const Vec3 pivot(kPivotX, 0.f, kPivotZ), back(-0.74f, 0.f, kRadius[1] + travel[1]), restBack(-0.74f, 0.f, kRadius[1]);
    const float arm = Length(restBack - pivot), height = Dot(back - pivot, n) - disc(1, n.y) + tyre(1, n.y);
    const float low = std::asin((restBack.z - kDroop - pivot.z) / arm), high = std::asin((restBack.z + kBump - pivot.z) / arm);
    float a = std::asin((restBack.z - pivot.z) / arm); // of the arm above the horizontal, backwards
    for (int i = 0; i < 5; ++i) a = Clamp(a + (height / arm + std::cos(a) * n.x - std::sin(a) * n.z) / std::max(0.3f, std::sin(a) * n.x + std::cos(a) * n.z), low, high);
    r.arm = {pivot, veh::PitchUp(-a)};
    r.wheel[1].pos = pivot + Vec3(-arm * std::cos(a), 0.f, arm * std::sin(a));
    return r;
}
} // namespace bike
} // namespace terra