// -TerraGrainShots=<folder>: a blade and a bucket dig for real, with grains or without (-TerraNoGrains), so
// that both can be compared. A PNG every 0.3 s, or with -TerraGrainTimes frame times only. Then exits.
// With -TerraGrainSoils instead: 1.2 m3 of each kind of soil, dry and wet, poured from 2 m, two PNGs each.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "ITerrain.h"
#include "TerraGrainScene.generated.h"

class ACameraActor;
class UStaticMeshComponent;

UCLASS()
class TERRABRUTA_API UTerraGrainScene : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses

private:
    struct FRig { terra::Transform Blade, Bucket; };
    void Prepare();
    FRig Pose(float At) const;
    float Line(float X) const;             // untouched ground along the path
    void Work(const FRig& A, const FRig& B);
    void Look(float At, const FRig& R);
    void Report(const TCHAR* Phase);
    void TickSoils(float Dt);

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Parts;
    TArray<float> Ground;
    TArray<float> Total, Game, Render, Gpu, Solve, Wait, Begin, Drawing, Preparing;
    int32 MostGrains = 0, MostDrawn = 0;
    terra::Vec3 Base;
    terra::SoilLoad Load;                  // in the bucket, without grains
    FString Folder;
    float Time = -1.f, NextShot = 0.f, Settle = 0.f;
    int32 Phase = 0, Shot = 0;
    bool bTimes = false, bSoils = false;
};