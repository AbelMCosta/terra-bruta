// Listens to the game and drives the synthesised sounds of soil, steps, water, weather and menus. Reads only what the
// simulation already publishes and changes nothing in it. All of it plays as one stereo voice.
#pragma once

#include "CoreMinimal.h"
#include "Audio/TerraSoundMix.h"
#include "Subsystems/WorldSubsystem.h"
#include "Terrain/TerrainView.h"
#include "TerraTypes.h"
#include "TerraSoundscape.generated.h"

class ATerraVehicleActor;
class UAudioComponent;
class UPoseableMeshComponent;
class UTerraLiveWave;
class UTerraWorldSubsystem;

namespace TerraSound
{
void PlayClick(); // menus: a button was pressed or a choice changed
void RunCheck(const FString& Folder); // renders every sound to a file and measures it (TerraSoundCheck.cpp)
}

UCLASS()
class TERRABRUTA_API UTerraSoundscape : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
    virtual void OnWorldBeginPlay(UWorld& InWorld) override;
    virtual void Deinitialize() override;
    virtual void Tick(float DeltaTime) override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;

    TerraSound::FMix* Mix() const { return Shared.Get(); }

private:
    // What a machine was doing in the last frame.
    struct FMachine
    {
        TWeakObjectPtr<ATerraVehicleActor> Actor;
        FVector Edge = FVector::ZeroVector;
        float Carried = 0.f, Speed = 0.f, Flow = 0.f;
        terra::ESoil Soil = terra::ESoil::Topsoil;
        float Moisture = 0.f;
        bool bKnown = false;
    };
    // The loudest of several candidates for one voice.
    struct FBest { float Gain = 0.f; TerraSound::FBed Bed; };

    void Listen();
    void Machines(float Dt);
    void Grains(float Dt);
    void Feet(float Dt);
    void Water(float Dt);
    void Weather();
    void Step(const FVector& At, float Speed, float Loud);
    // Falls off with distance to nothing at Far cm; the high tones go first. Placed left or right of the listener.
    float Reach(const FVector& At, float Far, float& Pan, float& Cut) const;
    void Set(TerraSound::EVoice Voice, const TerraSound::FBed& Bed) { Shared->Set(Voice, Bed); Heard[Voice] = FMath::Max(Heard[Voice], Bed[TerraSound::FBed::Gain]); }
    void Report();
    void Act(); // -TerraSoundWalk=<folder>: walks, runs, jumps, rains and opens the settings, for the log and pictures (TerraSoundCheck.cpp)

    UPROPERTY() TObjectPtr<UTerraLiveWave> Wave;
    UPROPERTY() TObjectPtr<UAudioComponent> Player;
    UPROPERTY() TObjectPtr<UTerraWorldSubsystem> World;
    TSharedPtr<TerraSound::FMix, ESPMode::ThreadSafe> Shared;

    FVector Ear = FVector::ZeroVector, EarRight = FVector::RightVector;
    bool bInside = false;
    TArray<FMachine> Known;
    float GrainFlow = 0.f, GrainFall = 0.f, GrainWet = 0.f, ThudWait = 0.f;
    FVector GrainAt = FVector::ZeroVector;
    terra::ESoil GrainSoil = terra::ESoil::Topsoil;

    TWeakObjectPtr<APawn> Walker;
    TWeakObjectPtr<UPoseableMeshComponent> Body;
    FVector WalkerAt = FVector::ZeroVector, FootAt[2] = { FVector::ZeroVector, FVector::ZeroVector };
    float FootWait[2] = {}, Walked = 0.f, FallSpeed = 0.f, WadeDepth = 0.f, WadeSpeed = 0.f;
    bool bDown[2] = { true, true };
    int32 NextFoot = 0;

    TArray<terra::TerrainVertex> Patch;
    float WaterWait = 0.f, WaterFlow = 0.f, WaterSpeed = 0.f;
    FVector WaterAt = FVector::ZeroVector;
    float Lowest = 0.f, Highest = 1.f;

    // Measurements for the log (-TerraSoundLog).
    double Spent = 0.0, Worst = 0.0, Took[6] = {}; // ms; by part: listener, machines, grains, feet, water, weather
    int32 Frames = 0, Steps = 0, Thuds = 0;
    float Heard[TerraSound::VoiceCount] = {};
    float LogWait = 0.f;
    bool bLog = false;
    FString ActFolder;
    int32 ActStep = -1;
    double ActTime = 0.0;
    FVector ActFrom = FVector::ZeroVector;
};