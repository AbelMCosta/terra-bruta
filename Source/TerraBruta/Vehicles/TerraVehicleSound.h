// Engine, hydraulics, tracks, digging and impacts synthesised at run time; no audio assets.
#pragma once

#include "CoreMinimal.h"
#include "TerraTypes.h"
#include <atomic>
#include "TerraVehicleSound.generated.h"

class USoundWaveProcedural;

// Shared between the game thread (Set) and the audio thread (Render).
struct FTerraSynth
{
    std::atomic<float> TRpm{0.f}, TLoad{0.f}, THyd{0.f}, TSpeed{0.f}, TDig{0.f}, THit{0.f}, TSoft{0.f}, TVol{0.8f}, Level{0.f};
    float Cylinders = 6.f, Bright = 0.12f, LinkPitch = 0.f;
    void Render(int16* Out, int32 NumSamples);

private:
    float Rpm = 0.f, Load = 0.f, Hyd = 0.f, Speed = 0.f, Dig = 0.f, Hit = 0.f, Gain = 0.f;
    float Fire = 0.f, Crank = 0.f, Whine = 0.f, HitEnv = 0.f, HitPhase = 0.f;
    float Pulse = 0.f, Low = 0.f, Low2 = 0.f, NoiseLow = 0.f, DigLow = 0.f, FireGain = 1.f;
    // Tracks: every shoe lands with a short burst of noise through two broad, damped filters, never the same twice.
    struct FLanding { float Env = 0.f, Fall = 0.f, Cut = 0.1f, Damp = 1.f, Band = 0.f, Low = 0.f; };
    FLanding Landings[3];
    int32 NextLanding = 0;
    float Link = 0.f, LinkNext = 1.f, Soft = 0.f, Roll = 0.f, Roll2 = 0.f, Squeak = 0.f, SqueakGoal = 0.f;
    float Vol = 0.f;
    uint32 Seed = 0x2545F491u;
};

UCLASS()
class UTerraVehicleSound : public UObject
{
    GENERATED_BODY()
public:
    void Setup(ETerraVehicle Type);
    // Every frame. Rpm 0 = engine off.
    void Update(float Rpm, float Load, float Hydraulics, float Speed, float Digging, float Impact, float SoftGround, float Volume);
    void Mute() { if (Synth) { Synth->TVol.store(0.f, std::memory_order_relaxed); } } // fades out; the next Update brings it back
    bool IsSilent() const { return !Synth || Synth->Level.load(std::memory_order_relaxed) < 0.001f; }

    UPROPERTY() TObjectPtr<USoundWaveProcedural> Wave;

private:
    TSharedPtr<FTerraSynth, ESPMode::ThreadSafe> Synth;
};
