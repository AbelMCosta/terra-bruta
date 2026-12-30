#include "TerraHUD.h"

#include "STerraCharEditor.h"
#include "STerraGameHud.h"
#include "STerraMap.h"
#include "STerraMenu.h"
#include "STerraDevices.h"
#include "STerraKeys.h"
#include "STerraSettings.h"
#include "STerraShop.h"
#include "TerraUiSettings.h"
#include "TerraWidgets.h"

#include "Game/TerraGameSubsystem.h"
#include "Game/TerraLanguage.h"
#include "Game/TerraPlayerController.h"
#include "Vehicles/TerraVehicleActor.h"

#include "AudioDevice.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SDPIScaler.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"

namespace
{
// Set when "new game" reloads the level, so the title screen is not shown again.
bool GSkipTitleOnce = false;

// Scales its content to "1080p units" whatever the resolution and engine DPI curve.
class STerraScaledRoot : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(STerraScaledRoot) {}
        SLATE_DEFAULT_SLOT(FArguments, Content)
    SLATE_END_ARGS()

    void Construct(const FArguments& InArgs)
    {
        SetVisibility(EVisibility::SelfHitTestInvisible);
        ChildSlot
        [
            SNew(SDPIScaler)
            .Visibility(EVisibility::SelfHitTestInvisible)
            .DPIScale_Lambda([this]() { return Scale; })
            [
                InArgs._Content.Widget
            ]
        ];
    }

    virtual void Tick(const FGeometry& Geo, const double CurrentTime, const float DeltaTime) override
    {
        FVector2D Viewport(1920.0, 1080.0);
        if (GEngine && GEngine->GameViewport)
        {
            GEngine->GameViewport->GetViewportSize(Viewport);
        }
        const float Outer = FMath::Max(0.01f, Geo.GetAccumulatedLayoutTransform().GetScale());
        // Fit both axes so narrow windows do not clip the menus.
        const float Wanted = float(FMath::Min(Viewport.Y / 1080.0, Viewport.X / 1600.0)) * UTerraUiSettings::Get().HudScale;
        Scale = FMath::Max(0.3f, Wanted) / Outer;
    }

private:
    float Scale = 1.f;
};
}

// Used by the menu screen.
void TerraSkipTitleOnce()
{
    GSkipTitleOnce = true;
}

ATerraHUD::ATerraHUD()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
}

UTerraGameSubsystem* ATerraHUD::Game() const
{
    const UWorld* World = GetWorld();
    return World ? World->GetSubsystem<UTerraGameSubsystem>() : nullptr;
}

void ATerraHUD::BeginPlay()
{
    Super::BeginPlay();
    if (!GEngine || !GEngine->GameViewport)
    {
        return;
    }

    // Automated runs must not be stopped by the title screen.
    bShowTitle = !GSkipTitleOnce && !FParse::Param(FCommandLine::Get(), TEXT("TerraSmoke")) && !FString(FCommandLine::Get()).Contains(TEXT("TerraShots="));
    GSkipTitleOnce = false;

    TSharedPtr<STerraGameHud> GameHud;
    SAssignNew(Root, STerraScaledRoot)
    [
        SNew(SOverlay)
        .Visibility(EVisibility::SelfHitTestInvisible)
        + SOverlay::Slot()
        [
            SAssignNew(GameHud, STerraGameHud).Hud(this)
        ]
        + SOverlay::Slot()
        [
            SAssignNew(MenuHost, SBox).Visibility(EVisibility::Collapsed)
        ]
    ];
    GEngine->GameViewport->AddViewportWidgetContent(Root.ToSharedRef(), 10);

    if (UTerraGameSubsystem* Sub = Game())
    {
        NoticeHandle = Sub->OnNotice.AddUObject(this, &ATerraHUD::HandleNotice);
        MissionsHandle = Sub->OnMissionsChanged.AddUObject(this, &ATerraHUD::HandleMissionsChanged);
    }
}

void ATerraHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    if (UTerraGameSubsystem* Sub = Game())
    {
        Sub->OnNotice.Remove(NoticeHandle);
        Sub->OnMissionsChanged.Remove(MissionsHandle);
    }
    if (Root.IsValid() && GEngine && GEngine->GameViewport)
    {
        GEngine->GameViewport->RemoveViewportWidgetContent(Root.ToSharedRef());
    }
    // Widgets hold strong references to textures and the preview actor: release them now.
    Stack.Reset();
    Current.Reset();
    MapScreen.Reset();
    MenuHost.Reset();
    Root.Reset();
    Super::EndPlay(Reason);
}

void ATerraHUD::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    if (bShowTitle && Root.IsValid() && GetOwningPlayerController())
    {
        bShowTitle = false;
        Stack = { ETerraScreen::Main };
        if (!TerraLanguage::IsChosen()) { Stack.Add(ETerraScreen::Language); } // first start: before anything else
        ShowTop();
    }

    // Input mode changes are applied late by the engine, so focus is re-asserted for a few frames.
    if (FocusFrames > 0 && Current.IsValid())
    {
        --FocusFrames;
        if (!Current->HasKeyboardFocus() && !Current->HasFocusedDescendants())
        {
            TerraUi::Focus(Current->InitialFocus().IsValid() ? Current->InitialFocus() : TSharedPtr<SWidget>(Current));
        }
    }

    ApplyPreferences();
}

void ATerraHUD::ApplyPreferences()
{
    const UTerraUiSettings& Prefs = UTerraUiSettings::Get();
    if (APlayerController* PC = GetOwningPlayerController())
    {
        APlayerCameraManager* Camera = PC->PlayerCameraManager;
        const ATerraVehicleActor* Ride = Cast<ATerraVehicleActor>(PC->GetViewTarget());
        const float Angle = Ride ? Ride->ViewAngle() : Prefs.FieldOfView; // some cabs look wider
        if (Camera && !FMath::IsNearlyEqual(Camera->GetFOVAngle(), Angle, 0.1f))
        {
            Camera->SetFOV(Angle);
        }
    }
    if (GEngine)
    {
        static const float Normal = GEngine->DisplayGamma;
        GEngine->DisplayGamma = Normal + 1.4f * (FMath::Clamp(Prefs.Brightness, 0.5f, 1.5f) - 1.f); // black and white stay, the middle moves
    }
    if (UWorld* World = GetWorld())
    {
        FAudioDeviceHandle Audio = World->GetAudioDevice();
        if (Audio.IsValid())
        {
            Audio->SetTransientPrimaryVolume(FMath::Square(Prefs.Volume));
        }
    }
}

void ATerraHUD::HandleNotice(const FText& Message, bool bWarning)
{
    if (NoticeQueue.Num() >= 32)
    {
        NoticeQueue.RemoveAt(0);
    }
    FTerraNotice Notice;
    Notice.Text = Message;
    Notice.bWarning = bWarning;
    NoticeQueue.Add(Notice);
}

void ATerraHUD::HandleMissionsChanged()
{
    if (Current.IsValid() && Stack.Num() > 0 && Stack.Last() == ETerraScreen::Missions)
    {
        StaticCastSharedPtr<STerraMissions>(Current)->Refresh();
    }
}

void ATerraHUD::TogglePause()
{
    if (Stack.Num() > 0)
    {
        GoBack();
    }
    else
    {
        OpenScreen(ETerraScreen::Pause);
    }
}

void ATerraHUD::ToggleShop() { Toggle(ETerraScreen::Shop); }
void ATerraHUD::ToggleMissions() { Toggle(ETerraScreen::Missions); }
void ATerraHUD::ToggleCharacterEditor() { Toggle(ETerraScreen::Character); }
void ATerraHUD::ToggleMap() { Toggle(ETerraScreen::Map); }

void ATerraHUD::Toggle(ETerraScreen Screen)
{
    if (Stack.Num() > 0 && Stack.Last() == Screen)
    {
        CloseAll();
        return;
    }
    Stack = { Screen };
    ShowTop();
}

void ATerraHUD::OpenScreen(ETerraScreen Screen)
{
    Stack.Add(Screen);
    ShowTop();
}

