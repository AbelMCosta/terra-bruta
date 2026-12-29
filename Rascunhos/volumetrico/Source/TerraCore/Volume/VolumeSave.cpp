// Saves the chunks that differ from the generated ground. A file is untrusted: everything is decoded and checked aside
// before the first sample of the world changes.
#include "VolumeField.h"

#include <cstring>

namespace terra
{
namespace
{
constexpr uint32_t kMagic = 0x4c4f5654u; // "TVOL"
constexpr uint32_t kFormat = 1;
constexpr uint32_t kGenerator = 1; // raise it whenever Generate gives another ground for the same configuration
constexpr uint16_t kRepeat = 0x8000;

struct Header
{
    uint32_t magic, format;
    uint64_t config;
    uint64_t payload, checksum; // bytes after the header, FNV-1a of them
    uint32_t chunks, reserved;
};
static_assert(sizeof(Header) == 40, "saved to disk");

struct Hash
{
    uint64_t h = 14695981039346656037ull;
    void Raw(const uint8_t* p, size_t n) { for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull; }
    template <class T> void Put(const T& v) { uint8_t b[sizeof(T)]; std::memcpy(b, &v, sizeof(T)); Raw(b, sizeof(T)); }
};

void Put16(std::vector<uint8_t>& out, uint16_t v) { out.push_back(static_cast<uint8_t>(v)); out.push_back(static_cast<uint8_t>(v >> 8)); }

// Runs of equal values and stretches of different ones.
void Encode(const std::vector<uint16_t>& in, std::vector<uint8_t>& out)
{
    const size_t n = in.size();
    const auto run = [&](size_t i) { size_t k = 1; while (i + k < n && k < 0x7fff && in[i + k] == in[i]) ++k; return k; };
    for (size_t i = 0; i < n;)
    {
        const size_t same = run(i);
        if (same >= 3) { Put16(out, static_cast<uint16_t>(kRepeat | same)); Put16(out, in[i]); i += same; continue; }
        const size_t start = i;
        while (i < n && i - start < 0x7fff && run(i) < 3) ++i;
        Put16(out, static_cast<uint16_t>(i - start));
        for (size_t k = start; k < i; ++k) Put16(out, in[k]);
    }
}

struct Reader
{
    const uint8_t* p;
    size_t left;
    bool ok = true;
    uint16_t Get16() { if (left < 2) { ok = false; return 0; } const uint16_t v = static_cast<uint16_t>(p[0] | p[1] << 8); p += 2; left -= 2; return v; }
    bool Decode(std::vector<uint16_t>& out)
    {
        for (size_t i = 0; i < out.size();)
        {
            const uint16_t head = Get16();
            const size_t n = head & 0x7fff;
            if (!ok || n == 0 || n > out.size() - i) return false;
            if (head & kRepeat) std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(i), n, Get16());
            else for (size_t k = 0; k < n; ++k) out[i + k] = Get16();
            if (!ok) return false;
            i += n;
        }
        return true;
    }
};
} // namespace

uint64_t VolumeField::ConfigHash() const
{
    Hash h;
    h.Put(kGenerator);
    h.Put(cfg.chunksX); h.Put(cfg.chunksY); h.Put(cfg.chunksZ); h.Put(cfg.chunkCells);
    h.Put(cfg.voxel); h.Put(cfg.bandCells); h.Put(cfg.surface); h.Put(cfg.floor); h.Put(cfg.relief); h.Put(cfg.reliefLength); h.Put(cfg.seed);
    for (const VolumeLayer& l : cfg.layers) { h.Put(l.soil); h.Put(l.thickness); h.Put(l.undulation); h.Put(l.moisture); h.Put(l.compaction); }
    h.Put(static_cast<uint32_t>(cfg.layers.size()));
    for (const VolumeLens& l : cfg.lenses)
    {
        h.Put(l.soil); h.Put(l.count); h.Put(l.radiusMin); h.Put(l.radiusMax); h.Put(l.flatness);
        h.Put(l.depthMin); h.Put(l.depthMax); h.Put(l.moisture); h.Put(l.compaction);
    }
    return h.h;
}

void VolumeField::Save(std::vector<uint8_t>& out) const
{
    out.assign(sizeof(Header), 0);
    Header hd{};
    std::vector<uint16_t> plane(size_t(cfg.chunkCells) * cfg.chunkCells * cfg.chunkCells);
    for (int c = 0; c < ChunkCount(); ++c)
    {
        if (!chunks[c].modified) continue;
        ++hd.chunks;
        Put16(out, static_cast<uint16_t>(c));
        Put16(out, static_cast<uint16_t>(c >> 16));
        const std::vector<VolumeSample>& s = chunks[c].samples;
        for (size_t i = 0; i < plane.size(); ++i) plane[i] = static_cast<uint16_t>(s[i].distance);
        Encode(plane, out);
        for (size_t i = 0; i < plane.size(); ++i) plane[i] = static_cast<uint16_t>(s[i].soil | s[i].moisture << 8);
        Encode(plane, out);
        for (size_t i = 0; i < plane.size(); ++i) plane[i] = static_cast<uint16_t>(s[i].compaction | s[i].touched << 8);
        Encode(plane, out);
    }
    hd.magic = kMagic;
    hd.format = kFormat;
    hd.config = ConfigHash();
    hd.payload = out.size() - sizeof(Header);
    Hash sum;
    sum.Raw(out.data() + sizeof(Header), out.size() - sizeof(Header));
    hd.checksum = sum.h;
    std::memcpy(out.data(), &hd, sizeof(hd));
}

