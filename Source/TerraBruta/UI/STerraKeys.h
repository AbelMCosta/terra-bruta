// The keys of the game: pick a line, press the new key. Changes count and are saved at once.
#pragma once

#include "TerraWidgets.h"
#include "UI/TerraKeys.h"

class STerraKeys : public STerraScreen
{
public:
    SLATE_BEGIN_ARGS(STerraKeys) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraHUD* InHud);
    virtual FReply OnPreviewKeyDown(const FGeometry& Geo, const FKeyEvent& Event) override;
    virtual FReply OnPreviewMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event) override;

private:
    void Take(const FKey& Key);
    void Audit();

    ETerraKey Waiting = ETerraKey::Count; // the line that listens; Count: none
    FText Note;
    bool bWrong[int32(ETerraKey::Count)] = {}; // no key, or one that another action also uses
};