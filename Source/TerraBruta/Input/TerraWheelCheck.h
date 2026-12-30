// -TerraWheelTest=<folder>: a pretended steering wheel and joystick are set up on the real page and drive a real machine.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraWheelCheck.generated.h"

UCLASS()
class UTerraWheelCheck : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraWheelCheck, STATGROUP_Tickables); }

private:
    void Expect(bool bOk, const FString& What);

    FString Folder;
    int32 Step = 0, Bad = 0;
    double Since = 0.0;
    float Yaw = 0.f;
};