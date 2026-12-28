// TerraCore shared math. Pure C++17, no Unreal includes.
// Units: metres, kilograms, seconds, newtons, radians.
// Axes match Unreal: X forward, Y right, Z up (left-handed). Unreal side multiplies positions by 100.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// Unreal defines TERRACORE_API (as DLLEXPORT/DLLIMPORT) through UBT; the standalone test build does not.
#ifdef TERRACORE_API
#include "HAL/Platform.h" // the one Unreal include: what DLLEXPORT means
#else
#define TERRACORE_API
#endif

namespace terra
{
constexpr float kPi = 3.14159265358979f;
constexpr float kGravity = 9.81f;

inline float Clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Smooth01(float t) { t = Clamp(t, 0.f, 1.f); return t * t * (3.f - 2.f * t); }

struct Vec3
{
    float x = 0.f, y = 0.f, z = 0.f;
    Vec3() = default;
    Vec3(float X, float Y, float Z) : x(X), y(Y), z(Z) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
};
inline Vec3 operator*(float s, const Vec3& v) { return v * s; }
inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float LengthSq(const Vec3& v) { return Dot(v, v); }
inline float Length(const Vec3& v) { return std::sqrt(LengthSq(v)); }
inline Vec3 Normalize(const Vec3& v, const Vec3& fallback = Vec3(0.f, 0.f, 1.f))
{
    const float l = Length(v);
    return l > 1e-8f ? v / l : fallback;
}

// Component order x,y,z,w and composition order are the same as FQuat: (a*b) applies b first.
struct Quat
{
    float x = 0.f, y = 0.f, z = 0.f, w = 1.f;
    Quat() = default;
    Quat(float X, float Y, float Z, float W) : x(X), y(Y), z(Z), w(W) {}
    static Quat FromAxisAngle(const Vec3& axis, float angle)
    {
        const Vec3 n = Normalize(axis);
        const float s = std::sin(angle * 0.5f);
        return {n.x * s, n.y * s, n.z * s, std::cos(angle * 0.5f)};
    }
    Quat operator*(const Quat& b) const
    {
        return {w * b.x + x * b.w + y * b.z - z * b.y,
                w * b.y - x * b.z + y * b.w + z * b.x,
                w * b.z + x * b.y - y * b.x + z * b.w,
                w * b.w - x * b.x - y * b.y - z * b.z};
    }
    Quat Conjugate() const { return {-x, -y, -z, w}; }
    Vec3 Rotate(const Vec3& v) const
    {
        const Vec3 q(x, y, z);
        const Vec3 t = Cross(q, v) * 2.f;
        return v + t * w + Cross(q, t);
    }
    Vec3 Unrotate(const Vec3& v) const { return Conjugate().Rotate(v); }
    void Renormalize()
    {
        const float l = std::sqrt(x * x + y * y + z * z + w * w);
        if (l > 1e-8f) { x /= l; y /= l; z /= l; w /= l; } else { *this = Quat(); }
    }
};

struct Transform
{
    Vec3 pos;
    Quat rot;
    Vec3 ToWorld(const Vec3& local) const { return pos + rot.Rotate(local); }
    Vec3 ToLocal(const Vec3& world) const { return rot.Unrotate(world - pos); }
};
// parent * child
inline Transform Compose(const Transform& parent, const Transform& child)
{
    Transform r;
    r.pos = parent.ToWorld(child.pos);
    r.rot = parent.rot * child.rot;
    r.rot.Renormalize();
    return r;
}
} // namespace terra
