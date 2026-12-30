#include "STerraDevices.h"

#include "TerraHUD.h"
#include "TerraTheme.h"
#include "TerraUiSettings.h"

#include "Brushes/SlateColorBrush.h"
#include "Brushes/SlateNoResource.h"
#include "Styling/SlateTypes.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TerraWheelPage"

void STerraDevices::AddRow(const TSharedRef<SVerticalBox>& List, int32 Line, const FText& Name)
{
    TSharedPtr<STerraButton> Row;
    const TSharedRef<SHorizontalBox> Parts = SNew(SHorizontalBox)
        + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ TerraUi::Label(Name, TerraTheme::Body, TerraTheme::Text) ];
    if (Line < AxisLines)
    {
        static const FProgressBarStyle Bar = FProgressBarStyle().SetBackgroundImage(FSlateColorBrush(FLinearColor(0.f, 0.f, 0.f, 0.6f))).SetFillImage(FSlateColorBrush(FLinearColor::White)).SetMarqueeImage(FSlateNoResource());
        // How far it is moved right now: shows at once whether a pedal works the wrong way round.
        Parts->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, TerraTheme::S3, 0.f)
        [
            SNew(SBox).WidthOverride(120.f).HeightOverride(8.f)
            [
                SNew(SProgressBar).Style(&Bar).FillColorAndOpacity(TerraTheme::Accent)
                .Visibility_Lambda([Line]() { return TerraWheel::Get(ETerraAxis(Line)).IsSet() ? EVisibility::HitTestInvisible : EVisibility::Hidden; })
                .Percent_Lambda([Line]()
                {
                    const ETerraAxis A = ETerraAxis(Line);
                    const float V = TerraWheel::Value(A);
                    return TOptional<float>(A == ETerraAxis::Gas || A == ETerraAxis::Brake ? V : 0.5f + 0.5f * V);
                })
            ]
        ];
    }
    Parts->AddSlot().AutoWidth().VAlign(VAlign_Center)
    [
        SNew(SBox).WidthOverride(330.f)
        [
            SNew(STextBlock).Font(TerraTheme::Font(TerraTheme::Body, true)).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
            .Text_Lambda([this, Line]()
            {
                if (Waiting == Line) { return Line < AxisLines ? TerraWheel::Ask(ETerraAxis(Line)) : LOCTEXT("Press", "prime o botão..."); }
                return Line < AxisLines ? TerraWheel::Where(TerraWheel::Get(ETerraAxis(Line))) : TerraWheel::Where(TerraWheel::GetButton(Line - AxisLines));
            })
            .ColorAndOpacity_Lambda([this, Line]()
            {
                const bool bSet = Line < AxisLines ? TerraWheel::Get(ETerraAxis(Line)).IsSet() : TerraWheel::GetButton(Line - AxisLines).IsSet();
                return FSlateColor(Waiting == Line ? TerraTheme::Accent : bSet ? TerraTheme::Text : TerraTheme::Dim);
            })
        ]
    ];
    List->AddSlot().AutoHeight()
    [
        SAssignNew(Row, STerraButton).HAlign(HAlign_Fill).OnPressed_Lambda([this, Line]() { Wait(Line); })[ Parts ]
    ];
    if (!FirstFocus.IsValid()) { FirstFocus = Row->FocusTarget(); }
}

