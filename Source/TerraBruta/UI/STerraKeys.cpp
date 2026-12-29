#include "STerraKeys.h"

#include "TerraHUD.h"
#include "TerraTheme.h"

#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TerraKeyPage"

void STerraKeys::Construct(const FArguments& InArgs, ATerraHUD* InHud)
{
    Audit();
    const TSharedRef<SVerticalBox> List = SNew(SVerticalBox);
    const FText Groups[] = { LOCTEXT("Always", "Geral"), LOCTEXT("Moving", "A pé e na máquina"), LOCTEXT("OnFoot", "A pé"), LOCTEXT("InMachine", "Na máquina"), LOCTEXT("Placing", "Colocar objetos e estacas") };
    int32 Group = INDEX_NONE;
    for (int32 I = 0; I < int32(ETerraKey::Count); ++I)
    {
        const ETerraKey Key = ETerraKey(I);
        if (TerraKeys::Group(Key) != Group)
        {
            Group = TerraKeys::Group(Key);
            List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S3, 0.f, TerraTheme::S1)[ TerraUi::Label(Groups[Group], TerraTheme::Head, TerraTheme::Accent, true) ];
        }
        TSharedPtr<STerraButton> Row;
        List->AddSlot().AutoHeight()
        [
            SAssignNew(Row, STerraButton).HAlign(HAlign_Fill)
            .OnPressed_Lambda([this, Key]() { Waiting = Key; Note = FText::GetEmpty(); })
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[ TerraUi::Label(TerraKeys::Name(Key), TerraTheme::Body, TerraTheme::Text) ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(150.f)[ TerraUi::Label(FText::AsCultureInvariant(FString(TerraKeys::Pad(Key))), TerraTheme::Caption, TerraTheme::Dim) ]
                ]
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
                [
                    SNew(SBox).WidthOverride(170.f)
                    [
                        SNew(STextBlock).Font(TerraTheme::Font(TerraTheme::Body, true))
                        .Text_Lambda([this, Key]() { return Waiting == Key ? LOCTEXT("Press", "prime a tecla...") : bWrong[int32(Key)] ? FText::Format(LOCTEXT("Wrong", "! {0}"), TerraKeys::Label(Key)) : TerraKeys::Label(Key); })
                        .ColorAndOpacity_Lambda([this, Key]() { return FSlateColor(Waiting == Key ? TerraTheme::Accent : bWrong[int32(Key)] ? TerraTheme::Bad : TerraTheme::Text); })
                    ]
                ]
            ]
        ];
        if (I == 0) { FirstFocus = Row->FocusTarget(); }
    }

    const TSharedRef<SWidget> Body = SNew(SVerticalBox)
        + SVerticalBox::Slot().AutoHeight()
        [
            SNew(STextBlock).Font(TerraTheme::Font(TerraTheme::Body, false)).AutoWrapText(true)
            .Text_Lambda([this]() { return Note.IsEmpty() ? LOCTEXT("Help", "Escolhe uma linha e prime a tecla nova. Esc desiste. Os botões do comando e as alavancas no rato não mudam.") : Note; })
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
                SNew(STerraButton).Label(LOCTEXT("Reset", "Repor as teclas de origem"))
                .OnPressed_Lambda([this]()
                {
                    Waiting = ETerraKey::Count;
                    Confirm(LOCTEXT("ConfirmReset", "Repor todas as teclas de origem?"), FSimpleDelegate::CreateLambda([this]()
                    {
                        TerraKeys::Reset();
                        Audit();
                        Note = LOCTEXT("ResetDone", "Teclas de origem repostas.");
                    }));
                })
            ]
        ];
    BuildFrame(InHud, LOCTEXT("Title", "TECLAS"), Body, FVector2D(860.0, 860.0));
}

void STerraKeys::Audit()
{
    for (int32 I = 0; I < int32(ETerraKey::Count); ++I)
    {
        const FKey K = TerraKeys::Get(ETerraKey(I));
        bWrong[I] = !K.IsValid() || TerraKeys::Clashes(ETerraKey(I), K).Num() > 0;
    }
}

FReply STerraKeys::OnPreviewKeyDown(const FGeometry& Geo, const FKeyEvent& Event)
{
    if (Waiting == ETerraKey::Count) { return STerraScreen::OnPreviewKeyDown(Geo, Event); }
    if (!Event.IsRepeat()) { Take(Event.GetKey()); }
    return FReply::Handled();
}

FReply STerraKeys::OnPreviewMouseButtonDown(const FGeometry& Geo, const FPointerEvent& Event)
{
    if (Waiting == ETerraKey::Count) { return STerraScreen::OnPreviewMouseButtonDown(Geo, Event); }
    if (!TerraKeys::Bindable(Event.GetEffectingButton())) { Waiting = ETerraKey::Count; return FReply::Unhandled(); } // a click elsewhere gives up
    Take(Event.GetEffectingButton());
    return FReply::Handled();
}

void STerraKeys::Take(const FKey& Key)
{
    const ETerraKey Line = Waiting;
    if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right) { Waiting = ETerraKey::Count; return; }
    if (!TerraKeys::Bindable(Key)) { Note = LOCTEXT("NotThis", "Essa tecla não pode ser usada. Prime outra, ou Esc para desistir."); return; }
    Waiting = ETerraKey::Count;
    const TArray<ETerraKey> Lost = TerraKeys::Clashes(Line, Key);
    const FSimpleDelegate Do = FSimpleDelegate::CreateLambda([this, Line, Key]()
    {
        TerraKeys::Assign(Line, Key);
        Audit();
        Note = FText::Format(LOCTEXT("Done", "Guardado: {0} = {1}"), TerraKeys::Name(Line), TerraKeys::Label(Line));
    });
    if (Lost.Num() == 0) { Do.Execute(); return; }
    TArray<FText> Names;
    for (const ETerraKey Other : Lost) { Names.Add(TerraKeys::Name(Other)); }
    Confirm(FText::Format(LOCTEXT("Clash", "{0} já serve para: {1}.\n\nTrocar? A outra ação fica com {2}, se aí estiver livre; senão fica sem tecla."), TerraKeys::KeyName(Key), FText::Join(FText::FromString(TEXT(", ")), Names), TerraKeys::Label(Line)), Do);
}

#undef LOCTEXT_NAMESPACE