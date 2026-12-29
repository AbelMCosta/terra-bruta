// Running water takes soil along and lays it down where it slows. The bed gives way where the shear stress of the flow
// is above what the soil holds; what is in the water moves with the same fluxes as the water, so soil is neither made
// nor lost. Undercut and steepened banks fall by TerrainCollapse.cpp.
//
// Only ground that something has disturbed (Grid::touched) erodes: the brooks of the generated map lie in the bed that
// they have made for themselves and do not dig on.
#include "TerrainImpl.h"

namespace terra
{
namespace
{
constexpr float kGrainRoughness = 0.025f; // Manning: the share of the friction that pulls at the grains, not at bed forms
constexpr float kAllRoughness = (0.035f / 0.025f) * (0.035f / 0.025f); // whole friction of the bed, as TerrainWater has it, over that share
constexpr float kFlowing = 0.02f;      // m, thinner sheets wet the ground but carry nothing
constexpr float kFullStream = 0.06f;   // m, from here on the stream has its full grip
constexpr float kThickest = 500.f;     // kg/m3: thicker is a mud flow, which the water can load no further
constexpr float kFastest = 0.06f;      // m/s of bed; at 0.02 a breach in sand silted up as fast as it was dug
constexpr float kPortion = 0.001f;    // m; less is taken or laid down now and then in whole portions
constexpr float kClear = 0.005f;       // kg/m3 that nobody sees: comes to rest at once
constexpr float kTurf = 100.f;         // Pa that a closed turf holds until its roots are torn out
constexpr int kFirm = 8;               // steps of compaction in the table

// Median grain in the water, m. Clay and earth travel as flocs and crumbs.
constexpr float kGrain[kSoilCount] = {2e-4f, 3.5e-4f, 2e-5f, 8e-3f, 3e-5f, 0.3f, 1e-2f, 2e-2f, 2e-2f, 2e-2f, 4e-2f};
constexpr float kSettle[kSoilCount] = {4e-3f, 0.045f, 1e-3f, 0.5f, 1.5e-3f, 2.f, 0.4f, 1.f, 1.f, 1.f, 0.9f}; // m/s, still water

struct Bed { float critical, rate; }; // Pa; m/s of soil per Pa above it
struct BedTable
{
    Bed bed[kSoilCount][kFirm + 1];
    BedTable()
    {
        for (int s = 0; s < kSoilCount; ++s)
            for (int k = 0; k <= kFirm; ++k)
            {
                const float comp = float(k) / kFirm;
                // Loose grains: Shields. Binder: about two thousandths of the cohesion that is left under water, less when
                // the soil lies loose (Kamphuis and Hall 1983, order of magnitude).
                const float grains = 0.045f * (2650.f - 1000.f) * kGravity * kGrain[s];
                const float binder = 0.002f * EvaluateSoil(static_cast<ESoil>(s), 1.f, comp).cohesion * (0.3f + 1.4f * comp);
                Bed& b = bed[s][k];
                b.critical = grains + binder;
                // Weak soil also goes faster: k = 1.6e-6 tau^-0.826 m3/Ns for firm natural banks (Simon et al. 2010), and up
                // to about 15 times that for fill that was never rolled (dam breach tests, Hanson et al. 2005). A breach
                // takes hours; it runs on the clock of the weather, like soaking and drying.
                b.rate = kHydroSpeed * 2.4e-5f * std::exp(-3.f * comp) * std::pow(std::max(b.critical, 0.2f), -0.826f);
            }
    }
};
int FirmLevel(float comp) { return static_cast<int>(Clamp(comp, 0.f, 1.f) * kFirm + 0.5f); }
} // namespace

float* Terrain::SiltOf(int soil)
{
    if (!silt[soil]) silt[soil].reset(static_cast<float*>(std::calloc(g.h.size(), sizeof(float))));
    return silt[soil].get();
}

double Terrain::SiltMass() const
{
    double sum = 0.0;
    for (int b = 0; b < bx * by; ++b)
        for (int s = 0; s < kSoilCount; ++s)
        {
            if (!(siltIn[b] >> s & 1)) continue;
            const int X0 = (b % bx) * kBlock, Y0 = (b / bx) * kBlock;
            for (int y = Y0; y < std::min(Y0 + kBlock, g.ny); ++y)
                for (int x = X0; x < std::min(X0 + kBlock, g.nx); ++x) sum += silt[s][size_t(y) * g.nx + x];
        }
    return sum * g.cell * g.cell;
}

// Soil moves with the water that leaves each cell, before the water itself is moved.
void Terrain::CarrySilt(float dt)
{
    carryList.clear();
    for (int b : processList)
    {
        const int cx = b % bx, cy = b / bx;
        uint16_t in = siltIn[b];
        if (cx > 0) in |= siltIn[b - 1];
        if (cx < bx - 1) in |= siltIn[b + 1];
        if (cy > 0) in |= siltIn[b - bx];
        if (cy < by - 1) in |= siltIn[b + bx];
        for (int s = 0; s < kSoilCount; ++s) if (in >> s & 1) carryList.push_back(b * kSoilCount + s);
    }
    if (carryList.empty()) return;
    constexpr size_t kCells = size_t(kBlock) * kBlock;
    if (carried.size() < carryList.size() * kCells) carried.resize(carryList.size() * kCells);
    for (int n : carryList) SiltOf(n % kSoilCount);
    const int nx = g.nx, count = static_cast<int>(carryList.size());
    const float r = dt / g.cell;
    pool.For(count, 4, [&](int n)
    {
        const int b = carryList[n] / kSoilCount;
        const float* m = silt[carryList[n] % kSoilCount].get();
        float* out = &carried[size_t(n) * kCells];
        const int X0 = (b % bx) * kBlock, Y0 = (b / bx) * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
        const Block& bl = blocks[b];
        // Share of the water of cell a that goes through a face, times the soil in it.
        const auto part = [&](int a, float q) { return g.water[a] > 1e-7f ? m[a] * std::min(1.f, r * q * limit[a] / g.water[a]) : 0.f; };
        for (int y = Y0; y < Y1; ++y)
        {
            const int i0 = y * nx;
            for (int x = X0 + bl.runLo[y - Y0]; x < X0 + bl.runHi[y - Y0]; ++x)
            {
                const int i = i0 + x;
                float& to = out[size_t(y - Y0) * kBlock + (x - X0)];
                if (m[i] + (x > 0 ? m[i - 1] : 0.f) + (x < nx - 1 ? m[i + 1] : 0.f) + (y > 0 ? m[i - nx] : 0.f) + (y < g.ny - 1 ? m[i + nx] : 0.f) <= 0.f) { to = 0.f; continue; }
                const float right = qx[i], left = x > 0 ? qx[i - 1] : 0.f, down = qy[size_t(i) + nx], up = qy[i];
                float v = m[i];
                if (right > 0.f) v -= part(i, right); else if (right < 0.f) v += part(i + 1, -right);
                if (left < 0.f) v -= part(i, -left); else if (left > 0.f) v += part(i - 1, left);
                if (down > 0.f) v -= part(i, down); else if (down < 0.f) v += part(i + nx, -down);
                if (up < 0.f) v -= part(i, -up); else if (up > 0.f) v += part(i - nx, up);
                to = std::max(v, 0.f);
            }
        }
    });
    for (int n = 0; n < count; ++n)
    {
        const int b = carryList[n] / kSoilCount, s = carryList[n] % kSoilCount;
        const int X0 = (b % bx) * kBlock, Y0 = (b / bx) * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
        const Block& bl = blocks[b];
        float most = 0.f;
        for (int y = Y0; y < Y1; ++y)
        {
            const float* from = &carried[size_t(n) * kCells + size_t(y - Y0) * kBlock];
            float* to = &silt[s][size_t(y) * nx + X0];
            for (int x = bl.runLo[y - Y0]; x < bl.runHi[y - Y0]; ++x) { to[x] = from[x]; most = std::max(most, from[x]); }
        }
        if (most > 0.f) siltIn[b] |= uint16_t(1u << s);
    }
}

// Takes `amount` m of bank soil off a column. Unlike a tool the stream leaves the ground below as firm as it was.
float Terrain::Scour(int i, float amount, Mix& out)
{
    const SoilTable& t = Soils();
    Column& c = g.col[i];
    float rem = amount;
    const auto lift = [&](int soil, float eq) { out.Add(soil, eq); rem -= eq; };
    if (const float loose = LooseSum(c); loose > 0.f)
    {
        const float share = std::min(1.f, rem / loose);
        for (int k = 0; k < kLooseSoils; ++k)
        {
            if (c.loose[k] <= 0.f) continue;
            const float eq = share >= 0.9999f ? c.loose[k] : c.loose[k] * share;
            lift(c.looseSoil[k], eq);
            c.loose[k] -= eq;
            if (c.loose[k] <= 0.f) { c.loose[k] = 0.f; c.looseSoil[k] = kNoSoil; }
        }
        if (LooseSum(c) <= 0.f && BankTop(c) > c.rock) g.comp[i] = std::max(g.comp[i], 0.5f); // undisturbed ground is bare again
    }
    for (int k = 0; k < kBankLayers && rem > 1e-7f; ++k)
    {
        if (c.bank[k] <= 0.f) continue;
        if (t.hard[c.bankSoil[k]]) break;
        const float eq = std::min(rem, c.bank[k]);
        lift(c.bankSoil[k], eq);
        c.bank[k] -= eq;
        g.comp[i] += (0.5f - g.comp[i]) * std::min(1.f, eq / 0.4f); // rollers and wheels firm the top 40 cm only
    }
    if (g.grass[i]) WearGrass(i, 8.f * amount);
    Refresh(i);
    return amount - rem;
}

// What hangs over an undercut foot comes down into the stream: binder lets go in slabs, grains trickle.
void Terrain::Undercut(int j, int i, float amount)
{
    const int soil = SurfaceSoil(g.col[j]);
    const bool grainy = Soils().granular[soil];
    const float portion = grainy ? 0.01f : 0.15f;
    if (amount < portion) { if (Random() * portion >= amount) return; amount = portion; }
    const float area = g.cell * g.cell, moist = g.moisture[j];
    const float jx = float(j % g.nx), jy = float(j / g.nx), ix = float(i % g.nx), iy = float(i / g.nx);
    const Vec3 at(g.origin.x + Lerp(jx, ix, 0.6f) * g.cell, g.origin.y + Lerp(jy, iy, 0.6f) * g.cell, g.h[j]), out((ix - jx) * 0.6f, (iy - jy) * 0.6f, 0.f);
    Mix m;
    const float fell = Scour(j, amount, m);
    if (fell <= 0.f) return;
    for (float& v : m.eq) v *= area;
    if (!grainy)
    {
        Report(SoilEvent::Slide, at, out, 0.5f * g.cell, fell * area, soil, moist);
        Shed(m, 0.5f, nullptr, at, out, 0.4f * g.cell, moist);
    }
    for (float& v : m.eq) v /= area;
    AddLoose(i, m, moist);
    Refresh(i);
}

// Bed and water exchange soil, in all awake blocks.
void Terrain::ErodeAndSettle(float step)
{
    static const BedTable beds;
    const SoilTable& t = Soils();
    const int nx = g.nx;
    for (int b : processList)
    {
        Block& bl = blocks[b];
        // Ten times a second, each block in a frame of its own.
        bl.erodeDebt += step;
        if (bl.erodeDebt < 0.1f && (waterTick + unsigned(b)) % 12 != 0) continue;
        const float dt = std::min(bl.erodeDebt, 0.25f);
        bl.erodeDebt = 0.f;
        if (!siltIn[b] && !(bl.anyWet && bl.soft)) continue;
        const int X0 = (b % bx) * kBlock, X1 = std::min(X0 + kBlock, nx), Y0 = (b / bx) * kBlock, Y1 = std::min(Y0 + kBlock, g.ny);
        uint16_t left = 0;
        for (int y = Y0; y < Y1; ++y)
            for (int x = X0; x < X1; ++x)
            {
                const int i = y * nx + x;
                const float w = g.water[i];
                float load = 0.f; // kg/m2 in the water
                const uint16_t in = siltIn[b];
                if (in) for (int s = 0; s < kSoilCount; ++s) if (in >> s & 1) load += silt[s][i];
                if (w <= 0.f && load <= 0.f) continue;
                if (load > 0.f)
                {
                    const bool rest = w <= 0.002f || load < kClear * w;
                    float laid = 0.f;
                    for (int s = 0; s < kSoilCount; ++s)
                    {
                        if (!(in >> s & 1) || silt[s][i] <= 0.f) continue;
                        float& m = silt[s][i];
                        const float eq = m / t.density[s];
                        float down = rest ? eq : eq * (1.f - std::exp(-kSettle[s] * dt / std::max(w, 0.01f)));
                        if (!rest && down < kPortion) down = Random() * kPortion < down ? std::min(eq, kPortion) : 0.f;
                        if (down > 0.f)
                        {
                            AddLooseOne(i, s, down, g.moisture[i]);
                            m = down >= eq ? 0.f : m - down * t.density[s];
                            laid += down;
                        }
                        if (m > 0.f) left |= uint16_t(1u << s);
                    }
                    if (laid > 1e-4f) Refresh(i);
                    else if (laid > 0.f) { g.h[i] = ColumnHeight(g.col[i], g.comp[i]); g.touched[i] = 1; }
                }
                if (w <= kFlowing || !g.touched[i]) continue;
                const float qxm = 0.5f * (qx[i] + (x > 0 ? qx[i - 1] : 0.f)), qym = 0.5f * (qy[size_t(i) + nx] + qy[i]);
                const float q2 = qxm * qxm + qym * qym;
                if (q2 < 1e-6f) continue;
                // Manning: tau = rho g n^2 v^2 / d^(1/3).
                const float stress = 1000.f * kGravity * kGrainRoughness * kGrainRoughness * q2 / (w * w * std::cbrt(w)) * Smooth01((w - kFlowing) / (kFullStream - kFlowing));
                const float room = Clamp(1.f - load / (kThickest * w), 0.f, 1.f);
                if (stress < 0.1f || room <= 0.f) continue;
                const auto pull = [&](int j, float share)
                {
                    const Bed& q = beds.bed[SurfaceSoil(g.col[j])][FirmLevel(g.comp[j])];
                    const int s = SurfaceSoil(g.col[j]);
                    const float over = stress * share - q.critical - kTurf * float(g.grass[j]) / 255.f;
                    if (over <= 0.f || t.hard[s]) return 0.f;
                    float speed = q.rate * over;
                    if (t.granular[s])
                    {
                        // Loose grains do not have to be torn off: the stream takes what it can carry (Engelund and Hansen
                        // 1967), and fills up with it over the way that a grain needs to sink. In real time.
                        const float scale = 1650.f * kGravity * kGrain[s], total = stress * kAllRoughness, theta = total * share / scale; // with bed forms
                        const float carry = 0.05f * 1000.f * q2 / (w * w * total) * theta * theta * std::sqrt(theta) * std::sqrt(1.65f * kGravity * kGrain[s]) * kGrain[s];
                        speed = carry * kSettle[s] / std::sqrt(q2);
                    }
                    return std::min(kFastest, speed) * room * dt;
                };
                const auto take = [&](int j, float amount)
                {
                    if (amount <= 0.f) return;
                    if (amount < kPortion) { if (Random() * kPortion >= amount) return; amount = kPortion; }
                    Mix m;
                    Scour(j, amount, m);
                    for (int s = 0; s < kSoilCount; ++s)
                        if (m.eq[s] > 0.f) { SiltOf(s)[i] += m.eq[s] * t.density[s]; siltIn[b] |= uint16_t(1u << s); }
                    left |= siltIn[b];
                };
                take(i, pull(i, 1.f));
                // The banks: three quarters of the stress on the bed, over the height that the water touches.
                const float top = g.h[i];
                const auto bank = [&](int j) { 
                    const float high = g.h[j] - top;
                    if (high < 0.05f || g.water[j] >= 0.01f) return;
                    const float back = pull(j, 0.75f) / g.cell; // share of the cell by which the foot goes back
                    if (back <= 0.f) return;
                    take(j, back * std::min(w, high));
                    if (high > w) Undercut(j, i, back * (high - w));
                };
                if (x > 0) bank(i - 1);
                if (x < nx - 1) bank(i + 1);
                if (y > 0) bank(i - nx);
                if (y < g.ny - 1) bank(i + nx);
            }
        const uint16_t had = siltIn[b];
        siltIn[b] = left;
        if (had || left) MarkDirty(X0 + kBlock / 2, Y0 + kBlock / 2, true); // the colour of the water
    }
}
} // namespace terra