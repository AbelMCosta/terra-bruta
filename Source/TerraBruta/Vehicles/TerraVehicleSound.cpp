#include "Vehicles/TerraVehicleSound.h"

#include "Sound/SoundWaveProcedural.h"

namespace TerraSynth
{
constexpr int32 Rate = 44100;
}

void UTerraVehicleSound::Setup(ETerraVehicle Type)
{
    const bool bBike = Type == ETerraVehicle::DirtBike;
    Synth = MakeShared<FTerraSynth, ESPMode::ThreadSafe>();
    Synth->Cylinders = bBike ? 1.f : (Type == ETerraVehicle::Compactor ? 4.f : 6.f);
    Synth->Bright = bBike ? 0.38f : 0.11f;
    Synth->LinkPitch = Type == ETerraVehicle::Dozer ? 0.203f : (Type == ETerraVehicle::Excavator ? 0.19f : 0.f);
    Wave = NewObject<USoundWaveProcedural>(this);
    Wave->SetSampleRate(TerraSynth::Rate);
    Wave->NumChannels = 1;
    Wave->Duration = INDEFINITELY_LOOPING_DURATION;
    Wave->SoundGroup = SOUNDGROUP_Effects;
    Wave->bLooping = false;
    // Called on the audio thread when the queue runs dry. The lambda shares the synth, so it outlives this object.
    Wave->OnSoundWaveProceduralUnderflow.BindLambda([Shared = Synth](USoundWaveProcedural* W, int32 Needed)
    {
        const int32 N = FMath::Clamp(Needed, 256, 4096);
        TArray<int16, TInlineAllocator<4096>> Buffer;
        Buffer.SetNumUninitialized(N);
        Shared->Render(Buffer.GetData(), N);
        W->QueueAudio(reinterpret_cast<const uint8*>(Buffer.GetData()), N * int32(sizeof(int16)));
    });
}
void UTerraVehicleSound::Update(float InRpm, float InLoad, float InHyd, float InSpeed, float InDig, float InHit, float InSoft, float InVolume)
{
    if (!Synth) { return; }
    Synth->TRpm.store(InRpm, std::memory_order_relaxed);
    Synth->TLoad.store(FMath::Clamp(InLoad, 0.f, 1.f), std::memory_order_relaxed);
    Synth->THyd.store(FMath::Clamp(InHyd, 0.f, 1.f), std::memory_order_relaxed);
    Synth->TSpeed.store(FMath::Abs(InSpeed), std::memory_order_relaxed);
    Synth->TDig.store(InDig, std::memory_order_relaxed);
    Synth->THit.store(InHit, std::memory_order_relaxed);
    Synth->TSoft.store(FMath::Clamp(InSoft, 0.f, 1.f), std::memory_order_relaxed);
    Synth->TVol.store(InVolume, std::memory_order_relaxed);
}

