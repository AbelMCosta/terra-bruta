#include "STerraSettings.h"

#include "TerraHUD.h"
#include "TerraTheme.h"
#include "TerraUiSettings.h"

#include "Game/TerraLanguage.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"

#define LOCTEXT_NAMESPACE "TerraSettings"

namespace
{
const float FrameLimits[] = { 30.f, 45.f, 60.f, 90.f, 120.f, 144.f, 0.f };
constexpr int32 FrameLimitCount = UE_ARRAY_COUNT(FrameLimits);

FText OnOff(bool bOn) { return bOn ? LOCTEXT("On", "Ligado") : LOCTEXT("Off", "Desligado"); }
FText Pct(float V) { return FText::Format(LOCTEXT("Pct", "{0}%"), FMath::RoundToInt(V * 100.f)); }
}

void STerraSettings::ReadCurrent()
{
    UKismetSystemLibrary::GetSupportedFullscreenResolutions(Resolutions);
    if (UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr)
    {
        const int32 Level = User->GetOverallScalabilityLevel(); // -1 = custom
        Draft.Quality = Level < 0 ? 3 : FMath::Clamp(Level, 0, 4);
        float Normalized = 1.f, Value = 100.f, Min = 0.f, Max = 100.f;
        User->GetResolutionScaleInformationEx(Normalized, Value, Min, Max);
        Draft.ResScale = Value > 0.f ? FMath::Clamp(Value / 100.f, 0.5f, 1.f) : 1.f;
        Draft.WindowMode = FMath::Clamp(int32(User->GetFullscreenMode()), 0, 2);
        const FIntPoint Now = User->GetScreenResolution();
        Resolutions.AddUnique(Now);
        Draft.Resolution = Resolutions.IndexOfByKey(Now);
        Draft.bVSync = User->IsVSyncEnabled();
        const float Limit = User->GetFrameRateLimit();
        Draft.FrameLimit = FrameLimitCount - 1;
        for (int32 i = 0; i < FrameLimitCount; ++i)
        {
            if (FMath::IsNearlyEqual(FrameLimits[i], Limit, 1.f)) { Draft.FrameLimit = i; break; }
        }
    }
    const UTerraUiSettings& Prefs = UTerraUiSettings::Get();
    Draft.Fov = Prefs.FieldOfView;
    Draft.Sensitivity = Prefs.LookSensitivity;
    Draft.bInvert = Prefs.bInvertY;
    Draft.Volume = Prefs.Volume;
    Draft.MachineVolume = Prefs.MachineVolume;
    Draft.SoilVolume = Prefs.SoilVolume;
    Draft.WorldVolume = Prefs.WorldVolume;
    Draft.MenuVolume = Prefs.MenuVolume;
    Draft.Brightness = Prefs.Brightness;
    Draft.HudScale = Prefs.HudScale;
    Draft.bImperial = Prefs.bImperial;
    Draft.Language = TerraLanguage::Current();
}

void STerraSettings::Apply()
{
    if (UGameUserSettings* User = GEngine ? GEngine->GetGameUserSettings() : nullptr)
    {
        // Only when changed, so a hand-tuned "custom" configuration is not overwritten.
        if (Draft.bQualityTouched)
        {
            User->SetOverallScalabilityLevel(Draft.Quality);
        }
        User->SetResolutionScaleValueEx(Draft.ResScale * 100.f);
        User->SetFullscreenMode(EWindowMode::ConvertIntToWindowMode(Draft.WindowMode));
        if (Resolutions.IsValidIndex(Draft.Resolution))
        {
            User->SetScreenResolution(Resolutions[Draft.Resolution]);
        }
        User->SetVSyncEnabled(Draft.bVSync);
        User->SetFrameRateLimit(FrameLimits[Draft.FrameLimit]);
        User->ApplySettings(false);
        User->SaveSettings();
    }
    UTerraUiSettings* Prefs = GetMutableDefault<UTerraUiSettings>();
    Prefs->FieldOfView = Draft.Fov;
    Prefs->LookSensitivity = Draft.Sensitivity;
    Prefs->bInvertY = Draft.bInvert;
    Prefs->Volume = Draft.Volume;
    Prefs->MachineVolume = Draft.MachineVolume;
    Prefs->SoilVolume = Draft.SoilVolume;
    Prefs->WorldVolume = Draft.WorldVolume;
    Prefs->MenuVolume = Draft.MenuVolume;
    Prefs->Brightness = Draft.Brightness;
    Prefs->HudScale = Draft.HudScale;
    Prefs->bImperial = Draft.bImperial;
    Prefs->SaveConfig();
    if (Draft.Language != TerraLanguage::Current())
    {
        TerraLanguage::Set(Draft.Language, true);
        if (ATerraHUD* Owner = Hud.Get()) { Owner->LanguageChanged(); } // replaces this screen: nothing may follow
    }
}

