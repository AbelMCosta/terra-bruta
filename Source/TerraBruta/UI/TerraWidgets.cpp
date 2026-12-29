#include "TerraWidgets.h"

#include "TerraHUD.h"
#include "TerraTheme.h"

#include "Audio/TerraSoundscape.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TerraWidgets"

void STerraButton::Construct(const FArguments& InArgs)
{
    OnPressed = InArgs._OnPressed;

    TSharedRef<SWidget> Inner = InArgs._Content.Widget;
    if (Inner == SNullWidget::NullWidget)
    {
        Inner = SNew(STextBlock)
            .Text(InArgs._Label)
            .Font(TerraTheme::Font(InArgs._FontSize, true))
            .ColorAndOpacity(TerraTheme::Text);
    }

    ChildSlot
    [
        SNew(SBorder)
        .Padding(3.f)
        .BorderImage_Lambda([this]()
        {
            return Button.IsValid() && Button->HasKeyboardFocus() ? TerraTheme::FocusBrush() : TerraTheme::NoFocusBrush();
        })
        [
            SAssignNew(Button, SButton)
            .ButtonStyle(&TerraTheme::ButtonStyle())
            .ContentPadding(FMargin(TerraTheme::S3, TerraTheme::S2))
            .HAlign(InArgs._HAlign)
            .VAlign(VAlign_Center)
            .OnClicked_Lambda([this]()
            {
                TerraSound::PlayClick();
                OnPressed.ExecuteIfBound();
                return FReply::Handled();
            })
            [
                Inner
            ]
        ]
    ];
}

TSharedPtr<SWidget> STerraButton::FocusTarget() const
{
    return Button;
}

void STerraValueRow::Construct(const FArguments& InArgs)
{
    Label = InArgs._Label;
    Value = InArgs._Value;
    ValueText = InArgs._ValueText;
    Step = InArgs._Step;
    NumChoices = InArgs._NumChoices;
    OnSet = InArgs._OnSet;
}

int32 STerraValueRow::OnPaint(const FPaintArgs& Args, const FGeometry& Geo, const FSlateRect& Culling, FSlateWindowElementList& Out,
    int32 LayerId, const FWidgetStyle& Style, bool bParentEnabled) const
{
    FTerraPainter P(Geo, Out, LayerId);
    const FVector2f Size = Geo.GetLocalSize();
    const bool bFocus = HasKeyboardFocus();

    P.Box(FVector2f::ZeroVector, Size, FLinearColor::White, TerraTheme::CardBrush());
    if (bFocus)
    {
        P.Box(FVector2f::ZeroVector, Size, FLinearColor::White, TerraTheme::FocusBrush());
        P.Text(FVector2f(6.f, 6.f), TEXT(">"), TerraTheme::Body, TerraTheme::Accent, true);
    }
    P.Text(FVector2f(20.f, 7.f), Label.ToString(), TerraTheme::Body, TerraTheme::Text);

    const float Left = Size.X * 0.45f;
    const float Width = Size.X - Left - 12.f;
    const FString Shown = ValueText.Get(FText::GetEmpty()).ToString();
    if (NumChoices > 0)
    {
        P.Text(FVector2f(Left, 6.f), TEXT("<"), TerraTheme::Body, TerraTheme::Accent, true);
        P.Text(FVector2f(Left + Width * 0.5f, 7.f), Shown, TerraTheme::Body, TerraTheme::Text, true, 0.5f);
        P.Text(FVector2f(Left + Width, 6.f), TEXT(">"), TerraTheme::Body, TerraTheme::Accent, true, 1.f);
    }
    else
    {
        const float BarWidth = Width - 80.f;
        const float Fraction = FMath::Clamp(Value.Get(0.f), 0.f, 1.f);
        P.Bar(FVector2f(Left, Size.Y * 0.5f - 3.f), FVector2f(BarWidth, 6.f), Fraction, TerraTheme::Accent);
        P.Box(FVector2f(Left + BarWidth * Fraction - 3.f, Size.Y * 0.5f - 9.f), FVector2f(6.f, 18.f), TerraTheme::Text);
        P.Text(FVector2f(Left + Width, 7.f), Shown, TerraTheme::Body, TerraTheme::Text, false, 1.f);
    }
    return P.Layer;
}