void FTerraSynth::Render(int16* Out, int32 NumSamples)
{
    const float GoalRpm = TRpm.load(std::memory_order_relaxed), GoalLoad = TLoad.load(std::memory_order_relaxed), GoalHyd = THyd.load(std::memory_order_relaxed);
    const float GoalSpeed = TSpeed.load(std::memory_order_relaxed), GoalDig = TDig.load(std::memory_order_relaxed), NewHit = THit.load(std::memory_order_relaxed), GoalSoft = TSoft.load(std::memory_order_relaxed), Vol = TVol.load(std::memory_order_relaxed);
    if (NewHit > Hit + 0.05f) { HitEnv = FMath::Max(HitEnv, NewHit); }
    Hit = NewHit;
    constexpr float Dt = 1.f / float(TerraSynth::Rate);
    constexpr float Slow = 0.0006f; // about 40 ms: no zipper noise between frames
    const bool bOn = GoalRpm > 50.f;
    for (int32 I = 0; I < NumSamples; ++I)
    {
        Rpm += ((bOn ? GoalRpm : Rpm) - Rpm) * Slow;
        Load += (GoalLoad - Load) * Slow;
        Hyd += (GoalHyd - Hyd) * Slow;
        Speed += (GoalSpeed - Speed) * Slow;
        Dig += (GoalDig - Dig) * Slow;
        Soft += (GoalSoft - Soft) * Slow;
        Gain += ((bOn ? 1.f : 0.f) - Gain) * 0.00012f;
        Seed ^= Seed << 13; Seed ^= Seed >> 17; Seed ^= Seed << 5;
        const float Noise = float(int32(Seed)) * (1.f / 2147483648.f);

        // Combustion: one decaying pulse per firing, slightly uneven, over crank order rumble.
        const float Rev = Rpm / 60.f;
        Fire += Rev * Cylinders * 0.5f * Dt;
        if (Fire >= 1.f)
        {
            Fire -= 1.f;
            FireGain = 1.f + 0.16f * Noise;
            Pulse += FireGain * (0.45f + 0.75f * Load);
        }
        Pulse *= 1.f - Rev * Cylinders * 2.6f * Dt;
        Crank = FMath::Frac(Crank + Rev * 0.5f * Dt);
        const float Rumble = 0.14f * FMath::Sin(2.f * UE_PI * 2.f * Crank) + 0.09f * FMath::Sin(2.f * UE_PI * 3.f * Crank);
        NoiseLow += (Noise - NoiseLow) * 0.22f;
        const float Raw = Pulse * (0.85f + 0.55f * NoiseLow) - 0.38f + Rumble;
        Low += (Raw - Low) * (Bright * (0.6f + 0.8f * Load));
        Low2 += (Low - Low2) * 0.004f; // removes the slow offset
        float Mix = (Low - Low2) * (0.55f + 0.35f * Load) + NoiseLow * 0.035f * (Rpm / 2000.f); // plus fan and intake

        // Pump whine follows engine speed and pressure.
        Whine = FMath::Frac(Whine + Rev * 9.f * Dt);
        const float Wh = 2.f * UE_PI * Whine;
        Mix += Hyd * Hyd * 0.05f * (FMath::Sin(Wh) + 0.5f * FMath::Sin(2.f * Wh) + 0.25f * FMath::Sin(3.f * Wh));

        // Steel tracks: a low rumble of rollers over the chain, and shoes that land unevenly, dull on soft ground.
        if (LinkPitch > 0.f && Speed > 0.02f)
        {
            const auto Chance = [this] { Seed ^= Seed << 13; Seed ^= Seed >> 17; Seed ^= Seed << 5; return float(Seed) * (1.f / 4294967296.f); };
            const float Pace = FMath::Min(1.f, Speed * 0.6f);
            Link += Speed / LinkPitch * Dt;
            if (Link >= LinkNext)
            {
                Link -= LinkNext;
                LinkNext = 0.45f + 1.1f * Chance(); // the two tracks and the slack of the chain: no steady beat
                FLanding& L = Landings[NextLanding = (NextLanding + 1) % 3];
                const float Weight = Chance();
                L.Env = (0.25f + 0.75f * Weight * Weight) * (0.35f + 0.65f * Pace) * (1.f - 0.8f * Soft);
                L.Fall = (22.f + 40.f * Chance()) * Dt;
                // Middle of the noise band: 170 to 750 Hz, lower on soft ground; damped so much that no pitch is left.
                L.Cut = 2.f * UE_PI * (170.f + 580.f * Chance() * (1.f - 0.65f * Soft)) * Dt;
                L.Damp = 0.95f + 0.5f * Chance();
                SqueakGoal = 0.35f + 0.65f * Chance();
            }
            float Steel = 0.f;
            for (FLanding& L : Landings)
            {
                const float High = Noise * L.Env - L.Low - L.Damp * L.Band;
                L.Band += L.Cut * High;
                L.Low += L.Cut * L.Band;
                L.Env -= L.Env * L.Fall;
                Steel += L.Band;
            }
            Roll += (Noise - Roll) * 0.020f;    // below about 140 Hz
            Roll2 += (Roll - Roll2) * 0.0035f;  // above about 25 Hz
            Squeak += (SqueakGoal - Squeak) * 0.0004f;
            Mix += 0.55f * Steel + (Roll - Roll2) * Squeak * Pace * (0.9f - 0.3f * Soft);
        }        // Soil grinding on the edge, and blows on the body.
        DigLow += (Noise - DigLow) * 0.045f;
        Mix += Dig * DigLow * 0.9f;
        HitEnv *= 1.f - 9.f * Dt;
        HitPhase = FMath::Frac(HitPhase + 74.f * Dt);
        Mix += HitEnv * (0.55f * FMath::Sin(2.f * UE_PI * HitPhase) + 0.35f * NoiseLow);

        const float V = Mix * Gain * Vol * 1.25f;
        Out[I] = int16(FMath::Clamp(V / (1.f + FMath::Abs(V) * 0.6f), -1.f, 1.f) * 32000.f); // soft limit
    }
    Level.store(Gain, std::memory_order_relaxed);
}
