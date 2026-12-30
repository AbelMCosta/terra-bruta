// The sounds of soil, steps, water, weather and menus, synthesised. Plain DSP without engine objects, so that the
// check can render every sound offline. The game thread sets targets and queues hits; Render runs on the audio thread
// and neither allocates nor locks.
#pragma once

#include "CoreMinimal.h"
#include "ITerrain.h"
#include <atomic>

namespace TerraSound
{
constexpr int32 Rate = 48000;
constexpr float Ceiling = 0.5f; // the machines have the other half of the range

enum class EBus : uint8 { Soil, World, Menu, Count };

// A sound that goes on: noise shaped by its material. All levels 0..1.
struct FBed
{
    enum EParam : uint8 { Gain, Pan, Cut, Rumble, RumbleHz, Band, BandHz, BandDamp, Grit, GritRate, GritHz, GritDamp, Rough, RoughHz, Babble, BabbleRate, BabbleHz, Count };
    float V[Count] = { 0.f, 0.f, 16000.f, 0.f, 100.f, 0.f, 800.f, 1.4f, 0.f, 100.f, 2000.f, 0.5f, 0.f, 4.f, 0.f, 20.f, 900.f };
    float& operator[](EParam P) { return V[P]; }
    float operator[](EParam P) const { return V[P]; }
};
enum EVoice : uint8 { Cut0, Cut1, Landing, Dumping, Stream, Wading, Wind, Rain, VoiceCount };

// A sound that ends by itself: a step, a thud, a splash, a click.
struct FHit
{
    EBus Bus = EBus::Soil;
    float Gain = 1.f, Pan = 0.f, Cut = 16000.f, Delay = 0.f;     // Hz, s
    float Attack = 0.003f, Decay = 0.05f;                       // s
    float Body = 0.f, BodyHz = 500.f, Slide = 1.f, Damp = 1.4f; // noise band; Slide: its pitch at the end, times
    float Grit = 0.f, GritRate = 0.f, GritHz = 3000.f;          // single grains, per second
    float Thump = 0.f, ThumpHz = 70.f;                          // low blow
};

// What the ground is for a boot.
enum class EGround : uint8 { Grass, Earth, Sand, Clay, Gravel, Mud, Rock, Water, Count };
EGround GroundOf(const terra::TerrainSample& S);
FHit StepOn(EGround Ground, float Wet, float Speed);
FHit Thud(terra::ESoil Soil, float Moisture, float Litres, float Fall);
FHit Splash(float Size);
FHit Click();
FBed Cutting(terra::ESoil Soil, float Moisture, float Force, float Speed); // Force 0..1, m/s
FBed Pouring(terra::ESoil Soil, float Moisture, float Flow, float Fall);   // m3/s, m/s
FBed Running(float Flow, float Speed);                                     // 0..1, m/s
FBed Wade(float Depth, float Speed);                                       // m, m/s
FBed Blowing(float Strength, bool bInside);                                // 0..1
FBed Raining(float MmPerHour, bool bInside);

class FMix
{
public:
    FMix();
    // Game thread.
    void Set(EVoice Voice, const FBed& Bed);
    bool Play(const FHit& Hit); // false: the queue is full, nothing is lost but one sound
    void SetBus(EBus Bus, float Gain) { BusGoal[int32(Bus)].store(Gain, std::memory_order_relaxed); }
    // Audio thread: interleaved stereo.
    void Render(int16* Out, int32 Frames);
    void Render(float* Out, int32 Frames);
    float Level() { return Loud.exchange(0.f, std::memory_order_relaxed); }     // highest sample since the last call
    uint32 Blocks() const { return Rendered.load(std::memory_order_relaxed); }

private:
    struct FNoise { uint32 S = 0x9E3779B9u; float Next() { S ^= S << 13; S ^= S >> 17; S ^= S << 5; return float(int32(S)) * (1.f / 2147483648.f); } float Unit() { return 0.5f + 0.5f * Next(); } };
    struct FFilter // two-pole, stable at every pitch
    {
        float G = 0.1f, K = 1.f, H = 1.f, S1 = 0.f, S2 = 0.f;
        void Tune(float Hz, float Damp);
        float Band(float X) { const float Hp = (X - (K + G) * S1 - S2) * H, Bp = G * Hp + S1; S1 = G * Hp + Bp; const float Lp = G * Bp + S2; S2 = G * Bp + Lp; return Bp; }
    };
    // Moving water: noise in bands that swell, sink and change pitch each for itself, different in the two ears. No tones.
    struct FBabble { FFilter F; float Env = 0.2f, Goal = 0.2f, Pitch = 1.f, PitchGoal = 1.f; };
    static constexpr int32 Bands = 6;
    struct FBedState
    {
        float P[FBed::Count];
        float Low1 = 0.f, Low2 = 0.f, OutL = 0.f, OutR = 0.f, Mod = 0.5f, ModGoal = 0.5f, Clock = 0.f, L = 0.f, R = 0.f;
        FFilter Body, Grain[6];
        float GrainScale[6] = {};
        FBabble Babble[2][Bands];
        int32 NextGrain = 0;
        bool bAwake = false;
    };
    struct FHitState
    {
        FHit H;
        FFilter Body, Grain[2];
        float GrainScale[2] = {};
        float Time = 0.f, Env = 0.f, Phase = 0.f, Out = 0.f, L = 0.f, R = 0.f, BodyScale = 1.f;
        int32 NextGrain = 0;
        bool bBusy = false;
    };
    static constexpr int32 Block = 64, HitVoices = 20, QueueSize = 64;
    void Beds(float* Out, int32 Frames);
    void Hits(float* Out, int32 Frames);

    std::atomic<float> Goal[VoiceCount][FBed::Count];
    std::atomic<float> BusGoal[int32(EBus::Count)];
    std::atomic<float> Loud{0.f};
    std::atomic<uint32> Rendered{0};
    FHit Queue[QueueSize];
    std::atomic<uint32> Head{0}, Tail{0};   // written by the game thread / by the audio thread
    FBedState Bed[VoiceCount];
    FHitState Hit[HitVoices];
    float BusNow[int32(EBus::Count)] = {};
    float Peak = 0.f;
    FNoise Noise;
};
}