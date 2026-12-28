// Saving of the machines: plain numbers behind a version, and a reader that never trusts them.
#pragma once

#include "Process/Process.h"

#include <cstring>

namespace terra
{
struct ByteWriter
{
    std::vector<uint8_t>& out;
    template <class T> void Put(const T& v) { const size_t at = out.size(); out.resize(at + sizeof(T)); std::memcpy(out.data() + at, &v, sizeof(T)); }
    void Put(const Batch& b) { for (double m : b.mass) Put(m); Put(b.freeGold); Put(b.lockedGold); Put(b.moisture); }
    void Put(const Concentrate& c) { Put(c.sand); Put(c.gold); }
};
struct ByteReader
{
    const uint8_t* data;
    size_t size, at = 0;
    bool good = true;
    template <class T> void Raw(T& v) { if (!good || size - at < sizeof(T)) { good = false; return; } std::memcpy(&v, data + at, sizeof(T)); at += sizeof(T); }
    // A number within limits; false for NaN.
    template <class T> void Get(T& v, double lo, double hi) { T x{}; Raw(x); if (good && double(x) >= lo && double(x) <= hi) v = x; else good = false; }
    void Get(Batch& b) { for (double& m : b.mass) Get(m, 0.0, 1e7); Get(b.freeGold, 0.0, 1e8); Get(b.lockedGold, 0.0, 1e8); Get(b.moisture, 0.0, 1.0); }
    void Get(Concentrate& c) { Get(c.sand, 0.0, 1e6); Get(c.gold, 0.0, 1e8); }
    void Get(bool& b) { uint8_t v = 0; Get(v, 0, 1); b = v != 0; }
};
constexpr uint8_t kProcessSave = 1; // goes up when the layout changes
} // namespace terra