void STerraDevices::Construct(const FArguments& InArgs, ATerraHUD* InHud)
{
    const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
    const auto Section = [&List](const FText& Name)
    {
        List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S3, 0.f, TerraTheme::S1)[ TerraUi::Label(Name, TerraTheme::Head, TerraTheme::Accent, true) ];
    };
    const auto Slider = [&List](const FText& Name, float UTerraUiSettings::* Field, float Min, float Max)
    {
        List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S1)
        [
            SNew(STerraValueRow).Label(Name).Step(0.05f)
            .Value_Lambda([=]() { return (UTerraUiSettings::Get().*Field - Min) / (Max - Min); })
            .ValueText_Lambda([=]() { return FText::Format(LOCTEXT("Pct", "{0}%"), FMath::RoundToInt((UTerraUiSettings::Get().*Field - Min) / (Max - Min) * 100.f)); })
            .OnSet_Lambda([=](float V)
            {
                UTerraUiSettings* Prefs = GetMutableDefault<UTerraUiSettings>();
                Prefs->*Field = Min + FMath::RoundToInt(FMath::Clamp(V, 0.f, 1.f) * 20.f) * 0.05f * (Max - Min);
                Prefs->SaveConfig();
            })
        ];
    };

    Section(LOCTEXT("Drive", "Conduzir"));
    for (int32 I = 0; I <= int32(ETerraAxis::Brake); ++I) { AddRow(List, I, TerraWheel::Name(ETerraAxis(I))); }
    for (const int32 B : { TerraWheel::ReverseHeld, TerraWheel::ReverseSwitch, int32(ETerraKey::Hand) }) { AddRow(List, AxisLines + B, TerraWheel::ButtonName(B)); }
    Slider(LOCTEXT("Force", "Força no volante"), &UTerraUiSettings::WheelForce, 0.f, 1.f);
    Slider(LOCTEXT("Curve", "Suavidade da direção ao centro"), &UTerraUiSettings::WheelCurve, 1.f, 3.f);

    Section(LOCTEXT("Levers", "Alavancas"));
    for (int32 I = int32(ETerraAxis::LeverA); I < AxisLines; ++I) { AddRow(List, I, TerraWheel::Name(ETerraAxis(I))); }

    Section(LOCTEXT("Buttons", "Botões"));
    for (const ETerraKey K : { ETerraKey::Use, ETerraKey::View, ETerraKey::Tool, ETerraKey::Lights, ETerraKey::Grade, ETerraKey::TrimUp, ETerraKey::TrimDown, ETerraKey::TrimMore, ETerraKey::TrimLess,
        ETerraKey::ToolUp, ETerraKey::ToolDown, ETerraKey::ToolLeft, ETerraKey::ToolRight, ETerraKey::ToolQ, ETerraKey::ToolE, ETerraKey::ToolZ, ETerraKey::ToolC,
        ETerraKey::Tow, ETerraKey::Refuel, ETerraKey::Pause, ETerraKey::Map, ETerraKey::Missions, ETerraKey::Shop })
    {
        AddRow(List, AxisLines + int32(K), TerraWheel::ButtonName(int32(K)));
    }

    const TSharedRef<SWidget> Body = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(STextBlock).Font(TerraTheme::Font(TerraTheme::Body, false)).AutoWrapText(true)
            .Text_Lambda([this]()
            {
                if (!Note.IsEmpty()) { return Note; }
                TArray<FText> Names;
                for (const TerraDevices::FDevice& D : TerraDevices::All()) { Names.Add(FText::AsCultureInvariant(D.Name)); }
                return Names.Num() == 0 ? LOCTEXT("Nothing", "Nenhum volante ou joystick ligado. Liga-o ao computador: aparece aqui em poucos segundos.")
                    : FText::Format(LOCTEXT("Help", "Ligado: {0}. Escolhe uma linha e move o eixo ou prime o botão. Del limpa a linha, Esc desiste."), FText::Join(FText::FromString(TEXT(", ")), Names));
            })
            .ColorAndOpacity_Lambda([this]() { return FSlateColor(Note.IsEmpty() ? TerraTheme::Dim : TerraTheme::Accent); })
        ]
        + SVerticalBox::Slot().FillHeight(1.f)
        [
            SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll) + SScrollBox::Slot()[List]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, TerraTheme::S3, 0.f, 0.f)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)
            [
                SNew(STerraButton).Label(LOCTEXT("Back", "Voltar")).OnPressed_Lambda([this]() { if (ATerraHUD* Owner = Hud.Get()) { Owner->GoBack(); } })
            ]
            + SHorizontalBox::Slot().FillWidth(1.f)
            [
                SNew(STerraButton).Label(LOCTEXT("Reset", "Repor os comandos de origem"))
                .OnPressed_Lambda([this]()
                {
                    Waiting = INDEX_NONE;
                    Confirm(LOCTEXT("ConfirmReset", "Repor todos os comandos do volante e dos joysticks?"), FSimpleDelegate::CreateLambda([this]()
                    {
                        TerraWheel::Reset();
                        Note = LOCTEXT("ResetDone", "Comandos de origem repostos.");
                    }));
                })
            ]
        ];
    BuildFrame(InHud, LOCTEXT("Title", "VOLANTE E JOYSTICKS"), Body, FVector2D(980.0, 860.0));
}

