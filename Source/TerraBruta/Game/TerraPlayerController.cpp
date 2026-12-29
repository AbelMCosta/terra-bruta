#include "Game/TerraPlayerController.h"

#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Game/TerraGameSubsystem.h"
#include "InputAction.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraHUD.h"
#include "Vehicles/TerraVehicleActor.h"

UTerraGameSubsystem* ATerraPlayerController::Game() const { return GetWorld()->GetSubsystem<UTerraGameSubsystem>(); }
ATerraHUD* ATerraPlayerController::Hud() const { return GetHUD<ATerraHUD>(); }

void ATerraPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(InputComponent);
    if (!Input)
    {
        UE_LOG(LogTerra, Error, TEXT("Enhanced Input component missing"));
        return;
    }
    MenuKeys = NewObject<UInputMappingContext>(this);
    PlaceKeys = NewObject<UInputMappingContext>(this);

    auto Add = [this](UInputMappingContext* Context, std::initializer_list<FKey> Keys, bool bWhenPaused)
    {
        UInputAction* A = NewObject<UInputAction>(this);
        A->bTriggerWhenPaused = bWhenPaused;
        for (const FKey& K : Keys) { Context->MapKey(A, K); }
        Actions.Add(A);
        return A;
    };
    using TC = ATerraPlayerController;
    Input->BindAction(Add(MenuKeys, { EKeys::Escape, EKeys::P, EKeys::Gamepad_Special_Right }, true), ETriggerEvent::Started, this, &TC::OnPauseKey);
    Input->BindAction(Add(MenuKeys, { EKeys::B }, false), ETriggerEvent::Started, this, &TC::OnShopKey);
    Input->BindAction(Add(MenuKeys, { EKeys::J }, false), ETriggerEvent::Started, this, &TC::OnMissionsKey);
    Input->BindAction(Add(MenuKeys, { EKeys::M, EKeys::Gamepad_Special_Left }, false), ETriggerEvent::Started, this, &TC::OnMapKey);
    Input->BindAction(Add(MenuKeys, { EKeys::K }, false), ETriggerEvent::Started, this, &TC::OnEditorKey);
    Input->BindAction(Add(MenuKeys, { EKeys::F, EKeys::Gamepad_FaceButton_Top }, false), ETriggerEvent::Started, this, &TC::OnUseKey);
    Input->BindAction(Add(MenuKeys, { EKeys::G }, false), ETriggerEvent::Started, this, &TC::OnTowKey);
    Input->BindAction(Add(MenuKeys, { EKeys::R }, false), ETriggerEvent::Started, this, &TC::OnRefuelKey);
    Input->BindAction(Add(MenuKeys, { EKeys::F5 }, false), ETriggerEvent::Started, this, &TC::OnQuickSave);
    Input->BindAction(Add(MenuKeys, { EKeys::N }, false), ETriggerEvent::Started, this, &TC::OnHideGuide);
    Input->BindAction(Add(MenuKeys, { EKeys::F9 }, false), ETriggerEvent::Started, this, &TC::OnQuickLoad);
    Input->BindAction(Add(MenuKeys, { EKeys::Delete }, false), ETriggerEvent::Started, this, &TC::OnRemoveKey);

    Input->BindAction(Add(PlaceKeys, { EKeys::LeftMouseButton, EKeys::Enter, EKeys::Gamepad_FaceButton_Bottom }, false), ETriggerEvent::Started, this, &TC::OnConfirm);
    Input->BindAction(Add(PlaceKeys, { EKeys::RightMouseButton, EKeys::BackSpace, EKeys::Gamepad_FaceButton_Right }, false), ETriggerEvent::Started, this, &TC::OnCancel);
    Input->BindAction(Add(PlaceKeys, { EKeys::LeftBracket, EKeys::Gamepad_DPad_Left }, false), ETriggerEvent::Started, this, &TC::OnRotateLeft);
    Input->BindAction(Add(PlaceKeys, { EKeys::RightBracket, EKeys::Gamepad_DPad_Right }, false), ETriggerEvent::Started, this, &TC::OnRotateRight);
    Input->BindAction(Add(PlaceKeys, { EKeys::PageUp, EKeys::Gamepad_DPad_Up }, false), ETriggerEvent::Started, this, &TC::OnRaise);
    Input->BindAction(Add(PlaceKeys, { EKeys::PageDown, EKeys::Gamepad_DPad_Down }, false), ETriggerEvent::Started, this, &TC::OnLower);
    Input->BindAction(Add(PlaceKeys, { EKeys::Comma }, false), ETriggerEvent::Started, this, &TC::OnBankLeft);
    Input->BindAction(Add(PlaceKeys, { EKeys::Period }, false), ETriggerEvent::Started, this, &TC::OnBankRight);
}

