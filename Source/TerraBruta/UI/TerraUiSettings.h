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
    UPROPERTY(config) float Volume = 0.8f;           // 0..1, over all of the following
    UPROPERTY(config) float MachineVolume = 1.f;     // 0..1, squared where it is used, like all volumes
    UPROPERTY(config) float SoilVolume = 1.f;        // soil and steps
    UPROPERTY(config) float WorldVolume = 1.f;       // water, wind, rain
    UPROPERTY(config) float MenuVolume = 1.f;
    UPROPERTY(config) float Brightness = 1.f;        // 0.5..1.5, 1 = as made
    UPROPERTY(config) float HudScale = 1.f;          // 0.7..1.4
    UPROPERTY(config) bool bImperial = false;
    UPROPERTY(config) bool bFirstStepsDone = false;  // the guide for a new player was followed or hidden
    UPROPERTY(config) TArray<FString> Keys;          // changed keys as "Id=Key" (UI/TerraKeys.h)
    UPROPERTY(config) TArray<FString> Devices;       // steering wheel and joysticks (Input/TerraWheel.h)
    UPROPERTY(config) float WheelForce = 0.6f;       // 0..1
    UPROPERTY(config) float WheelCurve = 1.f;        // 1..3, power: finer steering near the middle
    UPROPERTY(config) FString Language;              // code from TerraLanguage; empty = not chosen yet
};
