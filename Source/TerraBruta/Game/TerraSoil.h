// Small helpers for SoilLoad shared by the gameplay files.
#pragma once

#include "CoreMinimal.h"
#include "ITerrain.h"

namespace TerraSoil
{
// Index the stone and grain materials draw: they know no fragmented rock, whose pieces look like the rock they come from.
inline float Look(uint8 Soil) { return float(Soil == uint8(terra::ESoil::Rubble) ? uint8(terra::ESoil::Bedrock) : Soil); }

// Dry mass of one material in a load (kg): loose volume back to bank volume times bank density.
inline double DryMass(const terra::SoilLoad& L, int32 S)
{
    const terra::SoilProps P = terra::GetSoilProps(static_cast<terra::ESoil>(S), 0.f);
    return double(L.volume[S]) / FMath::Max(P.swell, 1.f) * P.density;
}

inline double DryMass(const terra::SoilLoad& L)
{
    double M = 0.0;
    for (int32 S = 0; S < terra::kSoilCount; ++S) { M += DryMass(L, S); }
    return M;
}

inline void Merge(terra::SoilLoad& Dst, const terra::SoilLoad& Src)
{
    const float A = Dst.Total(), B = Src.Total();
    if (A + B > 0.f) { Dst.moisture = (Dst.moisture * A + Src.moisture * B) / (A + B); }
    for (int32 S = 0; S < terra::kSoilCount; ++S) { Dst.volume[S] += Src.volume[S]; }
}

// Removes up to MaxM3 from Src, keeping the mix.
inline terra::SoilLoad Split(terra::SoilLoad& Src, float MaxM3)
{
    terra::SoilLoad Out;
    const float Total = Src.Total();
    if (Total <= 0.f) { return Out; }
    const float K = FMath::Min(1.f, MaxM3 / Total);
    Out.moisture = Src.moisture;
    for (int32 S = 0; S < terra::kSoilCount; ++S)
    {
        Out.volume[S] = Src.volume[S] * K;
        Src.volume[S] -= Out.volume[S];
    }
    return Out;
}

inline void Serialize(FArchive& Ar, terra::SoilLoad& L)
{
    for (float& V : L.volume) { Ar << V; }
    Ar << L.moisture;
}
} // namespace TerraSoil
