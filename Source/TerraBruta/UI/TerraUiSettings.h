// Player preferences that UGameUserSettings does not cover. Saved in GameUserSettings.ini.
// Camera and input code read these through UTerraUiSettings::Get().
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TerraUiSettings.generated.h"

UCLASS(config = GameUserSettings)
class TERRABRUTA_API UTerraUiSettings : public UObject
{
    GENERATED_BODY()
public:
    static const UTerraUiSettings& Get() { return *GetDefault<UTerraUiSettings>(); }

    UPROPERTY(config) float FieldOfView = 90.f;      // degrees, horizontal
    UPROPERTY(config) float LookSensitivity = 1.f;   // multiplier, 0.2..3
    UPROPERTY(config) bool bInvertY = false;
    UPROPERTY(config) float Volume = 0.8f;           // 0..1
    UPROPERTY(config) float HudScale = 1.f;          // 0.7..1.4
    UPROPERTY(config) bool bImperial = false;
    UPROPERTY(config) FString Language;              // code from TerraLanguage; empty = not chosen yet
};