void STerraSettings::AddChoice(const TSharedRef<SVerticalBox>& List, const FText& Label, int32 Count,
    TFunction<int32()> Get, TFunction<void(int32)> Set, TFunction<FText()> Show)
{
    TSharedPtr<STerraValueRow> Row;
    List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S1)
    [
        SAssignNew(Row, STerraValueRow)
        .Label(Label)
        .NumChoices(FMath::Max(1, Count))
        .Value_Lambda([Get]() { return float(Get()); })
        .ValueText_Lambda([Show]() { return Show(); })
        .OnSet_Lambda([Set](float V) { Set(FMath::RoundToInt(V)); })
    ];
    if (!FirstFocus.IsValid())
    {
        FirstFocus = Row;
    }
}

void STerraSettings::AddSlider(const TSharedRef<SVerticalBox>& List, const FText& Label, float Min, float Max, float Step,
    float FDraft::* Field, TFunction<FText(float)> Show)
{
    List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S1)
    [
        SNew(STerraValueRow)
        .Label(Label)
        .Step(Step / (Max - Min))
        .Value_Lambda([this, Field, Min, Max]() { return (Draft.*Field - Min) / (Max - Min); })
        .ValueText_Lambda([this, Field, Show]() { return Show(Draft.*Field); })
        .OnSet_Lambda([this, Field, Min, Max, Step](float V)
        {
            Draft.*Field = FMath::Clamp(Min + FMath::RoundToInt(V * (Max - Min) / Step) * Step, Min, Max);
        })
    ];
}

