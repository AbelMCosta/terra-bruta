// Language, title, pause, save and load pages.
#pragma once

#include "TerraWidgets.h"

enum class ETerraMenuPage : uint8 { Language, Title, Pause, Save, Load };

// Defined in TerraHUD.cpp.
void TerraSkipTitleOnce();

class STerraMenu : public STerraScreen
{
public:
    SLATE_BEGIN_ARGS(STerraMenu) : _Page(ETerraMenuPage::Pause) {}
        SLATE_ARGUMENT(ETerraMenuPage, Page)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraHUD* InHud);
    virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& Event) override;

private:
    ETerraMenuPage Page = ETerraMenuPage::Pause;
};