bool VolumeField::Load(const uint8_t* data, size_t size, std::vector<int>& changed, std::string* why)
{
    const auto fail = [why](const char* text) { if (why) *why = text; return false; };
    changed.clear();
    if (!data || size < sizeof(Header)) return fail("too short");
    Header hd;
    std::memcpy(&hd, data, sizeof(hd));
    if (hd.magic != kMagic) return fail("not a volume save");
    if (hd.format != kFormat) return fail("another format version");
    if (hd.config != ConfigHash()) return fail("made with another configuration");
    if (hd.payload != size - sizeof(Header) || hd.reserved != 0) return fail("wrong length");
    Hash sum;
    sum.Raw(data + sizeof(Header), size - sizeof(Header));
    if (sum.h != hd.checksum) return fail("wrong checksum");
    if (hd.chunks > chunks.size()) return fail("too many chunks");

    Reader r{data + sizeof(Header), size - sizeof(Header)};
    const int n = cfg.chunkCells;
    const size_t cells = size_t(n) * n * n;
    std::vector<uint16_t> plane[3];
    for (auto& p : plane) p.resize(cells);
    std::vector<std::pair<int, std::vector<VolumeSample>>> fresh;
    int64_t last = -1;
    for (uint32_t k = 0; k < hd.chunks; ++k)
    {
        const uint32_t low = r.Get16(), c = low | static_cast<uint32_t>(r.Get16()) << 16;
        if (!r.ok || c >= chunks.size() || int64_t(c) <= last) return fail("bad chunk number");
        last = c;
        for (auto& p : plane) if (!r.Decode(p)) return fail("bad runs");
        std::vector<VolumeSample> s(cells);
        const int bx = static_cast<int>(c) % cfg.chunksX * n, by = static_cast<int>(c) / cfg.chunksX % cfg.chunksY * n, bz = static_cast<int>(c) / cfg.chunksX / cfg.chunksY * n;
        for (int z = 0; z < n; ++z)
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                {
                    const int i = LocalOf(x, y, z);
                    VolumeSample& v = s[i];
                    v.distance = static_cast<int16_t>(plane[0][i]);
                    v.soil = static_cast<uint8_t>(plane[1][i]);
                    v.moisture = static_cast<uint8_t>(plane[1][i] >> 8);
                    v.compaction = static_cast<uint8_t>(plane[2][i]);
                    v.touched = static_cast<uint8_t>(plane[2][i] >> 8);
                    if (v.distance == -32768 || v.soil >= kSoilCount || v.touched > 1) return fail("a sample has a value out of range");
                    // The rim must stay air, or the mesh would be open there, and the floor must stay ground.
                    const float wall = Wall(bx + x, by + y, bz + z);
                    if (wall > 0.f && v.distance < 0) return fail("ground outside the volume");
                    if (wall < 0.f && bz + z < floorCells && v.distance >= 0) return fail("a hole in the floor");
                }
        fresh.emplace_back(static_cast<int>(c), std::move(s));
    }
    if (r.left != 0) return fail("bytes left over");

    // Accepted. Chunks dug since but not in the file go back to the generated ground.
    std::vector<uint8_t> inFile(chunks.size(), 0);
    for (const auto& f : fresh) inFile[f.first] = 1;
    std::vector<uint8_t> stale(chunks.size(), 0);
    const auto replace = [&](int c, std::vector<VolumeSample>&& s, bool modified)
    {
        chunks[c].samples = std::move(s);
        chunks[c].modified = modified;
        const int cx = c % cfg.chunksX, cy = c / cfg.chunksX % cfg.chunksY, cz = c / cfg.chunksX / cfg.chunksY;
        for (int z = std::max(0, cz - 1); z <= std::min(cfg.chunksZ - 1, cz + 1); ++z)
            for (int y = std::max(0, cy - 1); y <= std::min(cfg.chunksY - 1, cy + 1); ++y)
                for (int x = std::max(0, cx - 1); x <= std::min(cfg.chunksX - 1, cx + 1); ++x) stale[(z * cfg.chunksY + y) * cfg.chunksX + x] = 1;
    };
    for (int c = 0; c < ChunkCount(); ++c)
    {
        if (!chunks[c].modified || inFile[c]) continue;
        std::vector<VolumeSample> s;
        Generate(c, s);
        replace(c, std::move(s), false);
    }
    for (auto& f : fresh) replace(f.first, std::move(f.second), true);
    std::fill(altered.begin(), altered.end(), uint8_t(1));
    anyAltered = true;
    for (int c = 0; c < ChunkCount(); ++c) if (stale[c]) { ++chunks[c].version; changed.push_back(c); }
    return true;
}
} // namespace terra