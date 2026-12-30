// Steering wheel and joysticks: pick a line, then move the axis or press the button. Changes count and are saved at once.
#pragma once

#include "Input/TerraWheel.h"
#include "TerraWidgets.h"

class STerraDevices : public STerraScreen
{
public:
    SLATE_BEGIN_ARGS(STerraDevices) {}
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs, ATerraHUD* InHud);
    virtual void Tick(const FGeometry& Geo, const double Now, const float Dt) override;
    virtual FReply OnPreviewKeyDown(const FGeometry& Geo, const FKeyEvent& Event) override;
    virtual FReply OnPreviewMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event) override;

private:
    struct FStart { FString Id; float Axis[TerraDevices::Axes]; bool bLive[TerraDevices::Axes]; bool bDown[TerraDevices::Buttons]; };
    void AddRow(const TSharedRef<class SVerticalBox>& List, int32 Line, const FText& Name);
    void Wait(int32 Line);

    // The lines: the axes, then the buttons.
    static constexpr int32 AxisLines = int32(ETerraAxis::Count);
    int32 Waiting = INDEX_NONE;
    TArray<FStart> Start;   // how everything stood when the line began to listen
    FText Note;
};