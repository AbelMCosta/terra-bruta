#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TerraPlayerController.generated.h"

class ATerraHUD;
class UInputAction;
class UInputMappingContext;
class UTerraGameSubsystem;

UCLASS()
class TERRABRUTA_API ATerraPlayerController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void SetupInputComponent() override;
    virtual void PlayerTick(float DeltaTime) override;
    void SetMenuOpen(bool bOpen);       // cursor + input mode

private:
    UTerraGameSubsystem* Game() const;
    ATerraHUD* Hud() const;

    void MapKeys(class UEnhancedInputComponent* Input);
    void KeysChanged();
    void OnPauseKey();
    void OnShopKey();
    void OnMissionsKey();
    void OnMapKey();
    void OnEditorKey();
    void OnUseKey();
    void OnTowKey();
    void OnRefuelKey();
    void OnQuickSave();
    void OnQuickLoad();
    void OnHideGuide();
    void OnRemoveKey();
    void OnConfirm();
    void OnCancel();
    void OnRotateLeft();
    void OnRotateRight();
    void OnRaise();
    void OnLower();
    void OnBankLeft();
    void OnBankRight();
    void TickStakes(UTerraGameSubsystem& G, float DeltaTime);

    UPROPERTY() TObjectPtr<UInputMappingContext> MenuKeys;
    UPROPERTY() TObjectPtr<UInputMappingContext> PlaceKeys;   // active only while placing
    UPROPERTY() TArray<TObjectPtr<UInputAction>> Actions;

    float StakeHold = 0.f;      // s a stake key has been held
    bool bPlaceMapped = false;
    bool bMenuOpen = false;
};
