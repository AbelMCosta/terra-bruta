// What the axes and buttons of steering wheels and joysticks do. Axes drive the machines directly; a button presses the key
// that its action has on the keyboard, so everything that listens to the keys works with it. Saved in UTerraUiSettings::Devices.
#pragma once

#include "CoreMinimal.h"
#include "Input/TerraDevices.h"
#include "InputCoreTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "UI/TerraKeys.h"
#include "TerraWheel.generated.h"

class APlayerController;

enum class ETerraAxis : uint8 { Steer, Gas, Brake, LeverA, LeverB, LeverC, LeverD, Count }; // levers: the same as the pairs of tool keys

namespace TerraWheel
{
// Buttons: the actions of ETerraKey and, after them, two of their own.
constexpr int32 ReverseSwitch = int32(ETerraKey::Count), ReverseHeld = ReverseSwitch + 1, Buttons = ReverseSwitch + 2;

struct FAxis { FString Device; int32 Axis = INDEX_NONE; float Rest = 0.f, Full = 1.f; bool IsSet() const { return Axis != INDEX_NONE; } };
struct FButton { FString Device; int32 Button = INDEX_NONE; bool IsSet() const { return Button != INDEX_NONE; } };

const FAxis& Get(ETerraAxis A);
const FButton& GetButton(int32 B);
void Set(ETerraAxis A, const FAxis& To);        // an empty one clears it
void SetButton(int32 B, const FButton& To);     // taken away from the action that had it
void Reset();                                   // what the connected devices start with

FText Name(ETerraAxis A);
FText Ask(ETerraAxis A);                        // which way to move it
FText ButtonName(int32 B);
FText Where(const FString& Device, const FText& Part);
FText Where(const FAxis& A);
FText Where(const FButton& B);

float Value(ETerraAxis A);                      // -1..1, pedals 0..1; 0 while nothing is connected
bool Reversing();
void Listen();                                  // called each frame by the page that sets the buttons: they press no keys meanwhile
// The machine that is driven, each frame: what its driver feels in the wheel.
void Drive(float Speed, float RollRate, bool bTracked);
}

UCLASS()
class UTerraWheelSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraWheelSubsystem, STATGROUP_Tickables); }

private:
    void Press(APlayerController& PC, int32 B, bool bDown);

    bool bWas[TerraWheel::Buttons] = {};
    FKey Sent[TerraWheel::Buttons];    // the key that is down because of this button
    bool bToMenu[TerraWheel::Buttons] = {};
    TSet<FString> Greeted;
};