// Reusable controls (all gamepad and keyboard friendly) and the base class of every menu screen.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"

class ATerraHUD;
class SBox;
class SButton;
class SOverlay;

DECLARE_DELEGATE_OneParam(FTerraSet, float);

// Button with a thick focus frame.
class STerraButton : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(STerraButton) : _FontSize(13), _HAlign(HAlign_Center) {}
        SLATE_ATTRIBUTE(FText, Label)
        SLATE_ARGUMENT(int32, FontSize)
        SLATE_ARGUMENT(EHorizontalAlignment, HAlign)
        SLATE_EVENT(FSimpleDelegate, OnPressed)
        SLATE_DEFAULT_SLOT(FArguments, Content) // replaces the label
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);
    TSharedPtr<SWidget> FocusTarget() const;

private:
    TSharedPtr<SButton> Button;
    FSimpleDelegate OnPressed;
};

// One focusable line: label on the left and either a slider (0..1) or a "< option >" choice.
// Left/right on keyboard, D-pad or stick changes the value; up/down moves to other controls.
class STerraValueRow : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(STerraValueRow) : _Step(0.05f), _NumChoices(0) {}
        SLATE_ARGUMENT(FText, Label)
        SLATE_ATTRIBUTE(float, Value)      // slider: 0..1, choice: index
        SLATE_ATTRIBUTE(FText, ValueText)
        SLATE_ARGUMENT(float, Step)
        SLATE_ARGUMENT(int32, NumChoices)  // 0 = slider
        SLATE_EVENT(FTerraSet, OnSet)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs);

    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(440.0, 34.0); }
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Culling, FSlateWindowElementList& Out,
        int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const override;
    virtual FNavigationReply OnNavigation(const FGeometry& Geo, const FNavigationEvent& Event) override;
    virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply OnMouseMove(const FGeometry& Geo, const FPointerEvent& Event) override;
    virtual FReply OnMouseButtonUp(const FGeometry& Geo, const FPointerEvent& Event) override;

private:
    void Nudge(int32 Direction);
    void FromMouse(const FGeometry& Geo, const FPointerEvent& Event);

    FText Label;
    TAttribute<float> Value;
    TAttribute<FText> ValueText;
    float Step = 0.05f;
    int32 NumChoices = 0;
    FTerraSet OnSet;
};

// Menu screen: title bar, body, back handling and a modal confirmation.
class STerraScreen : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(STerraScreen) {}
    SLATE_END_ARGS()

    // Widget that receives focus when the screen is shown.
    virtual TSharedPtr<SWidget> InitialFocus() const;

    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FReply OnKeyDown(const FGeometry& Geo, const FKeyEvent& Event) override;
    virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override { return FReply::Handled(); }

    void Confirm(const FText& Message, const FSimpleDelegate& OnYes);

protected:
    void BuildFrame(ATerraHUD* InHud, const FText& InTitle, const TSharedRef<SWidget>& InBody, const FVector2D& Size);
    // Focus again after the content has been rebuilt.
    void Refocus(const TSharedPtr<SWidget>& Widget);
    void CloseConfirm();

    TWeakObjectPtr<ATerraHUD> Hud;
    TSharedPtr<SWidget> FirstFocus;

private:
    TSharedPtr<SOverlay> Root;
    TSharedPtr<SWidget> Frame;
    TSharedPtr<SWidget> Modal;
    TWeakPtr<SWidget> FocusBeforeModal;
};

namespace TerraUi
{
TSharedRef<SWidget> Label(const FText& Text, int32 Size, const FLinearColor& Color, bool bBold = false, bool bWrap = false);
void Focus(const TSharedPtr<SWidget>& Widget);
}
