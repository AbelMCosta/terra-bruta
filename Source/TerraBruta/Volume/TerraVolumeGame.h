// The test area of the diggable volume: its own game mode, a walking digger and a plain display.
//   UnrealEditor TerraBruta.uproject "/Engine/Maps/Entry?game=/Script/TerraBruta.TerraVolumeGameMode" -game
// The simulation of the main game is never started here.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "Volume/VolumeField.h"
#include "TerraVolumeGame.generated.h"

class ATerraEnvironment;
class ATerraVolumeActor;
class UCameraComponent;
class USpotLightComponent;
class UInputAction;
class UInputMappingContext;
struct FInputActionValue;

UCLASS()
class TERRABRUTA_API ATerraVolumeGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ATerraVolumeGameMode();
    virtual void StartPlay() override;
    virtual void RestartPlayer(AController* Player) override;
    static ATerraVolumeActor* Volume(const UWorld* World);

private:
    UPROPERTY() TObjectPtr<ATerraVolumeActor> Ground;
    UPROPERTY() TObjectPtr<ATerraEnvironment> Sky;
};

UCLASS()
class TERRABRUTA_API ATerraVolumeDigger : public ACharacter
{
    GENERATED_BODY()
public:
    ATerraVolumeDigger();
    virtual void Tick(float Dt) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;

    int32 Tool = 0;
    terra::SoilLoad Carried;
    terra::VolumeDig LastDig;

    void Dig();
    void Dump();
    void Ram();
    bool Aim(terra::TerrainHit& Hit) const;   // on the field, within the reach of the tool
    void Say(const FString& Text);
    static void MakeLamp(USpotLightComponent& Lamp);
    FString Said;
    double SaidUntil = 0.0;

private:
    void OnMove(const FInputActionValue& V);
    void OnLook(const FInputActionValue& V);
    void SaveNow();
    void LoadNow();

    UPROPERTY() TObjectPtr<UCameraComponent> Eye;
    UPROPERTY() TObjectPtr<USpotLightComponent> Lamp;
    UPROPERTY(Transient) TObjectPtr<UInputMappingContext> Keys;
    UPROPERTY(Transient) TArray<TObjectPtr<UInputAction>> Actions;
    bool bDigging = false, bDumping = false, bRamming = false;
    double NextUse = 0.0;
};

UCLASS()
class TERRABRUTA_API ATerraVolumeHud : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;

private:
    float Line(const FString& Text, float X, float Y, const FLinearColor& Color, float Scale = 1.f);
    float FrameMs = 16.f;
};