void ATerraPlayerController::BeginPlay()
{
    Super::BeginPlay();
    if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
    {
        if (MenuKeys) { Sub->AddMappingContext(MenuKeys, 2); }
    }
    // The viewport outlives a level load: after "New game" it would keep the menu's mouse mode, and the camera would turn only while a button is held.
    if (IsLocalController()) { SetMenuOpen(false); }
}

void ATerraPlayerController::PlayerTick(float DeltaTime)
{
    Super::PlayerTick(DeltaTime);
    UTerraGameSubsystem* G = Game();
    if (!G) { return; }
    const bool bWant = G->IsPlacing() && !bMenuOpen;
    if (bWant != bPlaceMapped)
    {
        if (UEnhancedInputLocalPlayerSubsystem* Sub = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
        {
            if (bWant) { Sub->AddMappingContext(PlaceKeys, 5); }
            else { Sub->RemoveMappingContext(PlaceKeys); }
            bPlaceMapped = bWant;
        }
    }
    if (bWant)
    {
        FVector Origin;
        FRotator Rotation;
        GetPlayerViewPoint(Origin, Rotation);
        G->UpdatePlacement(Origin, Rotation.Vector());
    }
    TickStakes(*G, DeltaTime);
}

// On foot, looking at a stake: the placement keys move the one that stands there. In a cab the same keys trim the blade.
void ATerraPlayerController::TickStakes(UTerraGameSubsystem& G, float DeltaTime)
{
    G.AimedStake = INDEX_NONE;
    if (bMenuOpen || G.IsPlacing() || !GetPawn() || GetPawn()->IsA<ATerraVehicleActor>()) { StakeHold = 0.f; return; }
    FVector Origin;
    FRotator Rotation;
    GetPlayerViewPoint(Origin, Rotation);
    G.AimedStake = G.StakeAt(Origin, Rotation.Vector());
    if (G.AimedStake == INDEX_NONE) { StakeHold = 0.f; return; }
    const auto Axis = [this](const FKey& Up, const FKey& Down, const FKey& PadUp, const FKey& PadDown)
    {
        return float(IsInputKeyDown(Up) || IsInputKeyDown(PadUp)) - float(IsInputKeyDown(Down) || IsInputKeyDown(PadDown));
    };
    const float Lift = Axis(EKeys::PageUp, EKeys::PageDown, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down);
    const float Bank = Axis(EKeys::Period, EKeys::Comma, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Left);
    if (Lift == 0.f && Bank == 0.f) { StakeHold = 0.f; return; }
    // One step at the press; held, after 0.4 s, ten steps a second.
    const float Before = StakeHold;
    StakeHold += DeltaTime;
    const int32 Steps = Before == 0.f ? 1 : FMath::Max(0, FMath::FloorToInt32((StakeHold - 0.4f) * 10.f)) - FMath::Max(0, FMath::FloorToInt32((Before - 0.4f) * 10.f));
    if (Steps > 0) { G.MoveStake(G.AimedStake, 0.05f * Lift * Steps, Bank * Steps, IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightShift) || IsInputKeyDown(EKeys::Gamepad_LeftShoulder)); }
}

