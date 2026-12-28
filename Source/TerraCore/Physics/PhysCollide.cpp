// Narrowphase: sphere, capsule and box against each other, rays and the heightfield.
#include "PhysCollide.h"

namespace terra
{
namespace phys
{
static float Comp(const Vec3& v, int i) { return i == 0 ? v.x : (i == 1 ? v.y : v.z); }
static Vec3 AbsV(const Vec3& v) { return {std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)}; }

WShape MakeWShape(const Shape& s, const Transform& body)
{
    WShape w;
    w.type = s.type;
    const Quat q = body.rot * s.local.rot;
    w.c = body.ToWorld(s.local.pos);
    w.ax[0] = q.Rotate({1.f, 0.f, 0.f});
    w.ax[1] = q.Rotate({0.f, 1.f, 0.f});
    w.ax[2] = q.Rotate({0.f, 0.f, 1.f});
    Vec3 e;
    if (s.type == Shape::Box)
    {
        w.he = s.halfExtents;
        e = AbsV(w.ax[0]) * w.he.x + AbsV(w.ax[1]) * w.he.y + AbsV(w.ax[2]) * w.he.z;
    }
    else
    {
        w.r = s.radius;
        w.hh = s.type == Shape::Capsule ? s.halfHeight : 0.f;
        e = AbsV(w.ax[0]) * w.hh + Vec3(w.r, w.r, w.r);
    }
    w.lo = w.c - e;
    w.hi = w.c + e;
    return w;
}

// ---- rounded segments (sphere = segment of zero length) ----

static bool RoundPoint(const Vec3& pa, float ra, const Vec3& pb, float rb, float margin, ManifoldPoint& out)
{
    const Vec3 d = pa - pb;
    const float len = Length(d);
    const float sep = len - ra - rb;
    if (sep > margin) return false;
    out.n = Normalize(d);
    out.sep = sep;
    out.p = pb + out.n * (rb + sep * 0.5f);
    return true;
}

static int RoundRound(const WShape& a, const WShape& b, float margin, ManifoldPoint* out)
{
    const Vec3 u = a.ax[0], v = b.ax[0], w = a.c - b.c;
    const float uv = Dot(u, v), uw = Dot(u, w), vw = Dot(v, w);
    const float denom = 1.f - uv * uv;
    if (a.hh > 0.f && b.hh > 0.f && denom < 0.005f)
    {
        // Almost parallel: two contacts at the ends of the overlap, so logs rest flat on logs.
        const float mid = -uw, half = b.hh * std::fabs(uv);
        const float lo = Clamp(mid - half, -a.hh, a.hh), hi = Clamp(mid + half, -a.hh, a.hh);
        int n = 0;
        const int count = hi - lo > 0.05f ? 2 : 1;
        for (int i = 0; i < count; ++i)
        {
            const Vec3 pa = a.c + u * (i == 0 ? lo : hi);
            const Vec3 pb = b.c + v * Clamp(Dot(pa - b.c, v), -b.hh, b.hh);
            if (RoundPoint(pa, a.r, pb, b.r, margin, out[n])) ++n;
        }
        return n;
    }
    float s = denom > 1e-6f ? Clamp((uv * vw - uw) / denom, -a.hh, a.hh) : 0.f;
    const float t = Clamp(s * uv + vw, -b.hh, b.hh);
    s = Clamp(t * uv - uw, -a.hh, a.hh);
    return RoundPoint(a.c + u * s, a.r, b.c + v * t, b.r, margin, out[0]) ? 1 : 0;
}

// Signed distance to a box (convex, negative inside) with outward normal.
static float BoxDistance(const WShape& box, const Vec3& p, Vec3* normal)
{
    const Vec3 d = p - box.c;
    float inner = -1e9f, outerSq = 0.f;
    int axis = 0;
    float sgn = 1.f;
    Vec3 outward;
    for (int i = 0; i < 3; ++i)
    {
        const float l = Dot(d, box.ax[i]);
        const float s = l < 0.f ? -1.f : 1.f;
        const float q = std::fabs(l) - Comp(box.he, i);
        if (q > inner) { inner = q; axis = i; sgn = s; }
        if (q > 0.f) { outerSq += q * q; outward += box.ax[i] * (s * q); }
    }
    if (outerSq > 0.f)
    {
        const float len = std::sqrt(outerSq);
        if (normal) *normal = len > 1e-7f ? outward / len : box.ax[axis] * sgn;
        return len;
    }
    if (normal) *normal = box.ax[axis] * sgn;
    return inner;
}

// a = sphere/capsule, b = box. Normal from b to a.
static int RoundBox(const WShape& a, const WShape& b, float margin, ManifoldPoint* out)
{
    const Vec3 u = a.ax[0];
    auto dist = [&](float t) { return BoxDistance(b, a.c + u * t, nullptr); };
    auto emit = [&](float t, ManifoldPoint& m)
    {
        const Vec3 p = a.c + u * t;
        const float d = BoxDistance(b, p, &m.n);
        m.sep = d - a.r;
        m.p = p - m.n * (d - m.sep * 0.5f);
        return m.sep <= margin;
    };
    if (a.hh <= 0.f) return emit(0.f, out[0]) ? 1 : 0;

    float lo = -a.hh, hi = a.hh;
    for (int i = 0; i < 22; ++i) // distance along the segment is convex
    {
        const float m1 = lo + (hi - lo) / 3.f, m2 = hi - (hi - lo) / 3.f;
        if (dist(m1) <= dist(m2)) hi = m2; else lo = m1;
    }
    const float best = 0.5f * (lo + hi), dBest = dist(best);
    if (dBest - a.r > margin) return 0;
    // Widen to the stretch that is practically as close: gives two contacts when lying flat.
    const float limit = dBest + 0.01f;
    float ends[2] = {-a.hh, a.hh};
    for (float& e : ends)
    {
        if (dist(e) <= limit) continue;
        float in = best, outT = e;
        for (int i = 0; i < 12; ++i)
        {
            const float m = 0.5f * (in + outT);
            if (dist(m) <= limit) in = m; else outT = m;
        }
        e = in;
    }
    int n = 0;
    if (ends[1] - ends[0] < 0.08f) return emit(best, out[0]) ? 1 : 0;
    if (emit(ends[0], out[n])) ++n;
    if (emit(ends[1], out[n])) ++n;
    if (n == 0 && emit(best, out[0])) n = 1;
    return n;
}

// ---- box-box: SAT, then face clipping or edge-edge ----

static int ClipFaces(const WShape& ref, int refAxis, const Vec3& n, const WShape& inc, float margin,
                     float flip, ManifoldPoint* out)
{
    // Incident face: most opposed to n.
    int ia = 0;
    float best = 0.f;
    for (int i = 0; i < 3; ++i)
    {
        const float d = Dot(inc.ax[i], n);
        if (std::fabs(d) > std::fabs(best)) { best = d; ia = i; }
    }
    const int i1 = (ia + 1) % 3, i2 = (ia + 2) % 3;
    const Vec3 fc = inc.c - inc.ax[ia] * (Comp(inc.he, ia) * (best < 0.f ? -1.f : 1.f));
    const Vec3 e1 = inc.ax[i1] * Comp(inc.he, i1), e2 = inc.ax[i2] * Comp(inc.he, i2);
    Vec3 poly[16] = {fc + e1 + e2, fc - e1 + e2, fc - e1 - e2, fc + e1 - e2};
    int count = 4;
    for (int k = 1; k <= 2; ++k)
    {
        const int ra = (refAxis + k) % 3;
        for (int side = 0; side < 2; ++side)
        {
            const Vec3 pn = ref.ax[ra] * (side ? 1.f : -1.f);
            const float limit = Dot(ref.c, pn) + Comp(ref.he, ra);
            Vec3 tmp[16];
            int m = 0;
            for (int i = 0; i < count; ++i)
            {
                const Vec3& p = poly[i];
                const Vec3& q = poly[(i + 1) % count];
                const float dp = Dot(p, pn) - limit, dq = Dot(q, pn) - limit;
                if (dp <= 0.f && m < 16) tmp[m++] = p;
                if ((dp < 0.f && dq > 0.f) || (dp > 0.f && dq < 0.f))
                    if (m < 16) tmp[m++] = p + (q - p) * (dp / (dp - dq));
            }
            count = m;
            for (int i = 0; i < count; ++i) poly[i] = tmp[i];
            if (count == 0) return 0;
        }
    }
    const float plane = Dot(ref.c, n) + Comp(ref.he, refAxis);
    int m = 0;
    for (int i = 0; i < count && m < kMaxManifold; ++i)
    {
        const float sep = Dot(poly[i], n) - plane;
        if (sep > margin) continue;
        out[m].p = poly[i] - n * (sep * 0.5f);
        out[m].n = n * flip;
        out[m].sep = sep;
        ++m;
    }
    return m;
}

static int BoxBox(const WShape& a, const WShape& b, float margin, ManifoldPoint* out)
{
    const Vec3 d = b.c - a.c;
    float faceSep = -1e9f, edgeSep = -1e9f;
    int faceAxis = 0, ei = 0, ej = 0;
    Vec3 faceN, edgeN;
    auto extent = [](const WShape& s, const Vec3& l)
    {
        return std::fabs(Dot(s.ax[0], l)) * s.he.x + std::fabs(Dot(s.ax[1], l)) * s.he.y +
               std::fabs(Dot(s.ax[2], l)) * s.he.z;
    };
    for (int i = 0; i < 6; ++i)
    {
        const Vec3 l = i < 3 ? a.ax[i] : b.ax[i - 3];
        const float t = Dot(d, l);
        const float sep = std::fabs(t) - extent(a, l) - extent(b, l);
        if (sep > margin) return 0;
        // Small preference for the first found face: keeps the manifold from flip-flopping.
        if (sep > faceSep + 0.002f) { faceSep = sep; faceAxis = i; faceN = t < 0.f ? -l : l; }
    }
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
        {
            Vec3 l = Cross(a.ax[i], b.ax[j]);
            const float len = Length(l);
            if (len < 0.05f) continue; // parallel edges: faces cover it
            l = l / len;
            const float t = Dot(d, l);
            const float sep = std::fabs(t) - extent(a, l) - extent(b, l);
            if (sep > margin) return 0;
            if (sep > edgeSep) { edgeSep = sep; ei = i; ej = j; edgeN = t < 0.f ? -l : l; }
        }

    if (edgeSep > faceSep + 0.01f + 0.05f * std::fabs(faceSep))
    {
        // Closest points of the two supporting edges.
        Vec3 pa = a.c, pb = b.c;
        for (int k = 0; k < 3; ++k)
        {
            if (k != ei) pa += a.ax[k] * (Comp(a.he, k) * (Dot(a.ax[k], edgeN) > 0.f ? 1.f : -1.f));
            if (k != ej) pb -= b.ax[k] * (Comp(b.he, k) * (Dot(b.ax[k], edgeN) > 0.f ? 1.f : -1.f));
        }
        const Vec3 u = a.ax[ei], v = b.ax[ej], w = pa - pb;
        const float uv = Dot(u, v), uw = Dot(u, w), vw = Dot(v, w), den = 1.f - uv * uv;
        const float s = Clamp((uv * vw - uw) / den, -Comp(a.he, ei), Comp(a.he, ei));
        const float t = Clamp((vw - uv * uw) / den, -Comp(b.he, ej), Comp(b.he, ej));
        out[0].p = (pa + u * s + pb + v * t) * 0.5f;
        out[0].n = -edgeN;
        out[0].sep = edgeSep;
        return 1;
    }
    if (faceAxis < 3) return ClipFaces(a, faceAxis, faceN, b, margin, -1.f, out);
    return ClipFaces(b, faceAxis - 3, -faceN, a, margin, 1.f, out);
}

int Collide(const WShape& a, const WShape& b, float margin, ManifoldPoint out[kMaxManifold])
{
    if (!Overlap(a.lo, a.hi, b.lo, b.hi, margin)) return 0;
    const bool boxA = a.type == Shape::Box, boxB = b.type == Shape::Box;
    if (boxA && boxB) return BoxBox(a, b, margin, out);
    if (!boxA && !boxB) return RoundRound(a, b, margin, out);
    if (boxB) return RoundBox(a, b, margin, out);
    const int n = RoundBox(b, a, margin, out);
    for (int i = 0; i < n; ++i) out[i].n = -out[i].n;
    return n;
}

// ---- rays ----

static bool RaySphere(const Vec3& c, float r, const Vec3& from, const Vec3& dir, float maxDist, float& dist, Vec3& n)
{
    const Vec3 m = from - c;
    const float b = Dot(m, dir), k = LengthSq(m) - r * r;
    if (k <= 0.f) { dist = 0.f; n = Normalize(m); return true; } // starts inside
    const float disc = b * b - k;
    if (b > 0.f || disc < 0.f) return false;
    dist = -b - std::sqrt(disc);
    if (dist > maxDist) return false;
    n = Normalize(m + dir * dist);
    return true;
}

bool RayShape(const WShape& s, const Vec3& from, const Vec3& dir, float maxDist, float& dist, Vec3& normal)
{
    if (s.type == Shape::Sphere) return RaySphere(s.c, s.r, from, dir, maxDist, dist, normal);
    if (s.type == Shape::Box)
    {
        const Vec3 m = from - s.c;
        float t0 = 0.f, t1 = maxDist;
        normal = -dir;
        for (int i = 0; i < 3; ++i)
        {
            const float o = Dot(m, s.ax[i]), v = Dot(dir, s.ax[i]), h = Comp(s.he, i);
            if (std::fabs(v) < 1e-8f)
            {
                if (std::fabs(o) > h) return false;
                continue;
            }
            float a = (-h - o) / v, b = (h - o) / v;
            float sgn = -1.f;
            if (a > b) { std::swap(a, b); sgn = 1.f; }
            if (a > t0) { t0 = a; normal = s.ax[i] * sgn; }
            t1 = std::min(t1, b);
            if (t0 > t1) return false;
        }
        dist = t0;
        return true;
    }
    // Capsule: caps, then the cylinder wall between them.
    bool hit = false;
    float best = maxDist;
    for (int i = 0; i < 2; ++i)
    {
        float t = 0.f;
        Vec3 n;
        if (RaySphere(s.c + s.ax[0] * (i ? s.hh : -s.hh), s.r, from, dir, best, t, n))
        {
            hit = true; best = t; normal = n;
        }
    }
    const Vec3 m = from - s.c;
    const float mu = Dot(m, s.ax[0]), du = Dot(dir, s.ax[0]);
    const Vec3 mp = m - s.ax[0] * mu, dp = dir - s.ax[0] * du;
    const float a = LengthSq(dp), b = Dot(mp, dp), c = LengthSq(mp) - s.r * s.r;
    if (c <= 0.f && std::fabs(mu) <= s.hh) { dist = 0.f; normal = Normalize(mp); return true; }
    if (a > 1e-10f && b * b - a * c >= 0.f)
    {
        const float t = (-b - std::sqrt(b * b - a * c)) / a;
        if (t >= 0.f && t < best && std::fabs(mu + du * t) <= s.hh)
        {
            hit = true; best = t; normal = Normalize(mp + dp * t);
        }
    }
    dist = best;
    return hit;
}

bool SphereTerrain(const ITerrain& t, const Vec3& c, float r, float margin, ManifoldPoint& out)
{
    const float h0 = t.HeightAt(c.x, c.y);
    if (c.z - h0 > 4.f * r + margin + 1.f) return false;
    // Plane under the point of contact; one refinement puts the sample where the sphere touches.
    Vec3 n = t.Sample(c.x, c.y).normal;
    const Vec3 q = c - n * r;
    n = t.Sample(q.x, q.y).normal;
    float sep = (c.z - h0) * n.z - r;
    const Vec3 q2 = c - n * r;
    const float sep2 = (q2.z - t.HeightAt(q2.x, q2.y)) * n.z;
    // Buried centre: only the vertical test is trustworthy.
    if (c.z > h0) sep = std::min(sep, sep2);
    out.n = n;
    out.sep = sep;
    // Ridges and steps narrower than the sphere: nearest terrain points around it.
    if (r > t.CellSize() * 0.8f)
    {
        static const float kRing[8][2] = {{1, 0}, {0.7071f, 0.7071f}, {0, 1}, {-0.7071f, 0.7071f},
                                          {-1, 0}, {-0.7071f, -0.7071f}, {0, -1}, {0.7071f, -0.7071f}};
        for (const auto& k : kRing)
        {
            const float x = c.x + k[0] * r * 0.7f, y = c.y + k[1] * r * 0.7f;
            const Vec3 d = c - Vec3(x, y, t.HeightAt(x, y));
            if (d.z <= 0.f) continue;
            const float len = Length(d);
            if (len - r < out.sep - 0.02f) { out.sep = len - r; out.n = d / len; }
        }
    }
    out.p = c - out.n * (r + out.sep * 0.5f);
    return out.sep <= margin;
}
} // namespace phys
} // namespace terra
