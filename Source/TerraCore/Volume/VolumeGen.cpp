// The ground before anyone digs: hills, layers and lenses. Depends on the configuration alone.
#include "VolumeField.h"

namespace terra
{
namespace
{
float Hash(int x, int y, uint32_t seed)
{
    uint32_t h = seed ^ (static_cast<uint32_t>(x) * 374761393u) ^ (static_cast<uint32_t>(y) * 668265263u);
    h = (h ^ (h >> 13)) * 1274126177u;
    h ^= h >> 16;
    return static_cast<float>(h & 0xffffffu) / 8388607.5f - 1.f;
}
float Noise(float x, float y, uint32_t seed) // -1..1, smooth
{
    const int i = static_cast<int>(std::floor(x)), j = static_cast<int>(std::floor(y));
    const float u = Smooth01(x - i), v = Smooth01(y - j);
    return Lerp(Lerp(Hash(i, j, seed), Hash(i + 1, j, seed), u), Lerp(Hash(i, j + 1, seed), Hash(i + 1, j + 1, seed), u), v);
}
float Fractal(float x, float y, uint32_t seed)
{
    return (Noise(x, y, seed) + 0.45f * Noise(x * 2.1f + 7.3f, y * 2.1f, seed + 1) + 0.2f * Noise(x * 4.3f, y * 4.3f + 3.1f, seed + 2)) / 1.65f;
}
} // namespace

float VolumeField::SurfaceHeight(float x, float y) const { return cfg.relief * Fractal(x / cfg.reliefLength, y / cfg.reliefLength, cfg.seed); }

void VolumeField::Generate(int chunk, std::vector<VolumeSample>& out) const
{
    const int n = cfg.chunkCells;
    out.resize(size_t(n) * n * n);
    const int bx = chunk % cfg.chunksX * n, by = chunk / cfg.chunksX % cfg.chunksY * n, bz = chunk / cfg.chunksX / cfg.chunksY * n;
    float natural[kSoilCount];
    for (int s = 0; s < kSoilCount; ++s) natural[s] = NaturalCompaction(static_cast<ESoil>(s));
    std::vector<float> bottom(cfg.layers.size());
    const auto byte = [](float v) { return static_cast<uint8_t>(Clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
        {
            const Vec3 p = PointOf(bx + x, by + y, 0);
            const float h = SurfaceHeight(p.x, p.y), e = cfg.voxel;
            const float gx = (SurfaceHeight(p.x + e, p.y) - SurfaceHeight(p.x - e, p.y)) / (2.f * e), gy = (SurfaceHeight(p.x, p.y + e) - SurfaceHeight(p.x, p.y - e)) / (2.f * e);
            const float upright = 1.f / std::sqrt(1.f + gx * gx + gy * gy);
            float depth = 0.f;
            for (size_t l = 0; l < cfg.layers.size(); ++l)
            {
                const VolumeLayer& k = cfg.layers[l];
                depth += std::max(0.f, k.thickness + k.undulation * Fractal(p.x / cfg.reliefLength * 1.7f, p.y / cfg.reliefLength * 1.7f, cfg.seed + 101u * static_cast<uint32_t>(l + 1)));
                bottom[l] = l + 1 == cfg.layers.size() ? 1e9f : depth;
            }
            for (int z = 0; z < n; ++z)
            {
                const Vec3 q(p.x, p.y, origin.z + (bz + z) * cfg.voxel);
                VolumeSample s;
                s.distance = Pack(std::max((q.z - h) * upright, Wall(bx + x, by + y, bz + z)));
                size_t l = 0;
                while (h - q.z > bottom[l]) ++l;
                ESoil soil = cfg.layers[l].soil;
                float wet = cfg.layers[l].moisture, dense = cfg.layers[l].compaction;
                for (const Lens& lens : lensList)
                {
                    Vec3 d = q - lens.centre;
                    d.z /= lens.flatness;
                    if (LengthSq(d) > lens.radius * lens.radius * 1.7f) continue;
                    const float r = lens.radius * (1.f + 0.28f * Noise(d.x / lens.radius * 2.f + 1.7f * d.z / lens.radius, d.y / lens.radius * 2.f, lens.seed));
                    if (LengthSq(d) < r * r) { soil = lens.kind->soil; wet = lens.kind->moisture; dense = lens.kind->compaction; }
                }
                s.soil = static_cast<uint8_t>(soil);
                s.moisture = byte(wet);
                s.compaction = byte(dense < 0.f ? natural[s.soil] : dense);
                out[LocalOf(x, y, z)] = s;
            }
        }
}
} // namespace terra