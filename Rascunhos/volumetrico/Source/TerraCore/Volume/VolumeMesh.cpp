#include "VolumeMesh.h"

namespace terra
{
namespace
{
// Edge e runs along axis e / 4 from this corner.
int LowCorner(int e)
{
    const int axis = e / 4, k = e % 4, u = (axis + 1) % 3, v = (axis + 2) % 3;
    return ((k & 1) << u) | ((k >> 1) << v);
}
int EdgeBetween(int a, int b)
{
    const int low = std::min(a, b), diff = a ^ b, axis = diff == 1 ? 0 : diff == 2 ? 1 : 2, u = (axis + 1) % 3, v = (axis + 2) % 3;
    return axis * 4 + ((low >> u) & 1) + ((low >> v) & 1) * 2;
}
bool OnFace(int e, int axis, int side)
{
    return axis != e / 4 && ((LowCorner(e) >> axis) & 1) == side;
}

// The table is worked out instead of typed. On each face the crossings are joined so that ground corners which touch
// only across a diagonal stay apart. That depends on the face alone, so both cells at a face draw the same lines and
// no hole can appear.
struct Table
{
    VolumeCase cases[256];

    Table()
    {
        for (int signs = 1; signs < 255; ++signs)
        {
            int next[12];
            std::fill(next, next + 12, -1);
            for (int axis = 0; axis < 3; ++axis)
                for (int side = 0; side < 2; ++side)
                {
                    const int u = (axis + 1) % 3, v = (axis + 2) % 3, base = side << axis;
                    // Around the face, counter-clockwise from outside.
                    int ring[4] = {base, base | 1 << u, base | 1 << u | 1 << v, base | 1 << v};
                    if (side == 0) std::swap(ring[1], ring[3]);
                    const auto ground = [&](int i) { return (signs >> ring[i & 3] & 1) != 0; };
                    for (int i = 0; i < 4; ++i)
                    {
                        if (!ground(i) || ground(i + 3)) continue; // a run of ground corners starts here
                        int j = i;
                        while (ground(j + 1)) ++j;
                        next[EdgeBetween(ring[(i + 3) & 3], ring[i])] = EdgeBetween(ring[j & 3], ring[(j + 1) & 3]);
                    }
                }
            bool used[12] = {};
            for (int e = 0; e < 12; ++e)
            {
                if (next[e] < 0 || used[e]) continue;
                int loop[12], n = 0;
                for (int k = e; !used[k]; k = next[k]) { used[k] = true; loop[n++] = k; }
                Cut(loop, 0, n - 1, cases[signs]);
            }
        }
    }

