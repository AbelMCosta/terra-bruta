#include "TerrainImpl.h"

namespace terra
{
SoilTable::SoilTable()
{
    const SoilModel& model = GetSoilModel();
    for (int s = 0; s < kSoilCount; ++s)
    {
        const SoilMaterial& r = model.material[s];
        density[s] = r.density;
        swell[s] = r.swell;
        shrink[s] = r.shrink;
        perm[s] = r.permeability;
        hard[s] = r.hardness >= model.globals.rockHardness;
        granular[s] = r.granular;
        for (int m = 0; m <= kLevels; ++m)
        {
            const SoilProps p = GetSoilProps(static_cast<ESoil>(s), float(m) / kLevels);
            SoilFast& f = fast[s][m];
            f.tanRepose = std::tan(p.reposeAngle);
            f.tanPhi = std::tan(p.frictionAngle);
            f.cohesion = p.cohesion;
            f.kc = p.bekkerKc;
            f.kphi = p.bekkerKphi;
            f.invN = 1.f / p.bekkerN;
        }
    }
}
namespace
{
SoilTable& Table()
{
    static SoilTable t;
    return t;
}
} // namespace
const SoilTable& Soils() { return Table(); }
// The model cannot change while a terrain exists, so the first terrain after a change is the moment to follow it.
void RefreshSoils()
{
    static int seen = 0; // version 0: the defaults
    if (seen != SoilModelVersion()) { seen = SoilModelVersion(); Table() = SoilTable(); }
}
} // namespace terra