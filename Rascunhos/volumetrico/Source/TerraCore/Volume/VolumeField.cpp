#include "VolumeField.h"
#include "VolumeMesh.h"

#include <cstring>

namespace terra
{
bool CheckVolumeConfig(const VolumeConfig& c, std::string* why)
{
    const auto fail = [why](const char* text) { if (why) *why = text; return false; };
    const auto in = [](float v, float lo, float hi) { return v >= lo && v <= hi; }; // false for NaN
    if (c.chunkCells != 8 && c.chunkCells != 16 && c.chunkCells != 32 && c.chunkCells != 64) return fail("chunkCells must be 8, 16, 32 or 64");
    if (!in(c.voxel, 0.02f, 4.f)) return fail("voxel must be 0.02 to 4 m");
    if (!in(c.bandCells, 2.f, 16.f)) return fail("bandCells must be 2 to 16");
    if (c.chunksX < 1 || c.chunksY < 1 || c.chunksZ < 1 || c.chunksX > 256 || c.chunksY > 256 || c.chunksZ > 64) return fail("between 1 and 256 x 256 x 64 chunks");
    const double samples = double(c.chunksX) * c.chunksY * c.chunksZ * c.chunkCells * c.chunkCells * c.chunkCells;
    if (samples > 128.0 * 1024 * 1024) return fail("more than 128 million samples");
    const float height = c.chunksZ * c.chunkCells * c.voxel;
    if (!in(c.surface, 6.f * c.voxel, height - 6.f * c.voxel)) return fail("surface must lie inside the volume");
    if (!in(c.floor, 0.f, c.surface)) return fail("floor must be between 0 and surface");
    if (!in(c.relief, 0.f, std::min(c.surface, height - c.surface) * 0.6f)) return fail("relief does not fit in the volume");
    if (!in(c.reliefLength, 4.f * c.voxel, 1e5f)) return fail("reliefLength is too short");
    if (c.layers.empty() || c.layers.size() > 32 || c.lenses.size() > 64) return fail("1 to 32 layers and at most 64 kinds of lens");
    for (const VolumeLayer& l : c.layers)
        if (static_cast<int>(l.soil) >= kSoilCount || !in(l.thickness, 0.f, 1e4f) || !in(l.undulation, 0.f, 1e3f) || !in(l.moisture, 0.f, 1.f) || !(l.compaction <= 1.f))
            return fail("a layer has a value out of range");
    for (const VolumeLens& l : c.lenses)
        if (static_cast<int>(l.soil) >= kSoilCount || l.count < 0 || l.count > 4096 || !in(l.radiusMin, 0.f, 1e3f) || !in(l.radiusMax, l.radiusMin, 1e3f) ||
            !in(l.flatness, 0.05f, 20.f) || !in(l.depthMin, 0.f, 1e4f) || !in(l.depthMax, l.depthMin, 1e4f) || !in(l.moisture, 0.f, 1.f) || !(l.compaction <= 1.f))
            return fail("a lens has a value out of range");
    return true;
}

float VolumeBrush::Distance(const Vec3& p) const
{
    if (shape == Box)
    {
        const Vec3 l = rot.Unrotate(p - a);
        const Vec3 q(std::fabs(l.x) - half.x + radius, std::fabs(l.y) - half.y + radius, std::fabs(l.z) - half.z + radius);
        const Vec3 o(std::max(q.x, 0.f), std::max(q.y, 0.f), std::max(q.z, 0.f));
        return Length(o) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.f) - radius;
    }
    const Vec3 ab = b - a;
    const float l2 = LengthSq(ab);
    const float t = l2 > 1e-12f ? Clamp(Dot(p - a, ab) / l2, 0.f, 1.f) : 0.f;
    return Length(p - a - ab * t) - radius;
}

void VolumeBrush::Bounds(Vec3& lo, Vec3& hi) const
{
    if (shape == Box)
    {
        const Vec3 x = rot.Rotate(Vec3(half.x, 0, 0)), y = rot.Rotate(Vec3(0, half.y, 0)), z = rot.Rotate(Vec3(0, 0, half.z));
        const Vec3 e(std::fabs(x.x) + std::fabs(y.x) + std::fabs(z.x), std::fabs(x.y) + std::fabs(y.y) + std::fabs(z.y), std::fabs(x.z) + std::fabs(y.z) + std::fabs(z.z));
        lo = a - e; hi = a + e;
        return;
    }
    const Vec3 r(radius, radius, radius);
    lo = Vec3(std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)) - r;
    hi = Vec3(std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)) + r;
}