void STerraValueRow::Nudge(int32 Direction)
{
    TerraSound::PlayClick();
    if (NumChoices > 0)
    {
        const int32 Index = FMath::RoundToInt(Value.Get(0.f));
        OnSet.ExecuteIfBound(float((Index + Direction + NumChoices) % NumChoices));
    }
    else
    {
        OnSet.ExecuteIfBound(FMath::Clamp(Value.Get(0.f) + Step * Direction, 0.f, 1.f));
    }
}

FNavigationReply STerraValueRow::OnNavigation(const FGeometry& Geo, const FNavigationEvent& Event)
{
    if (Event.GetNavigationType() == EUINavigation::Left || Event.GetNavigationType() == EUINavigation::Right)
    {
        Nudge(Event.GetNavigationType() == EUINavigation::Left ? -1 : 1);
        return FNavigationReply::Stop();
    }
    return SLeafWidget::OnNavigation(Geo, Event);
}

void STerraValueRow::FromMouse(const FGeometry& Geo, const FPointerEvent& Event)
{
    const FVector2f Pos = Geo.AbsoluteToLocal(Event.GetScreenSpacePosition());
    const FVector2f Size = Geo.GetLocalSize();
    const float Left = Size.X * 0.45f;
    const float BarWidth = Size.X - Left - 92.f;
    OnSet.ExecuteIfBound(FMath::Clamp((Pos.X - Left) / FMath::Max(1.f, BarWidth), 0.f, 1.f));
}

FReply STerraValueRow::OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton)
    {
        return FReply::Unhandled();
    }
    if (NumChoices > 0)
    {
        const FVector2f Pos = Geo.AbsoluteToLocal(Event.GetScreenSpacePosition());
        const FVector2f Size = Geo.GetLocalSize();
        const float Middle = Size.X * 0.45f + (Size.X * 0.55f - 12.f) * 0.5f;
        Nudge(Pos.X < Middle ? -1 : 1);
        return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse);
    }
    FromMouse(Geo, Event);
    return FReply::Handled().SetUserFocus(SharedThis(this), EFocusCause::Mouse).CaptureMouse(SharedThis(this));
}

FReply STerraValueRow::OnMouseMove(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (!HasMouseCapture())
    {
        return FReply::Unhandled();
    }
    FromMouse(Geo, Event);
    return FReply::Handled();
}

FReply STerraValueRow::OnMouseButtonUp(const FGeometry&, const FPointerEvent&)
{
    return HasMouseCapture() ? FReply::Handled().ReleaseMouseCapture() : FReply::Unhandled();
}

void STerraScreen::BuildFrame(ATerraHUD* InHud, const FText& InTitle, const TSharedRef<SWidget>& InBody, const FVector2D& Size)
{
    Hud = InHud;
    ChildSlot
    [
        SAssignNew(Root, SOverlay)
        + SOverlay::Slot()
        [
            SNew(SBorder)
            .BorderImage(TerraTheme::ScrimBrush())
            .HAlign(HAlign_Center)
            .VAlign(VAlign_Center)
            [
                SAssignNew(Frame, SBox)
                .WidthOverride(Size.X)
                .HeightOverride(Size.Y)
                [
                    SNew(SBorder)
                    .BorderImage(TerraTheme::PanelBrush())
                    .Padding(TerraTheme::S4)
                    [
                        SNew(SVerticalBox)
                        + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, TerraTheme::S3)
                        [
                            SNew(SHorizontalBox)
                            + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
                            [
                                TerraUi::Label(InTitle, TerraTheme::Title, TerraTheme::Accent, true)
                            ]
                            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                            [
                                TerraUi::Label(LOCTEXT("BackHint", "Esc / B: voltar"), TerraTheme::Caption, TerraTheme::Dim)
                            ]
                        ]
                        + SVerticalBox::Slot().FillHeight(1.f)
                        [
                            InBody
                        ]
                    ]
                ]
            ]
        ]
    ];
}

