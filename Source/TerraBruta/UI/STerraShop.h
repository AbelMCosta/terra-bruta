// Shop (machine and equipment cards) and mission list.
#pragma once

#include "TerraWidgets.h"

class SScrollBox;

class STerraShop : public STerraScreen
{
public:
    SLATE_BEGIN_ARGS(STerraShop) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraHUD* InHud);

private:
    void Purchase(FName Id, bool bIsVehicle);
    // Empty when the item can be bought.
    FText Blocker(int32 Price, bool bIsVehicle) const;
};

class STerraMissions : public STerraScreen
{
public:
    SLATE_BEGIN_ARGS(STerraMissions) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraHUD* InHud);
    // Rebuilds the list only when a mission changed state.
    void Refresh();

private:
    void Rebuild();
    uint32 StateSignature() const;

    TSharedPtr<SScrollBox> List;
    uint32 Signature = 0;
};