VolumeField::VolumeField(const VolumeConfig& c) : cfg(c)
{
    shift = 0;
    while ((1 << shift) < cfg.chunkCells) ++shift;
    mask = cfg.chunkCells - 1;
    dim[0] = cfg.chunksX * cfg.chunkCells;
    dim[1] = cfg.chunksY * cfg.chunkCells;
    dim[2] = cfg.chunksZ * cfg.chunkCells;
    band = cfg.bandCells * cfg.voxel;
    unit = band / 32767.f;
    cellVolume = double(cfg.voxel) * cfg.voxel * cfg.voxel;
    origin = Vec3(-0.5f * dim[0] * cfg.voxel, -0.5f * dim[1] * cfg.voxel, -cfg.surface);
    floorCells = 2 + static_cast<int>(std::ceil(cfg.floor / cfg.voxel));
    outside.distance = 32767;
    const SoilModel& model = GetSoilModel();
    for (int s = 0; s < kSoilCount; ++s)
        for (int k = 0; k < 256; ++k)
            density[s][k] = model.material[s].density / SoilVolumeFactor(static_cast<ESoil>(s), k / 255.f);

    // Lenses first: every chunk looks at all of them.
    uint32_t h = cfg.seed * 2654435761u + 12345u;
    const auto roll = [&h] { h ^= h << 13; h ^= h >> 17; h ^= h << 5; return static_cast<float>(h >> 8) / 16777216.f; };
    if (h == 0) h = 1;
    for (const VolumeLens& kind : cfg.lenses)
        for (int i = 0; i < kind.count; ++i)
        {
            Lens l;
            const float x = origin.x + roll() * dim[0] * cfg.voxel, y = origin.y + roll() * dim[1] * cfg.voxel;
            l.centre = Vec3(x, y, SurfaceHeight(x, y) - Lerp(kind.depthMin, kind.depthMax, roll()));
            l.radius = Lerp(kind.radiusMin, kind.radiusMax, roll());
            l.flatness = kind.flatness;
            l.kind = &kind;
            l.seed = h;
            lensList.push_back(l);
        }
    chunks.resize(size_t(cfg.chunksX) * cfg.chunksY * cfg.chunksZ);
    isDirty.assign(chunks.size(), 0);
    altered.assign(size_t(dim[0]) * dim[1], 0);
    for (int i = 0; i < ChunkCount(); ++i) Generate(i, chunks[i].samples);
}

void VolumeField::ChunkBounds(int chunk, Vec3& lo, Vec3& hi) const
{
    const float s = cfg.chunkCells * cfg.voxel;
    lo = origin + Vec3(float(chunk % cfg.chunksX), float(chunk / cfg.chunksX % cfg.chunksY), float(chunk / cfg.chunksX / cfg.chunksY)) * s;
    hi = lo + Vec3(s, s, s);
}

int16_t VolumeField::Pack(float metres) const
{
    const float q = Clamp(metres / unit, -32767.f, 32767.f);
    return static_cast<int16_t>(q < 0.f ? q - 0.5f : q + 0.5f);
}

VolumeField::Box VolumeField::Clip(const Vec3& lo, const Vec3& hi) const
{
    Box b;
    const float l[3] = {lo.x - origin.x, lo.y - origin.y, lo.z - origin.z}, h[3] = {hi.x - origin.x, hi.y - origin.y, hi.z - origin.z};
    for (int i = 0; i < 3; ++i)
    {
        // Clamped as floats: a brush far away must not overflow an int.
        b.lo[i] = static_cast<int>(std::floor(Clamp(l[i] / cfg.voxel, 1.f, float(dim[i]))));
        b.hi[i] = static_cast<int>(std::ceil(Clamp(h[i] / cfg.voxel, -1.f, float(dim[i] - 2))));
    }
    return b;
}

// The ground ends one and a half cells inside the lattice, so that its sides and bottom are closed like any surface.
float VolumeField::Wall(int x, int y, int z) const
{
    const float qx = std::max(1.5f - x, x - (dim[0] - 2.5f)), qy = std::max(1.5f - y, y - (dim[1] - 2.5f)), qz = std::max(1.5f - z, z - (dim[2] - 2.5f));
    const Vec3 o(std::max(qx, 0.f), std::max(qy, 0.f), std::max(qz, 0.f));
    return (Length(o) + std::min(std::max(qx, std::max(qy, qz)), 0.f)) * cfg.voxel;
}