void ATerraPlayerController::SetMenuOpen(bool bOpen)
{
    bMenuOpen = bOpen;
    SetShowMouseCursor(bOpen);
    ResetIgnoreLookInput();
    ResetIgnoreMoveInput();
    if (bOpen)
    {
        SetIgnoreLookInput(true);
        SetIgnoreMoveInput(true);
        FInputModeGameAndUI Mode;
        Mode.SetHideCursorDuringCapture(false);
        SetInputMode(Mode);
        FlushPressedKeys();
    }
    else
    {
        SetInputMode(FInputModeGameOnly());
    }
}

void ATerraPlayerController::OnPauseKey() { if (ATerraHUD* H = Hud()) { H->TogglePause(); } }
void ATerraPlayerController::OnShopKey() { if (ATerraHUD* H = Hud()) { H->ToggleShop(); } }
void ATerraPlayerController::OnMissionsKey() { if (ATerraHUD* H = Hud()) { H->ToggleMissions(); } }
void ATerraPlayerController::OnMapKey() { if (ATerraHUD* H = Hud()) { H->ToggleMap(); } }
void ATerraPlayerController::OnEditorKey() { if (ATerraHUD* H = Hud()) { H->ToggleCharacterEditor(); } }

void ATerraPlayerController::OnUseKey()
{
    if (!bMenuOpen) { if (UTerraGameSubsystem* G = Game()) { G->ToggleEnterVehicle(this); } }
}

void ATerraPlayerController::OnTowKey()
{
    if (UTerraGameSubsystem* G = Game())
    {
        // On foot the chain goes to the machine next to the player.
        ATerraVehicleActor* V = Cast<ATerraVehicleActor>(GetPawn());
        if (!V && GetPawn())
        {
            if (UTerraWorldSubsystem* W = GetWorld()->GetSubsystem<UTerraWorldSubsystem>())
            {
                double Best = 800.0;
                for (const TWeakObjectPtr<ATerraVehicleActor>& Other : W->Vehicles())
                {
                    if (!Other.IsValid() || !Other->Core()) { continue; }
                    const double D = FVector::Dist(TerraUnits::ToUE(Other->Core()->ModelTransform().pos), GetPawn()->GetActorLocation());
                    if (D < Best) { Best = D; V = Other.Get(); }
                }
            }
        }
        G->ToggleTowChain(V);
    }
}

void ATerraPlayerController::OnRefuelKey()
{
    ATerraVehicleActor* V = Cast<ATerraVehicleActor>(GetPawn());
    if (V && Game()) { Game()->Refuel(V); }
}

void ATerraPlayerController::OnQuickSave() { if (Game()) { if (Game()->SaveGame(0)) { Game()->Notify(NSLOCTEXT("TerraInput", "Saved", "Jogo guardado.")); } } }
void ATerraPlayerController::OnHideGuide() { if (Game()) { Game()->EndFirstSteps(); } }
void ATerraPlayerController::OnQuickLoad() { if (Game()) { Game()->LoadGame(0); } }

void ATerraPlayerController::OnRemoveKey()
{
    FVector Origin;
    FRotator Rotation;
    GetPlayerViewPoint(Origin, Rotation);
    if (!bMenuOpen && Game()) { Game()->RemovePlaceableAt(Origin, Rotation.Vector()); }
}

void ATerraPlayerController::OnConfirm() { if (Game()) { Game()->ConfirmPlacement(); } }
void ATerraPlayerController::OnCancel() { if (Game()) { Game()->CancelPlacement(); } }
void ATerraPlayerController::OnRotateLeft() { if (Game()) { Game()->RotatePlacement(-15.f); } }
void ATerraPlayerController::OnRotateRight() { if (Game()) { Game()->RotatePlacement(15.f); } }
void ATerraPlayerController::OnRaise() { if (Game()) { Game()->RaisePlacement(0.1f); } }
void ATerraPlayerController::OnLower() { if (Game()) { Game()->RaisePlacement(-0.1f); } }
void ATerraPlayerController::OnBankLeft() { if (Game()) { Game()->BankPlacement(-2.f); } }
void ATerraPlayerController::OnBankRight() { if (Game()) { Game()->BankPlacement(2.f); } }
