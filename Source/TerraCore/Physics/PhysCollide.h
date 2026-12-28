// Internal to Physics/: small matrix type, world-space shapes and narrowphase.
#pragma once

#include "IPhysics.h"

namespace terra
{
namespace phys
{
struct Mat3
{
    Vec3 c0, c1, c2; // columns
    Vec3 operator*(const Vec3& v) const { return c0 * v.x + c1 * v.y + c2 * v.z; }
};

// Shape in world space, rebuilt every substep for awake bodies.
struct WShape
{
    Shape::Type type = Shape::Sphere;
    Vec3 c;
    Vec3 ax[3];
    Vec3 he;          // box
    float r = 0.f;    // sphere, capsule
    float hh = 0.f;   // capsule half segment along ax[0]
    Vec3 lo, hi;      // bounds
};
WShape MakeWShape(const Shape& s, const Transform& body);

inline bool Overlap(const Vec3& aLo, const Vec3& aHi, const Vec3& bLo, const Vec3& bHi, float m)
{
    return aLo.x <= bHi.x + m && bLo.x <= aHi.x + m && aLo.y <= bHi.y + m && bLo.y <= aHi.y + m &&
           aLo.z <= bHi.z + m && bLo.z <= aHi.z + m;
}

struct ManifoldPoint { Vec3 p; Vec3 n; float sep = 0.f; }; // n points from B to A
constexpr int kMaxManifold = 8;

// Returns the number of points closer than `margin` (negative sep = penetration).
int Collide(const WShape& a, const WShape& b, float margin, ManifoldPoint out[kMaxManifold]);

// Ray against one shape; dir is unit. Returns false on a miss.
bool RayShape(const WShape& s, const Vec3& from, const Vec3& dir, float maxDist, float& dist, Vec3& normal);

// Sphere against the heightfield. n points out of the ground.
bool SphereTerrain(const ITerrain& t, const Vec3& c, float r, float margin, ManifoldPoint& out);
} // namespace phys
} // namespace terra