float VolumeField::Distance(const Vec3& p) const
{
    // Far outside means far from the ground; clamped so that the conversion to int is safe.
    const float fx = Clamp((p.x - origin.x) / cfg.voxel, -2.f, dim[0] + 1.f), fy = Clamp((p.y - origin.y) / cfg.voxel, -2.f, dim[1] + 1.f), fz = Clamp((p.z - origin.z) / cfg.voxel, -2.f, dim[2] + 1.f);
    const int x = static_cast<int>(std::floor(fx)), y = static_cast<int>(std::floor(fy)), z = static_cast<int>(std::floor(fz));
    const float u = fx - x, v = fy - y, w = fz - z;
    const auto row = [&](int j, int k) { return Lerp(D(x, j, k), D(x + 1, j, k), u); };
    return Lerp(Lerp(row(y, z), row(y + 1, z), v), Lerp(row(y, z + 1), row(y + 1, z + 1), v), w);
}

Vec3 VolumeField::Normal(const Vec3& p) const
{
    const float e = cfg.voxel * 0.5f;
    return Normalize(Vec3(Distance(p + Vec3(e, 0, 0)) - Distance(p - Vec3(e, 0, 0)), Distance(p + Vec3(0, e, 0)) - Distance(p - Vec3(0, e, 0)),
        Distance(p + Vec3(0, 0, e)) - Distance(p - Vec3(0, 0, e))));
}

const VolumeSample& VolumeField::Nearest(const Vec3& p) const
{
    const auto cell = [this](float v, float o, int n) { return static_cast<int>(Clamp((v - o) / cfg.voxel + 0.5f, 0.f, float(n - 1))); };
    return At(cell(p.x, origin.x, dim[0]), cell(p.y, origin.y, dim[1]), cell(p.z, origin.z, dim[2]));
}

// Meets the triangles that are drawn and touched, not the smooth field between the samples: where ground touches ground
// only across a corner the two differ, and a ray would stop at soil that nobody sees.
TerrainHit VolumeField::Raycast(const Vec3& from, const Vec3& dir, float maxDistance) const
{
    TerrainHit h;
    const Vec3 u = Normalize(dir);
    const double p[3] = {(double(from.x) - origin.x) / cfg.voxel, (double(from.y) - origin.y) / cfg.voxel, (double(from.z) - origin.z) / cfg.voxel}, v[3] = {u.x, u.y, u.z}, end = double(maxDistance) / cfg.voxel;
    if (!std::isfinite(p[0] + p[1] + p[2] + v[0] + v[1] + v[2] + end)) return h;
    if (Distance(from) < 0.f) { h.hit = true; h.point = from; h.normal = Normal(from); return h; }
    constexpr double kNear = 1.8, kNudge = 1e-6; // cells
    for (double t = 0.0; t < end;)
    {
        const double q[3] = {p[0] + v[0] * t, p[1] + v[1] * t, p[2] + v[2] * t};
        const double d = Distance(Vec3(float(origin.x + q[0] * cfg.voxel), float(origin.y + q[1] * cfg.voxel), float(origin.z + q[2] * cfg.voxel))) / cfg.voxel;
        if (d > kNear) { t += (d - kNear) * 0.7 + 0.05; continue; } // nothing near: a stride, but less than the field promises
        double out = 1e9, local[3];
        int cell[3];
        for (int i = 0; i < 3; ++i)
        {
            cell[i] = static_cast<int>(std::floor(q[i] + v[i] * kNudge));
            local[i] = q[i] - cell[i];
            if (v[i] != 0.0) out = std::min(out, ((v[i] > 0.0 ? 1.0 : 0.0) - local[i]) / v[i]);
        }
        if (cell[0] >= 0 && cell[1] >= 0 && cell[2] >= 0 && cell[0] < dim[0] - 1 && cell[1] < dim[1] - 1 && cell[2] < dim[2] - 1)
        {
            float corner[8];
            for (int i = 0; i < 8; ++i) corner[i] = D(cell[0] + (i & 1), cell[1] + (i >> 1 & 1), cell[2] + (i >> 2 & 1));
            const double way = HitVolumeCell(corner, local, v);
            if (way >= 0.0 && way <= out + kNudge * 10.0 && t + way <= end)
            {
                h.hit = true;
                h.distance = static_cast<float>((t + way) * cfg.voxel);
                h.point = from + u * h.distance;
                h.normal = Normal(h.point);
                return h;
            }
        }
        t += std::max(out, 0.0) + kNudge;
    }
    return h;
}
bool VolumeField::PushOut(Vec3& centre, float radius) const
{
    const float want = std::min(radius, band * 0.9f), enough = want - cfg.voxel * 0.02f;
    Vec3 p = centre;
    for (int i = 0; i < 24; ++i)
    {
        const float d = Distance(p);
        if (d >= enough) { centre = p; return true; }
        p += Normal(p) * std::max(want - d, cfg.voxel * 0.05f);
        if (Length(p - centre) > band) break;
    }
    // Deep in the ground the field has no slope, and in a gap the slopes oppose each other: go up to the first room.
    p = centre;
    for (const float top = origin.z + dim[2] * cfg.voxel + radius; p.z < top; p.z += cfg.voxel * 0.25f)
        if (Distance(p) >= enough) { centre = p; return true; }
    return false;
}