void STerraDevices::Wait(int32 Line)
{
    Waiting = Line;
    Note = FText::GetEmpty();
    Start.Reset();
    for (const TerraDevices::FDevice& D : TerraDevices::All())
    {
        FStart& S = Start.AddDefaulted_GetRef();
        S.Id = D.Id;
        FMemory::Memcpy(S.Axis, D.Axis);
        FMemory::Memcpy(S.bLive, D.bLive);
        FMemory::Memcpy(S.bDown, D.bDown);
    }
}

void STerraDevices::Tick(const FGeometry& Geo, const double Now, const float Dt)
{
    STerraScreen::Tick(Geo, Now, Dt);
    TerraWheel::Listen();
    if (Waiting == INDEX_NONE) { return; }
    for (const TerraDevices::FDevice& D : TerraDevices::All())
    {
        FStart* S = Start.FindByPredicate([&D](const FStart& Q) { return Q.Id == D.Id; });
        if (!S) { const int32 Line = Waiting; Wait(Line); return; } // plugged in while waiting
        if (Waiting >= AxisLines)
        {
            for (int32 I = 0; I < TerraDevices::Buttons; ++I)
            {
                if (!D.bDown[I]) { S->bDown[I] = false; continue; } // a gear that is in when the page opens counts once it is taken out and put in again
                if (S->bDown[I]) { continue; }
                const int32 B = Waiting - AxisLines;
                Waiting = INDEX_NONE;
                TerraWheel::SetButton(B, { D.Id, I });
                Note = FText::Format(LOCTEXT("Done", "Guardado: {0} = {1}"), TerraWheel::ButtonName(B), TerraWheel::Where(TerraWheel::GetButton(B)));
                return;
            }
            continue;
        }
        const ETerraAxis A = ETerraAxis(Waiting);
        const bool bPedal = A == ETerraAxis::Gas || A == ETerraAxis::Brake;
        for (int32 I = 0; I < TerraDevices::Axes; ++I)
        {
            // The first real report of an axis that stood still jumps from the middle to where it rests: that is where it starts.
            if (D.bLive[I] && !S->bLive[I]) { S->bLive[I] = true; S->Axis[I] = D.Axis[I]; continue; }
            const float Moved = D.Axis[I] - S->Axis[I];
            if (FMath::Abs(Moved) < 0.5f) { continue; }
            TerraWheel::FAxis To{ D.Id, I, 0.f, FMath::Sign(Moved) };
            if (bPedal && FMath::Abs(S->Axis[I]) > 0.6f) { To.Rest = FMath::Sign(S->Axis[I]); }
            Waiting = INDEX_NONE;
            TerraWheel::Set(A, To);
            Note = FText::Format(LOCTEXT("Done", "Guardado: {0} = {1}"), TerraWheel::Name(A), TerraWheel::Where(TerraWheel::Get(A)));
            return;
        }
    }
}

FReply STerraDevices::OnPreviewKeyDown(const FGeometry& Geo, const FKeyEvent& Event)
{
    if (Waiting == INDEX_NONE) { return STerraScreen::OnPreviewKeyDown(Geo, Event); }
    if (Event.IsRepeat()) { return FReply::Handled(); }
    const int32 Line = Waiting;
    Waiting = INDEX_NONE;
    if (Event.GetKey() == EKeys::Delete || Event.GetKey() == EKeys::BackSpace)
    {
        if (Line < AxisLines) { TerraWheel::Set(ETerraAxis(Line), TerraWheel::FAxis()); } else { TerraWheel::SetButton(Line - AxisLines, TerraWheel::FButton()); }
    }
    return FReply::Handled();
}

FReply STerraDevices::OnPreviewMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event)
{
    Waiting = INDEX_NONE; // a click elsewhere gives up; on a line it starts that one
    return STerraScreen::OnPreviewMouseButtonDown(Geo, Event);
}

#undef LOCTEXT_NAMESPACE