TSharedPtr<SWidget> STerraScreen::InitialFocus() const
{
    return FirstFocus;
}

void STerraScreen::Refocus(const TSharedPtr<SWidget>& Widget)
{
    FirstFocus = Widget;
    TerraUi::Focus(Widget);
}

FReply STerraScreen::OnKeyDown(const FGeometry& Geo, const FKeyEvent& Event)
{
    const FKey Key = Event.GetKey();
    if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
    {
        if (Modal.IsValid())
        {
            CloseConfirm();
        }
        else if (ATerraHUD* Owner = Hud.Get())
        {
            Owner->GoBack();
        }
        return FReply::Handled();
    }
    if (Hud.IsValid() && !Modal.IsValid() && Hud->CloseWithKey(Key))
    {
        return FReply::Handled();
    }
    return SCompoundWidget::OnKeyDown(Geo, Event);
}

void STerraScreen::Confirm(const FText& Message, const FSimpleDelegate& OnYes)
{
    CloseConfirm();
    if (!Root.IsValid() || !Frame.IsValid())
    {
        return;
    }
    FocusBeforeModal = FSlateApplication::Get().GetKeyboardFocusedWidget();
    // Disabled widgets cannot be focused, so navigation stays inside the dialog.
    Frame->SetEnabled(false);

    TSharedPtr<STerraButton> No;
    SAssignNew(Modal, SBorder)
    .BorderImage(TerraTheme::ScrimBrush())
    .HAlign(HAlign_Center)
    .VAlign(VAlign_Center)
    [
        SNew(SBox)
        .WidthOverride(480.f)
        [
            SNew(SBorder)
            .BorderImage(TerraTheme::CardBrush())
            .Padding(TerraTheme::S4)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, TerraTheme::S4)
                [
                    TerraUi::Label(Message, TerraTheme::Head, TerraTheme::Text, false, true)
                ]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().FillWidth(1.f).Padding(TerraTheme::S1)
                    [
                        SAssignNew(No, STerraButton)
                        .Label(LOCTEXT("No", "Cancelar"))
                        .OnPressed_Lambda([this]() { CloseConfirm(); })
                    ]
                    + SHorizontalBox::Slot().FillWidth(1.f).Padding(TerraTheme::S1)
                    [
                        SNew(STerraButton)
                        .Label(LOCTEXT("Yes", "Confirmar"))
                        .OnPressed_Lambda([this, OnYes]()
                        {
                            // Copy first: closing the dialog destroys this lambda's widget.
                            const FSimpleDelegate Action = OnYes;
                            CloseConfirm();
                            Action.ExecuteIfBound();
                        })
                    ]
                ]
            ]
        ]
    ];
    Root->AddSlot()[Modal.ToSharedRef()];
    TerraUi::Focus(No->FocusTarget());
}

void STerraScreen::CloseConfirm()
{
    if (!Modal.IsValid())
    {
        return;
    }
    Root->RemoveSlot(Modal.ToSharedRef());
    Modal.Reset();
    Frame->SetEnabled(true);
    TerraUi::Focus(FocusBeforeModal.Pin());
}

namespace TerraUi
{
TSharedRef<SWidget> Label(const FText& Text, int32 Size, const FLinearColor& Color, bool bBold, bool bWrap)
{
    return SNew(STextBlock)
        .Text(Text)
        .Font(TerraTheme::Font(Size, bBold))
        .ColorAndOpacity(Color)
        .AutoWrapText(bWrap);
}

void Focus(const TSharedPtr<SWidget>& Widget)
{
    if (Widget.IsValid())
    {
        FSlateApplication::Get().SetKeyboardFocus(Widget, EFocusCause::SetDirectly);
    }
}
}

#undef LOCTEXT_NAMESPACE
