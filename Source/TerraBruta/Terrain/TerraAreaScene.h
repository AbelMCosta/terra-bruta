// -TerraAreaShots=<folder>: every digging area from the height of a machine, then the same trench dug in it. Two PNGs each,
// then exits. -TerraAreaOnly=<number> takes just one, counted from 0.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ITerrain.h"
#include "TerraAreaScene.generated.h"

class ACameraActor;

UCLASS()
class TERRABRUTA_API UTerraAreaScene : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses

private:
    void Prepare();
    void Dig(float From, float To);
    void Aim(const terra::Vec3& Eye, const terra::Vec3& At);
    void Shoot(const TCHAR* What) const;

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    TArray<terra::MapPoi> Areas;
    TArray<float> Frames, Gpu;
    terra::Vec3 Start;                     // of the trench, on the ground
    FString Folder;
    float Settle = 0.f, Time = 0.f;
    int32 Index = 0;
    bool bDone = false;
};
