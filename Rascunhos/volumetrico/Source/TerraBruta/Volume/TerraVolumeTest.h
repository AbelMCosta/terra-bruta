// -TerraVolumeTest=<folder>: digs, tunnels, pours and presses in the test area by itself, checks that seen, touched and
// stored ground agree and that nobody falls through, takes pictures and exits. Lines start with TERRA_VOLUME.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TerraVolumeTest.generated.h"

class ACameraActor;
class ATerraVolumeActor;
class ATerraVolumeDigger;
class UProceduralMeshComponent;
class UStaticMeshComponent;

UCLASS()
class ATerraVolumeTest : public AActor
{
    GENERATED_BODY()
public:
    ATerraVolumeTest();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;

private:
    enum class EPhase : uint8 { Settle, Site, Storm, Rim, Pour, Save, Views, Leave, Done };
    void Next(EPhase To);
    void Check(bool bOk, const FString& What);
    void Compare(int32 Rays);
    void Explain(const FVector& From, const FVector& Dir) const;
    void Watch();
    void Walk();
    void DropBalls(const FVector& Around, int32 Count);
    void DigSite();
    void CompareWithProcedural();
    bool TickViews();
    void Report(const TCHAR* Name, TArray<float> Values) const;

    UPROPERTY() TObjectPtr<ATerraVolumeActor> Volume;
    UPROPERTY() TObjectPtr<ATerraVolumeDigger> Digger;
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<class USpotLightComponent> Lamp;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Balls;
    FString Folder;
    FRandomStream Random{20261227};
    EPhase Phase = EPhase::Settle;
    int32 RaysPerSwap = 24;       // -TerraVolumeRays=, more to look for rare holes
    double Began = 0.0;
    int32 Frame = 0, Shot = 0, ShotStep = 0, Failures = 0;
    int32 Digs = 0, Pours = 0, Presses = 0;
    int32 Rays = 0, Holes = 0, Swaps = 0;
    double RayWorst = 0.0, RaySum = 0.0;
    int32 WalkerDeep = 0, BallDeep = 0, WalkerFrames = 0, BallFrames = 0;
    double WalkerLowest = 1e9, BallLowest = 1e9;
    int32 RescuesDry = 0;
    double Mass = 0.0;
    TArray<float> FrameMs, IdleMs;
};