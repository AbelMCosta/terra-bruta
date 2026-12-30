#include "STerraMenu.h"

#include "TerraHUD.h"
#include "TerraKeys.h"
#include "TerraTheme.h"

#include "Game/TerraGameSubsystem.h"
#include "Game/TerraLanguage.h"

#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "TerraMenu"

namespace
{
// Slot 0 is written by F5, 1..3 by hand, the last one by the autosave.
constexpr int32 LastManualSlot = 3;
}

void STerraMenu::Construct(const FArguments& InArgs, ATerraHUD* InHud)
{
    Page = InArgs._Page;
    TSharedRef<SVerticalBox> List = SNew(SVerticalBox);

    const auto AddButton = [this, &List](const FText& Label, const FSimpleDelegate& Action, bool bEnabled)
    {
        TSharedPtr<STerraButton> Button;
        List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S1)
        [
            SAssignNew(Button, STerraButton).Label(Label).OnPressed(Action).IsEnabled(bEnabled)
        ];
        if (bEnabled && !FirstFocus.IsValid())
        {
            FirstFocus = Button->FocusTarget();
        }
    };
    const auto Open = [this](ETerraScreen Screen)
    {
        return FSimpleDelegate::CreateLambda([this, Screen]()
        {
            if (ATerraHUD* Owner = Hud.Get()) { Owner->OpenScreen(Screen); }
        });
    };
    Hud = InHud;

    UTerraGameSubsystem* Game = InHud->Game();
    FText Title = LOCTEXT("Paused", "PAUSA");

    if (Page == ETerraMenuPage::Language)
    {
        // Readable whatever language the player knows.
        Title = FText::AsCultureInvariant(FString(TEXT("LANGUAGE \u00b7 LANGUE \u00b7 IDIOMA")));
        for (int32 I = 0; I < TerraLanguage::All().Num(); ++I)
        {
            TSharedPtr<STerraButton> Button;
            List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S2)
            [
                SAssignNew(Button, STerraButton).FontSize(TerraTheme::Head)
                .Label(FText::AsCultureInvariant(FString(TerraLanguage::All()[I].Name)))
                .OnPressed_Lambda([this, I]()
                {
                    ATerraHUD* Owner = Hud.Get();
                    TerraLanguage::Set(I, true);
                    if (Owner) { Owner->LanguageChanged(); Owner->GoBack(); } // to the page underneath, now translated
                })
            ];
            if (I == TerraLanguage::Current()) { FirstFocus = Button->FocusTarget(); }
        }
        List->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, TerraTheme::S3, 0.f, 0.f)
        [
            TerraUi::Label(LOCTEXT("LanguageHint", "Podes mudar mais tarde nas definições."), TerraTheme::Body, TerraTheme::Dim)
        ];
        BuildFrame(InHud, Title, List, FVector2D(720.0, 440.0));
        return;
    }

    if (Page == ETerraMenuPage::Save || Page == ETerraMenuPage::Load)
    {
        const bool bSave = Page == ETerraMenuPage::Save;
        Title = bSave ? LOCTEXT("SaveTitle", "GUARDAR JOGO") : LOCTEXT("LoadTitle", "CARREGAR JOGO");
        for (int32 Slot = bSave ? 1 : 0; Slot <= (bSave ? LastManualSlot : UTerraGameSubsystem::AutosaveSlot); ++Slot)
        {
            const bool bUsed = Game && Game->HasSave(Slot);
            const FText SlotName = Slot == 0 ? FText::Format(LOCTEXT("Quick", "Gravação rápida ({0})"), TerraKeys::Label(ETerraKey::QuickSave))
                : Slot == UTerraGameSubsystem::AutosaveSlot ? LOCTEXT("Autosave", "Gravação automática")
                : FText::Format(LOCTEXT("Slot", "Ranhura {0}"), Slot);
            const FText Label = FText::Format(LOCTEXT("SlotLine", "{0}: {1}"), SlotName,
                bUsed ? LOCTEXT("Used", "ocupada") : LOCTEXT("Empty", "vazia"));
            const FSimpleDelegate Do = FSimpleDelegate::CreateLambda([this, Slot, bSave]()
            {
                ATerraHUD* Owner = Hud.Get();
                UTerraGameSubsystem* Sub = Owner ? Owner->Game() : nullptr;
                if (!Sub)
                {
                    return;
                }
                // The subsystem reports failures with its own notices; success is ours to report.
                if (bSave)
                {
                    if (Sub->SaveGame(Slot)) { Sub->Notify(LOCTEXT("Saved", "Jogo guardado.")); }
                    Owner->GoBack();
                }
                else
                {
                    Sub->LoadGame(Slot);
                    Owner->CloseAll();
                }
            });
            const bool bNeedsConfirm = bUsed || !bSave;
            const FText Question = bSave ? LOCTEXT("Overwrite", "Substituir o jogo guardado nesta ranhura?")
                                         : LOCTEXT("ConfirmLoad", "Carregar este jogo? O progresso não guardado perde-se.");
            AddButton(Label, FSimpleDelegate::CreateLambda([this, Do, bNeedsConfirm, Question]()
            {
                if (bNeedsConfirm) { Confirm(Question, Do); }
                else
                {
                    const FSimpleDelegate Now = Do; // Do may rebuild the screen that owns this lambda
                    Now.ExecuteIfBound();
                }
            }), bSave || bUsed);
        }
        AddButton(LOCTEXT("Back", "Voltar"), FSimpleDelegate::CreateLambda([this]()
        {
            if (ATerraHUD* Owner = Hud.Get()) { Owner->GoBack(); }
        }), true);
    }
    else
    {
        const bool bTitle = Page == ETerraMenuPage::Title;
        if (bTitle)
        {
            Title = LOCTEXT("GameName", "TERRA BRUTA");
        }
        // On the title screen this resumes the game saved last, however it was saved; greyed out if there is none.
        AddButton(LOCTEXT("Continue", "Continuar"), FSimpleDelegate::CreateLambda([this, bTitle]()
        {
            ATerraHUD* Owner = Hud.Get();
            if (!Owner) { return; }
            UTerraGameSubsystem* Sub = Owner->Game();
            if (bTitle && !(Sub && Sub->LoadGame(Sub->NewestSave()))) { return; }
            Owner->CloseAll();
        }), !bTitle || (Game && Game->NewestSave() != INDEX_NONE));
        AddButton(LOCTEXT("New", "Novo jogo"), FSimpleDelegate::CreateLambda([this]()
        {
            Confirm(LOCTEXT("ConfirmNew", "Começar um novo jogo? O progresso não guardado perde-se."), FSimpleDelegate::CreateLambda([this]()
            {
                if (ATerraHUD* Owner = Hud.Get())
                {
                    TerraSkipTitleOnce();
                    const FString Level = UGameplayStatics::GetCurrentLevelName(Owner);
                    UGameplayStatics::OpenLevel(Owner, FName(*Level));
                }
            }));
        }), true);
        if (!bTitle)
        {
            AddButton(LOCTEXT("Save", "Guardar jogo"), Open(ETerraScreen::Saves), true);
        }
        AddButton(LOCTEXT("Load", "Carregar jogo"), Open(ETerraScreen::Loads), true);
        AddButton(LOCTEXT("Character", "Personagem"), Open(ETerraScreen::Character), true);
        AddButton(LOCTEXT("Settings", "Definições"), Open(ETerraScreen::Settings), true);
        AddButton(LOCTEXT("Keys", "Teclas"), Open(ETerraScreen::Keys), true);
        AddButton(LOCTEXT("Devices", "Volante e joysticks"), Open(ETerraScreen::Devices), true);
        if (bTitle)
        {
            AddButton(LOCTEXT("Language", "Idioma (Language)"), Open(ETerraScreen::Language), true);
        }
        AddButton(LOCTEXT("Quit", "Sair do jogo"), FSimpleDelegate::CreateLambda([this]()
        {
            Confirm(LOCTEXT("ConfirmQuit", "Sair do jogo? O progresso não guardado perde-se."), FSimpleDelegate::CreateLambda([this]()
            {
                if (ATerraHUD* Owner = Hud.Get())
                {
                    UKismetSystemLibrary::QuitGame(Owner, Owner->GetOwningPlayerController(), EQuitPreference::Quit, false);
                }
            }));
        }), true);
    }

    BuildFrame(InHud, Title, List, FVector2D(520.0, 640.0));
}

FReply STerraMenu::OnKeyDown(const FGeometry& Geo, const FKeyEvent& Event)
{
    const FKey Key = Event.GetKey();
    // There is nothing behind the title screen to go back to.
    if (Page == ETerraMenuPage::Title && (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right))
    {
        CloseConfirm();
        return FReply::Handled();
    }
    return STerraScreen::OnKeyDown(Geo, Event);
}

#undef LOCTEXT_NAMESPACE
