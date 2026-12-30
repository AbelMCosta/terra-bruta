// Owns every widget of the game and the menu navigation stack.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "InputCoreTypes.h"
#include "TerraHUD.generated.h"

class SDPIScaler;
class SBox;
class STerraGameHud;
class STerraScreen;
class SWidget;
class UTerraGameSubsystem;

enum class ETerraScreen : uint8 { Language, Main, Pause, Saves, Loads, Settings, Keys, Devices, Shop, Missions, Character, Map };

struct FTerraNotice
{
    FText Text;
    bool bWarning = false;
    double ExpireAt = 0.0; // 0 = still queued
};

UCLASS()
class TERRABRUTA_API ATerraHUD : public AHUD
{
    GENERATED_BODY()
public:
    ATerraHUD();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;

    void TogglePause();
    void ToggleShop();
    void ToggleMissions();
    void ToggleCharacterEditor();
    void ToggleMap();

    void OpenScreen(ETerraScreen Screen); // on top of the current one
    void GoBack();
    void CloseAll();
    void LanguageChanged(); // rebuilds what is on screen
    bool CloseWithKey(const FKey& Key); // the key that opens a screen also closes it
    bool IsMenuOpen() const { return Stack.Num() > 0; }

    UTerraGameSubsystem* Game() const;
    TArray<FTerraNotice>& Notices() { return NoticeQueue; }

private:
    void Toggle(ETerraScreen Screen);
    void ShowTop();
    void ApplyPreferences();
    void HandleNotice(const FText& Message, bool bWarning);
    void HandleMissionsChanged();
    TSharedRef<STerraScreen> MakeScreen(ETerraScreen Screen);

    TArray<ETerraScreen> Stack;
    TArray<FTerraNotice> NoticeQueue;
    TSharedPtr<SWidget> Root;
    TSharedPtr<SBox> MenuHost;
    TSharedPtr<STerraScreen> Current;
    TSharedPtr<STerraScreen> MapScreen; // kept so the terrain image survives closing
    FDelegateHandle NoticeHandle;
    FDelegateHandle MissionsHandle;
    bool bShowTitle = true;
    int32 FocusFrames = 0;
};
