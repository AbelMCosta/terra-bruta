// -TerraBreach=<folder>: builds the dam and lake of Tests/test_breach.cpp near the depot, digs the notch and takes pictures of
// the breach from two cameras at 20, 60, 120 and 240 s, with GPU times, then exits. The clock is fixed at 60 steps a second:
// between the pictures the picture is not drawn, which only saves time. -TerraBreachSoil=<ESoil> takes another soil,
// -TerraBreachUntil=<s> stops earlier. -TerraBreachView first measures two views of the untouched map.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Terrain/TerrainView.h"
#include "TerraBreachScene.generated.h"

class ACameraActor;

UCLASS()
class TERRABRUTA_API UTerraBreachScene : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickableWhenPaused() const override { return true; } // the title screen pauses

private:
    void Prepare();
    bool FindPlace();
    terra::Vec3 At(float U, float V) const;   // U m below the dam, V m across; on the ground
    void Aim(const terra::Vec3& Eye, const terra::Vec3& Target);
    void Look(int32 View);
    void Shoot(const FString& Name) const;
    void Draw(bool bOn) const;

    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    terra::DamPlan Plan;
    TArray<float> Gpu, Game;
    FString Folder;
    float Settle = 0.f, Before = 0.f, Until = 240.f;
    int32 Frame = -1, Next = 0;
    bool bViews = false, bDone = false;
};