double VolumeField::TotalMass() const
{
    double kg = 0.0;
    for (const Chunk& c : chunks) for (const VolumeSample& s : c.samples) kg += MassOf(s);
    return kg;
}
double VolumeField::Volume() const
{
    double v = 0.0;
    for (const Chunk& c : chunks) for (const VolumeSample& s : c.samples) v += Fill(s.distance * unit);
    return v * cellVolume;
}
void VolumeField::MassBySoil(double (&kg)[kSoilCount]) const
{
    for (double& v : kg) v = 0.0;
    for (const Chunk& c : chunks) for (const VolumeSample& s : c.samples) kg[s.soil] += MassOf(s);
}

std::shared_ptr<const VolumeSnapshot> VolumeField::Snapshot(int chunk) const
{
    auto s = std::make_shared<VolumeSnapshot>();
    const int n = cfg.chunkCells, side = n + 3;
    s->chunk = chunk;
    s->cells = n;
    s->base[0] = chunk % cfg.chunksX * n;
    s->base[1] = chunk / cfg.chunksX % cfg.chunksY * n;
    s->base[2] = chunk / cfg.chunksX / cfg.chunksY * n;
    s->voxel = cfg.voxel;
    s->unit = unit;
    s->origin = origin;
    s->version = chunks[chunk].version;
    s->samples.resize(size_t(side) * side * side);
    VolumeSample* out = s->samples.data();
    for (int z = -1; z < n + 2; ++z)
        for (int y = -1; y < n + 2; ++y)
        {
            const int gx = s->base[0], gy = s->base[1] + y, gz = s->base[2] + z;
            *out++ = At(gx - 1, gy, gz);
            if (gy >= 0 && gy < dim[1] && gz >= 0 && gz < dim[2])
                std::memcpy(out, &chunks[ChunkOf(gx, gy, gz)].samples[LocalOf(gx, gy, gz)], size_t(n) * sizeof(VolumeSample));
            else std::fill(out, out + n, outside);
            out += n;
            *out++ = At(gx + n, gy, gz);
            *out++ = At(gx + n + 1, gy, gz);
        }
    return s;
}

void VolumeField::Write(int x, int y, int z, const VolumeSample& s)
{
    VolumeSample& old = chunks[ChunkOf(x, y, z)].samples[LocalOf(x, y, z)];
    if (std::memcmp(&old, &s, sizeof(s)) == 0) return;
    old = s;
    old.touched = 1;
    altered[size_t(y) * dim[0] + x] = 1;
    anyAltered = true;
    chunks[ChunkOf(x, y, z)].modified = true;
    // Chunk c reads the samples from c * n - 1 to c * n + n + 1.
    int lo[3], hi[3];
    const int g[3] = {x, y, z}, count[3] = {cfg.chunksX, cfg.chunksY, cfg.chunksZ};
    for (int i = 0; i < 3; ++i)
    {
        lo[i] = std::max(0, ((g[i] - 1 + mask) >> shift) - 1);
        hi[i] = std::min(count[i] - 1, (g[i] + 1) >> shift);
    }
    for (int k = lo[2]; k <= hi[2]; ++k)
        for (int j = lo[1]; j <= hi[1]; ++j)
            for (int i = lo[0]; i <= hi[0]; ++i)
            {
                const int c = (k * cfg.chunksY + j) * cfg.chunksX + i;
                if (!isDirty[c]) { isDirty[c] = 1; dirty.push_back(c); }
            }
}

void VolumeField::TakeTouched(std::vector<int>& out)
{
    std::sort(dirty.begin(), dirty.end());
    for (int c : dirty) { isDirty[c] = 0; ++chunks[c].version; }
    out.swap(dirty);
    dirty.clear();
}
} // namespace terra