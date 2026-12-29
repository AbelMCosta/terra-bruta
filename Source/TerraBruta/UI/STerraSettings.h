// Video, game and control settings. Edits a draft; "Aplicar" writes and saves it.
#pragma once

#include "TerraWidgets.h"

class SVerticalBox;

class STerraSettings : public STerraScreen
{
public:
    SLATE_BEGIN_ARGS(STerraSettings) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraHUD* InHud);

private:
    struct FDraft
    {
        int32 Quality = 3;       // 0..4
        bool bQualityTouched = false;
        float ResScale = 1.f;    // 0.5..1
        int32 WindowMode = 1;    // EWindowMode
        int32 Resolution = 0;    // index into Resolutions
        bool bVSync = false;
        int32 FrameLimit = 2;    // index into the frame limit table
        float Fov = 90.f;
        float Sensitivity = 1.f;
        bool bInvert = false;
        float Brightness = 1.f;
        float Volume = 0.8f, MachineVolume = 1.f, SoilVolume = 1.f, WorldVolume = 1.f, MenuVolume = 1.f;
        float HudScale = 1.f;
        bool bImperial = false;
        int32 Language = 0;      // index into TerraLanguage::All()
    };

    void ReadCurrent();
    void Apply();
    void AddChoice(const TSharedRef<SVerticalBox>& List, const FText& Label, int32 Count,
        TFunction<int32()> Get, TFunction<void(int32)> Set, TFunction<FText()> Show);
    void AddSlider(const TSharedRef<SVerticalBox>& List, const FText& Label, float Min, float Max, float Step,
        float FDraft::* Field, TFunction<FText(float)> Show);

    FDraft Draft;
    TArray<FIntPoint> Resolutions;
};
