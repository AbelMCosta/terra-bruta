// -TerraKeysTest=<folder>: changes keys on the real page with real key events and plays with them. The first run leaves the
// changed keys saved; the second finds them, puts the original ones back and checks that nothing is left in the file.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TerraKeysCheck.generated.h"

UCLASS()
class UTerraKeysCheck : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTerraKeysCheck, STATGROUP_Tickables); }

private:
    void Expect(bool bOk, const TCHAR* What);
    void Finish();

    FString Folder;
    int32 Step = 0, Bad = 0;
    double Since = 0.0;
    bool bSecond = false;
};