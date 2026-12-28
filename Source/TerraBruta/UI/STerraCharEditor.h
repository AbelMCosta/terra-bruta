// Character customisation with a live 3D preview.
#pragma once

#include "TerraWidgets.h"
#include "TerraTypes.h"
#include "Math/RandomStream.h"

class ATerraCharacterPreview;
class SVerticalBox;
class STerraPreviewView;

class STerraCharEditor : public STerraScreen
{
public:
    SLATE_BEGIN_ARGS(STerraCharEditor) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraHUD* InHud);
    virtual ~STerraCharEditor() override;

    // Q/E or LB/RB turn, +/- or triggers zoom, right stick does both.
    virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& Event) override;
    virtual void Tick(const FGeometry& Geo, const double CurrentTime, const float DeltaTime) override;
    virtual FReply OnAnalogValueChanged(const FGeometry& Geo, const FAnalogInputEvent& Event) override;

private:
    using FChoiceField = uint8 FTerraCharacterLook::*;
    using FFloatField = float FTerraCharacterLook::*;
    using FColorField = FLinearColor FTerraCharacterLook::*;

    void Changed();
    void Look(SIZE_T Field); // the camera goes to what the option changes
    void Watch(const TSharedRef<SWidget>& Row, SIZE_T Field);
    void Randomise();
    void SetColor(FColorField Field, const FLinearColor& Color);
    void AddChoice(const TSharedRef<SVerticalBox>& List, const FText& Label, FChoiceField Field, const TArray<FText>& Names);
    void AddAmount(const TSharedRef<SVerticalBox>& List, const FText& Label, FFloatField Field, float Min, float Max, bool bMetres);
    void AddColor(const TSharedRef<SVerticalBox>& List, const FText& Label, FColorField Field, const TArray<FLinearColor>& Swatches);

    FTerraCharacterLook Draft;
    TWeakObjectPtr<ATerraCharacterPreview> Preview;
    TSharedPtr<STerraPreviewView> View;
    FRandomStream Random;
    TArray<TPair<TWeakPtr<SWidget>, int32>> Rows; // option widgets and what they are about: 0 body, 1 head
    TWeakPtr<SWidget> FocusRow;
    TArray<TPair<FColorField, TArray<FLinearColor>>> Palettes; // for randomising
};
