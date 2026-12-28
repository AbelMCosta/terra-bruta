#pragma once

#include "CoreMinimal.h"
#include "ITerrain.h"
#include "TerraTypes.h"

// Names, texts and prices, read once from Data/game.json and then from each Mods/<name>/game.json in
// alphabetical order; a mod only states what it changes. Format: docs/MODS.md.
struct FTerraGameData
{
    TArray<FTerraShopItem> Shop;
    double PricePerTonne[terra::kSoilCount] = {}; // EUR, indexed by terra::ESoil

    const FTerraShopItem* Find(ETerraVehicle Vehicle) const;
    static const FTerraGameData& Get();
};