    // A triangle with all corners on one face of the cell would lie against the neighbour's: avoid it where possible.
    static int Flat(int a, int b, int c)
    {
        for (int axis = 0; axis < 3; ++axis)
            for (int side = 0; side < 2; ++side) if (OnFace(a, axis, side) && OnFace(b, axis, side) && OnFace(c, axis, side)) return 1;
        return 0;
    }
    static int Cost(const int* loop, int i, int j, int* apex)
    {
        if (j - i < 2) return 0;
        int best = 1000;
        for (int k = i + 1; k < j; ++k)
        {
            const int c = Flat(loop[i], loop[k], loop[j]) * 10 + Cost(loop, i, k, nullptr) + Cost(loop, k, j, nullptr);
            if (c < best) { best = c; if (apex) *apex = k; }
        }
        return best;
    }
    static void Cut(const int* loop, int i, int j, VolumeCase& out)
    {
        if (j - i < 2) return;
        int k = i + 1;
        Cost(loop, i, j, &k);
        out.edge[out.count++] = static_cast<uint8_t>(loop[i]);
        out.edge[out.count++] = static_cast<uint8_t>(loop[k]);
        out.edge[out.count++] = static_cast<uint8_t>(loop[j]);
        Cut(loop, i, k, out);
        Cut(loop, k, j, out);
    }
};
const Table& Cases()
{
    static const Table t; // immutable
    return t;
}
} // namespace

const VolumeCase& GetVolumeCase(int signs) { return Cases().cases[signs & 255]; }

namespace
{
// Never quite at a sample, where several vertices would fall together and leave triangles without area.
float Crossing(float da, float db) { return Clamp(da / (da - db), 0.01f, 0.99f); }
}

double HitVolumeCell(const float (&d)[8], const double (&from)[3], const double (&dir)[3])
{
    int signs = 0;
    for (int i = 0; i < 8; ++i) signs |= (d[i] < 0.f ? 1 : 0) << i;
    const VolumeCase& c = GetVolumeCase(signs);
    double best = -1.0;
    for (int t = 0; t < c.count; t += 3)
    {
        double p[3][3];
        for (int k = 0; k < 3; ++k)
        {
            const int e = c.edge[t + k], a = LowCorner(e), axis = e / 4, b = a | 1 << axis;
            for (int i = 0; i < 3; ++i) p[k][i] = a >> i & 1;
            p[k][axis] += Crossing(d[a], d[b]);
        }
        double u[3], v[3], s[3];
        for (int i = 0; i < 3; ++i) { u[i] = p[1][i] - p[0][i]; v[i] = p[2][i] - p[0][i]; s[i] = from[i] - p[0][i]; }
        const auto cross = [](const double (&x)[3], const double (&y)[3], double (&r)[3]) { r[0] = x[1] * y[2] - x[2] * y[1]; r[1] = x[2] * y[0] - x[0] * y[2]; r[2] = x[0] * y[1] - x[1] * y[0]; };
        const auto dot = [](const double (&x)[3], const double (&y)[3]) { return x[0] * y[0] + x[1] * y[1] + x[2] * y[2]; };
        double h[3], q[3];
        cross(dir, v, h);
        const double det = dot(u, h);
        if (std::fabs(det) < 1e-14) continue;
        cross(s, u, q);
        const double a = dot(s, h) / det, b = dot(dir, q) / det, way = dot(v, q) / det;
        constexpr double kSlack = 1e-6; // a ray may not slip between two triangles
        if (a < -kSlack || b < -kSlack || a + b > 1.0 + kSlack || way < -kSlack) continue;
        if (best < 0.0 || way < best) best = std::max(0.0, way);
    }
    return best;
}

void BuildVolumeMesh(const VolumeSnapshot& in, VolumeMesh& out)
{
    out.chunk = in.chunk;
    out.version = in.version;
    out.vertices.clear();
    out.triangles.clear();
    const int n = in.cells, side = in.Side();
    if (n < 1 || in.samples.size() != size_t(side) * side * side) return;
    const VolumeSample* s = in.samples.data() + (side + 1) * side + 1; // the chunk's first sample
    const int step[3] = {1, side, side * side};
    const auto at = [&](int x, int y, int z) { return (z * side + y) * side + x; };

    const Table& table = Cases();
    std::vector<int32_t> known(size_t(n + 1) * (n + 1) * (n + 1) * 3, -1);

    const auto gradient = [&](int i)
    {
        return Vec3(float(int(s[i + step[0]].distance) - s[i - step[0]].distance), float(int(s[i + step[1]].distance) - s[i - step[1]].distance),
            float(int(s[i + step[2]].distance) - s[i - step[2]].distance));
    };
    const auto vertex = [&](int x, int y, int z, int axis)
    {
        int32_t& slot = known[size_t((z * (n + 1) + y) * (n + 1) + x) * 3 + axis];
        if (slot >= 0) return static_cast<uint32_t>(slot);
        slot = static_cast<int32_t>(out.vertices.size());
        const int a = at(x, y, z), b = a + step[axis];
        const float da = s[a].distance, db = s[b].distance;
        const float t = Crossing(da, db);
        VolumeVertex v;
        float g[3] = {float(in.base[0] + x), float(in.base[1] + y), float(in.base[2] + z)};
        g[axis] += t;
        v.pos = Vec3(in.origin.x + g[0] * in.voxel, in.origin.y + g[1] * in.voxel, in.origin.z + g[2] * in.voxel);
        const Vec3 ga = gradient(a), gb = gradient(b);
        v.normal = Normalize(ga + (gb - ga) * t);

        // The look comes from the ground around the vertex, blended over about a voxel and a half.
        const bool low = s[a].distance < 0;
        const int c = low ? a : b;
        const float along = low ? t : t - 1.f; // of the vertex, from the ground sample
        float weight[kSoilCount] = {}, sum = 0.f, wet = 0.f, dense = 0.f, touched = 0.f;
        for (int k = -1; k <= 1; ++k)
            for (int j = -1; j <= 1; ++j)
                for (int i = -1; i <= 1; ++i)
                {
                    const VolumeSample& q = s[c + i * step[0] + j * step[1] + k * step[2]];
                    float o[3] = {float(i), float(j), float(k)};
                    o[axis] -= along;
                    if (q.distance >= 0) continue;
                    const float w = std::max(0.f, 2.1f - (o[0] * o[0] + o[1] * o[1] + o[2] * o[2]));
                    weight[q.soil] += w;
                    wet += w * q.moisture;
                    dense += w * q.compaction;
                    touched += w * q.touched;
                    sum += w;
                }
        const float scale = 1.f / sum; // the ground sample itself always counts
        int left = 255, most = 0;
        for (int k = 0; k < kSoilCount; ++k)
        {
            v.weight[k] = static_cast<uint8_t>(weight[k] * scale * 255.f);
            left -= v.weight[k];
            if (weight[k] > weight[most]) most = k;
        }
        v.weight[most] = static_cast<uint8_t>(v.weight[most] + left);
        v.moisture = static_cast<uint8_t>(wet * scale + 0.5f);
        v.compaction = static_cast<uint8_t>(dense * scale + 0.5f);
        v.touched = static_cast<uint8_t>(touched * scale * 255.f + 0.5f);
        out.vertices.push_back(v);
        return static_cast<uint32_t>(slot);
    };

    int corner[8], low[12][3];
    for (int i = 0; i < 8; ++i) corner[i] = at(i & 1, i >> 1 & 1, i >> 2 & 1);
    for (int e = 0; e < 12; ++e) { const int c = LowCorner(e); low[e][0] = c & 1; low[e][1] = c >> 1 & 1; low[e][2] = c >> 2 & 1; }
    for (int z = 0; z < n; ++z)
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
            {
                const int i = at(x, y, z);
                int signs = 0;
                for (int k = 0; k < 8; ++k) signs |= (s[i + corner[k]].distance < 0 ? 1 : 0) << k;
                const VolumeCase& c = table.cases[signs];
                for (int k = 0; k < c.count; ++k)
                {
                    const int e = c.edge[k];
                    out.triangles.push_back(vertex(x + low[e][0], y + low[e][1], z + low[e][2], e / 4));
                }
            }
}
} // namespace terra