void STerraSettings::Construct(const FArguments& InArgs, ATerraHUD* InHud)
{
    ReadCurrent();
    TSharedRef<SVerticalBox> List = SNew(SVerticalBox);

    const auto Section = [&List](const FText& Name)
    {
        List->AddSlot().AutoHeight().Padding(0.f, TerraTheme::S3, 0.f, TerraTheme::S1)
        [
            TerraUi::Label(Name, TerraTheme::Head, TerraTheme::Accent, true)
        ];
    };

    Section(LOCTEXT("Video", "Imagem"));
    AddChoice(List, LOCTEXT("Quality", "Qualidade"), 5,
        [this]() { return Draft.Quality; },
        [this](int32 V) { Draft.Quality = V; Draft.bQualityTouched = true; },
        [this]()
        {
            const FText Names[] = { LOCTEXT("Low", "Baixa"), LOCTEXT("Medium", "Média"), LOCTEXT("High", "Alta"), LOCTEXT("Epic", "Épica"), LOCTEXT("Cine", "Cinema") };
            return Names[FMath::Clamp(Draft.Quality, 0, 4)];
        });
    AddSlider(List, LOCTEXT("ResScale", "Escala de resolução"), 0.5f, 1.f, 0.05f, &FDraft::ResScale, [](float V) { return Pct(V); });
    AddChoice(List, LOCTEXT("Window", "Modo de janela"), 3,
        [this]() { return Draft.WindowMode; },
        [this](int32 V) { Draft.WindowMode = V; },
        [this]()
        {
            const FText Names[] = { LOCTEXT("Full", "Ecrã inteiro"), LOCTEXT("Borderless", "Sem margens"), LOCTEXT("Windowed", "Janela") };
            return Names[FMath::Clamp(Draft.WindowMode, 0, 2)];
        });
    AddChoice(List, LOCTEXT("Resolution", "Resolução"), Resolutions.Num(),
        [this]() { return Draft.Resolution; },
        [this](int32 V) { Draft.Resolution = V; },
        [this]()
        {
            if (!Resolutions.IsValidIndex(Draft.Resolution)) { return FText::GetEmpty(); }
            const FIntPoint R = Resolutions[Draft.Resolution];
            return FText::FromString(FString::Printf(TEXT("%d x %d"), R.X, R.Y));
        });
    AddChoice(List, LOCTEXT("VSync", "Sincronização vertical"), 2,
        [this]() { return Draft.bVSync ? 1 : 0; },
        [this](int32 V) { Draft.bVSync = V != 0; },
        [this]() { return OnOff(Draft.bVSync); });
    AddChoice(List, LOCTEXT("Limit", "Limite de imagens/s"), FrameLimitCount,
        [this]() { return Draft.FrameLimit; },
        [this](int32 V) { Draft.FrameLimit = V; },
        [this]()
        {
            const float L = FrameLimits[FMath::Clamp(Draft.FrameLimit, 0, FrameLimitCount - 1)];
            return L > 0.f ? FText::AsNumber(FMath::RoundToInt(L)) : LOCTEXT("NoLimit", "Sem limite");
        });
    AddSlider(List, LOCTEXT("Fov", "Campo de visão"), 70.f, 110.f, 1.f, &FDraft::Fov,
        [](float V) { return FText::Format(LOCTEXT("Deg", "{0}°"), FMath::RoundToInt(V)); });

    AddSlider(List, LOCTEXT("Brightness", "Brilho da imagem"), 0.5f, 1.5f, 0.05f, &FDraft::Brightness, [](float V) { return Pct(V); });

    Section(LOCTEXT("Sound", "Som"));
    AddSlider(List, LOCTEXT("Volume", "Volume"), 0.f, 1.f, 0.05f, &FDraft::Volume, [](float V) { return Pct(V); });
    AddSlider(List, LOCTEXT("VolumeMachines", "Máquinas"), 0.f, 1.f, 0.05f, &FDraft::MachineVolume, [](float V) { return Pct(V); });
    AddSlider(List, LOCTEXT("VolumeSoil", "Terra e passos"), 0.f, 1.f, 0.05f, &FDraft::SoilVolume, [](float V) { return Pct(V); });
    AddSlider(List, LOCTEXT("VolumeWorld", "Água, vento e chuva"), 0.f, 1.f, 0.05f, &FDraft::WorldVolume, [](float V) { return Pct(V); });
    AddSlider(List, LOCTEXT("VolumeMenus", "Menus"), 0.f, 1.f, 0.05f, &FDraft::MenuVolume, [](float V) { return Pct(V); });

    Section(LOCTEXT("Controls", "Controlos"));
    AddSlider(List, LOCTEXT("Sens", "Sensibilidade"), 0.2f, 3.f, 0.1f, &FDraft::Sensitivity, [](float V) { return Pct(V); });
    AddChoice(List, LOCTEXT("Invert", "Inverter eixo vertical"), 2,
        [this]() { return Draft.bInvert ? 1 : 0; },
        [this](int32 V) { Draft.bInvert = V != 0; },
        [this]() { return OnOff(Draft.bInvert); });

    Section(LOCTEXT("Game", "Jogo"));
    AddChoice(List, LOCTEXT("Language", "Idioma"), TerraLanguage::All().Num(),
        [this]() { return Draft.Language; },
        [this](int32 V) { Draft.Language = V; },
        [this]() { return FText::AsCultureInvariant(FString(TerraLanguage::All()[Draft.Language].Name)); });
    AddSlider(List, LOCTEXT("HudScale", "Tamanho da interface"), 0.7f, 1.4f, 0.05f, &FDraft::HudScale, [](float V) { return Pct(V); });
    AddChoice(List, LOCTEXT("Units", "Unidades"), 2,
        [this]() { return Draft.bImperial ? 1 : 0; },
        [this](int32 V) { Draft.bImperial = V != 0; },
        [this]() { return Draft.bImperial ? LOCTEXT("Imperial", "Imperiais") : LOCTEXT("Metric", "Métricas"); });

    const TSharedRef<SWidget> Body =
        SNew(SVerticalBox)
        + SVerticalBox::Slot().FillHeight(1.f)
        [
            SNew(SScrollBox).ScrollWhenFocusChanges(EScrollWhenFocusChanges::AnimatedScroll)
            + SScrollBox::Slot()[List]
        ]
        + SVerticalBox::Slot().AutoHeight().Padding(0.f, TerraTheme::S3, 0.f, 0.f)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1.f)
            [
                SNew(STerraButton).Label(LOCTEXT("Back", "Voltar"))
                .OnPressed_Lambda([this]() { if (ATerraHUD* Owner = Hud.Get()) { Owner->GoBack(); } })
            ]
            + SHorizontalBox::Slot().FillWidth(1.f)
            [
                SNew(STerraButton).Label(LOCTEXT("Apply", "Aplicar e guardar"))
                .OnPressed_Lambda([this]() { Apply(); })
            ]
        ];

    BuildFrame(InHud, LOCTEXT("Title", "DEFINIÇÕES"), Body, FVector2D(720.0, 860.0));
}

#undef LOCTEXT_NAMESPACE