bool ATerraHUD::CloseWithKey(const FKey& Key)
{
    if (Stack.Num() == 0)
    {
        return false;
    }
    const ETerraScreen Top = Stack.Last();
    const auto Opens = [&Key, Top](ETerraKey K, ETerraScreen Screen) { return Top == Screen && TerraKeys::Get(K) == Key; };
    if (Opens(ETerraKey::Missions, ETerraScreen::Missions) || Opens(ETerraKey::Shop, ETerraScreen::Shop) || Opens(ETerraKey::Map, ETerraScreen::Map)
        || Opens(ETerraKey::Character, ETerraScreen::Character) || Opens(ETerraKey::Pause, ETerraScreen::Pause))
    {
        GoBack();
        return true;
    }
    return false;
}

void ATerraHUD::GoBack()
{
    if (Stack.Num() > 0)
    {
        Stack.Pop();
        ShowTop();
    }
}

void ATerraHUD::LanguageChanged()
{
    MapScreen.Reset(); // the only screen kept between visits
    if (Stack.Num() > 0) { ShowTop(); }
}

void ATerraHUD::CloseAll()
{
    Stack.Reset();
    ShowTop();
}

TSharedRef<STerraScreen> ATerraHUD::MakeScreen(ETerraScreen Screen)
{
    switch (Screen)
    {
    case ETerraScreen::Settings: return SNew(STerraSettings, this);
    case ETerraScreen::Keys: return SNew(STerraKeys, this);
    case ETerraScreen::Devices: return SNew(STerraDevices, this);
    case ETerraScreen::Shop: return SNew(STerraShop, this);
    case ETerraScreen::Missions: return SNew(STerraMissions, this);
    case ETerraScreen::Character: return SNew(STerraCharEditor, this);
    case ETerraScreen::Map:
        if (!MapScreen.IsValid())
        {
            MapScreen = SNew(STerraMap, this);
        }
        return MapScreen.ToSharedRef();
    case ETerraScreen::Language: return SNew(STerraMenu, this).Page(ETerraMenuPage::Language);
    case ETerraScreen::Main: return SNew(STerraMenu, this).Page(ETerraMenuPage::Title);
    case ETerraScreen::Saves: return SNew(STerraMenu, this).Page(ETerraMenuPage::Save);
    case ETerraScreen::Loads: return SNew(STerraMenu, this).Page(ETerraMenuPage::Load);
    default: return SNew(STerraMenu, this).Page(ETerraMenuPage::Pause);
    }
}

void ATerraHUD::ShowTop()
{
    if (!MenuHost.IsValid())
    {
        return;
    }
    const bool bOpen = Stack.Num() > 0;
    ATerraPlayerController* PC = Cast<ATerraPlayerController>(GetOwningPlayerController());

    if (bOpen)
    {
        Current = MakeScreen(Stack.Last());
        MenuHost->SetContent(Current.ToSharedRef());
        MenuHost->SetVisibility(EVisibility::Visible);
    }
    else
    {
        Current.Reset();
        MenuHost->SetContent(SNullWidget::NullWidget);
        MenuHost->SetVisibility(EVisibility::Collapsed);
    }

    if (PC)
    {
        PC->SetMenuOpen(bOpen);
    }

    // Shop, map, missions and the editor keep the world running (the preview needs to render).
    const bool bPause = bOpen && (Stack.Last() == ETerraScreen::Language || Stack.Last() == ETerraScreen::Main || Stack.Last() == ETerraScreen::Pause || Stack.Last() == ETerraScreen::Saves
        || Stack.Last() == ETerraScreen::Loads || Stack.Last() == ETerraScreen::Settings || Stack.Last() == ETerraScreen::Keys || Stack.Last() == ETerraScreen::Devices);
    UGameplayStatics::SetGamePaused(this, bPause);

    if (bOpen)
    {
        FocusFrames = 3;
        TerraUi::Focus(Current->InitialFocus().IsValid() ? Current->InitialFocus() : TSharedPtr<SWidget>(Current));
    }
    else
    {
        FocusFrames = 0;
        FSlateApplication::Get().SetAllUserFocusToGameViewport();
    }
}
