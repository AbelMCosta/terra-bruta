#include "Audio/TerraSoundMix.h"

namespace TerraSound
{
namespace
{
constexpr float Dt = 1.f / float(Rate);
constexpr EBus BusOf[VoiceCount] = { EBus::Soil, EBus::Soil, EBus::Soil, EBus::Soil, EBus::World, EBus::World, EBus::World, EBus::World };
constexpr float NoiseRms = 0.577f; // of white noise between -1 and 1
float Pole(float Hz) { return FMath::Min(1.f, 1.f - FMath::Exp(-2.f * UE_PI * Hz * Dt)); }
// Brings band-limited noise back to the strength it had before the filter.
float BandScale(float Hz, float Damp) { return Damp * 0.33f / NoiseRms * FMath::Sqrt(0.5f * Rate / FMath::Max(30.f, 1.57f * Hz * Damp)); }
void Place(float Pan, float& L, float& R)
{
    const float A = (FMath::Clamp(Pan, -1.f, 1.f) + 1.f) * UE_PI * 0.25f;
    L = FMath::Cos(A);
    R = FMath::Sin(A);
}
}

FMix::FMix()
{
    const FBed Rest;
    for (int32 V = 0; V < VoiceCount; ++V)
    {
        for (int32 P = 0; P < FBed::Count; ++P)
        {
            Goal[V][P].store(Rest.V[P], std::memory_order_relaxed);
            Bed[V].P[P] = Rest.V[P];
        }
    }
    for (int32 B = 0; B < int32(EBus::Count); ++B) { BusGoal[B].store(1.f, std::memory_order_relaxed); }
}

void FMix::FFilter::Tune(float Hz, float Damp)
{
    G = FMath::Tan(UE_PI * FMath::Clamp(Hz, 20.f, 0.42f * Rate) * Dt);
    K = FMath::Clamp(Damp, 0.05f, 2.f);
    H = 1.f / (1.f + G * (G + K));
}

void FMix::Set(EVoice Voice, const FBed& B)
{
    for (int32 P = 0; P < FBed::Count; ++P)
    {
        if (B.V[FBed::Gain] <= 0.f && P != FBed::Gain) { break; } // fading out: it keeps its colour
        Goal[Voice][P].store(B.V[P], std::memory_order_relaxed);
    }
}

bool FMix::Play(const FHit& H)
{
    const uint32 At = Head.load(std::memory_order_relaxed);
    if (At - Tail.load(std::memory_order_acquire) >= QueueSize) { return false; }
    Queue[At % QueueSize] = H;
    Head.store(At + 1, std::memory_order_release);
    return true;
}

void FMix::Beds(float* Out, int32 Frames)
{
    for (int32 V = 0; V < VoiceCount; ++V)
    {
        FBedState& B = Bed[V];
        const float Want = Goal[V][FBed::Gain].load(std::memory_order_relaxed);
        if (!B.bAwake)
        {
            if (Want <= 0.f) { continue; }
            B.bAwake = true;
            for (int32 P = 1; P < FBed::Count; ++P) { B.P[P] = Goal[V][P].load(std::memory_order_relaxed); } // only the gain glides from silence
            Place(B.P[FBed::Pan], B.L, B.R);
        }
        const float Was = B.P[FBed::Gain];
        for (int32 P = 0; P < FBed::Count; ++P) { B.P[P] += (Goal[V][P].load(std::memory_order_relaxed) - B.P[P]) * 0.022f; } // about 60 ms
        const float Now = B.P[FBed::Gain];
        if (Want <= 0.f && Now < 2.e-5f) { B.P[FBed::Gain] = 0.f; B.bAwake = false; B.Out = 0.f; continue; }

        const float LowA = Pole(B.P[FBed::RumbleHz]), LowScale = 0.33f / NoiseRms * FMath::Sqrt(4.f / LowA), CutA = Pole(B.P[FBed::Cut]);
        B.Body.Tune(B.P[FBed::BandHz] * (0.75f + 0.5f * B.Mod), B.P[FBed::BandDamp]);
        const float BodyScale = BandScale(B.P[FBed::BandHz], B.Body.K);
        const float GrainOdds = B.P[FBed::GritRate] * Dt, DropOdds = B.P[FBed::BubbleRate] * Dt;
        const float ModStep = B.P[FBed::RoughHz] * Dt, ModA = FMath::Min(1.f, 3.f * B.P[FBed::RoughHz] * Dt);
        const float Rumble = B.P[FBed::Rumble] * LowScale, Band = B.P[FBed::Band] * BodyScale, Grit = B.P[FBed::Grit], Bubble = B.P[FBed::Bubble], Rough = B.P[FBed::Rough];
        float L, R;
        Place(B.P[FBed::Pan], L, R);
        for (int32 I = 0; I < Frames; ++I)
        {
            const float N = Noise.Next();
            B.Clock += ModStep;
            if (B.Clock >= 1.f) { B.Clock -= 1.f; B.ModGoal = Noise.Unit(); }
            B.Mod += (B.ModGoal - B.Mod) * ModA;
            B.Low1 += (N - B.Low1) * LowA;
            B.Low2 += (B.Low1 - B.Low2) * LowA;
            float X = (Rumble * B.Low2 + Band * B.Body.Band(N)) * (1.f - Rough * B.Mod);
            if (Grit > 0.001f)
            {
                float Kick[6] = {};
                if (Noise.Unit() < GrainOdds)
                {
                    const int32 K = B.NextGrain = (B.NextGrain + 1) % 6;
                    const float Size = Noise.Unit();
                    B.Grain[K].Tune(B.P[FBed::GritHz] * FMath::Exp2(1.4f * (0.4f - Size)), B.P[FBed::GritDamp] * (0.7f + 0.6f * Noise.Unit())); // the heavier, the lower
                    B.GrainScale[K] = 0.5f / B.Grain[K].G;
                    Kick[K] = Size * Size * (Noise.Next() > 0.f ? 1.f : -1.f);
                }
                float G = 0.f;
                for (int32 K = 0; K < 6; ++K) { G += B.Grain[K].Band(Kick[K] * B.GrainScale[K]); }
                X += Grit * G * (1.f - 0.5f * Rough * B.Mod);
            }
            if (Bubble > 0.001f)
            {
                if (Noise.Unit() < DropOdds)
                {
                    FBubble& D = B.Drop[B.NextDrop = (B.NextDrop + 1) % 5];
                    if (D.Env < 0.02f) // one that still sounds is left alone
                    {
                        const float Size = Noise.Unit();
                        D.Env = 0.25f + 0.75f * Size * Size;
                        D.Step = B.P[FBed::BubbleHz] * FMath::Exp2(1.6f * (0.5f - Size)) * Dt;
                        D.Fall = (55.f + 110.f * (1.f - Size)) * Dt;
                        D.Rise = 1.f + (6.f + 14.f * Noise.Unit()) * Dt;
                        D.Phase = 0.f;
                        D.In = 0.f;
                    }
                }
                float W = 0.f;
                for (FBubble& D : B.Drop)
                {
                    if (D.Env < 1.e-4f) { continue; }
                    D.In += (1.f - D.In) * 0.02f;
                    D.Phase += D.Step;
                    if (D.Phase >= 1.f) { D.Phase -= 1.f; }
                    D.Step *= D.Rise;
                    D.Env -= D.Env * D.Fall;
                    W += D.In * D.Env * FMath::Sin(2.f * UE_PI * D.Phase);
                }
                X += Bubble * W;
            }
            B.Out += (X - B.Out) * CutA;
            const float T = float(I + 1) / float(Frames);
            const float Y = B.Out * FMath::Lerp(Was, Now, T) * BusNow[int32(BusOf[V])];
            Out[2 * I] += Y * FMath::Lerp(B.L, L, T);
            Out[2 * I + 1] += Y * FMath::Lerp(B.R, R, T);
        }
        B.L = L;
        B.R = R;
    }
}

void FMix::Hits(float* Out, int32 Frames)
{
    uint32 At = Tail.load(std::memory_order_relaxed);
    const uint32 End = Head.load(std::memory_order_acquire);
    for (; At != End; ++At)
    {
        for (FHitState& S : Hit)
        {
            if (S.bBusy) { continue; } // all busy: the new one is dropped, none is cut off
            S = FHitState();
            S.H = Queue[At % QueueSize];
            S.bBusy = true;
            Place(S.H.Pan, S.L, S.R);
            S.BodyScale = BandScale(S.H.BodyHz, S.H.Damp);
            break;
        }
    }
    Tail.store(At, std::memory_order_release);

    for (FHitState& S : Hit)
    {
        if (!S.bBusy) { continue; }
        const FHit& H = S.H;
        const float Bus = BusNow[int32(H.Bus)] * H.Gain, CutA = Pole(H.Cut), Fall = FMath::Exp(-Dt / H.Decay);
        const float Age = FMath::Clamp((S.Time - H.Delay) / (3.f * H.Decay), 0.f, 1.f);
        S.Body.Tune(H.BodyHz * FMath::Lerp(1.f, H.Slide, Age), H.Damp);
        for (int32 I = 0; I < Frames; ++I)
        {
            S.Time += Dt;
            const float T = S.Time - H.Delay;
            if (T < 0.f) { continue; }
            if (T < H.Attack) { const float A = T / H.Attack; S.Env = A * A * (3.f - 2.f * A); }
            else { S.Env *= Fall; }
            float X = H.Body * S.BodyScale * S.Body.Band(Noise.Next()) * S.Env;
            if (H.Grit > 0.f)
            {
                float Kick[2] = {};
                if (Noise.Unit() < H.GritRate * S.Env * Dt)
                {
                    const int32 K = S.NextGrain ^= 1;
                    const float Size = Noise.Unit();
                    S.Grain[K].Tune(H.GritHz * FMath::Exp2(1.4f * (0.4f - Size)), 0.5f);
                    S.GrainScale[K] = 0.5f / S.Grain[K].G;
                    Kick[K] = (0.15f + 0.85f * Size * Size) * (Noise.Next() > 0.f ? 1.f : -1.f);
                }
                X += H.Grit * (S.Grain[0].Band(Kick[0] * S.GrainScale[0]) + S.Grain[1].Band(Kick[1] * S.GrainScale[1]));
            }
            if (H.Thump > 0.f)
            {
                S.Phase = FMath::Frac(S.Phase + H.ThumpHz * (0.75f + 0.6f * S.Env) * Dt);
                X += H.Thump * S.Env * FMath::Sin(2.f * UE_PI * S.Phase);
            }
            S.Out += (X - S.Out) * CutA;
            const float Y = S.Out * Bus;
            Out[2 * I] += Y * S.L;
            Out[2 * I + 1] += Y * S.R;
        }
        if (S.Time > H.Delay + H.Attack && S.Env < 1.e-4f && FMath::Abs(S.Out) < 1.e-4f) { S.bBusy = false; }
    }
}

void FMix::Render(float* Out, int32 Frames)
{
    float Highest = 0.f;
    for (int32 From = 0; From < Frames; From += Block)
    {
        const int32 N = FMath::Min(Block, Frames - From);
        float* O = Out + 2 * From;
        FMemory::Memzero(O, 2 * N * sizeof(float));
        for (int32 B = 0; B < int32(EBus::Count); ++B) { BusNow[B] += (BusGoal[B].load(std::memory_order_relaxed) - BusNow[B]) * 0.022f; }
        Beds(O, N);
        Hits(O, N);
        // Limiter over both channels: holds the ceiling at once and lets go slowly. Ordinary scenes stay below it.
        for (int32 I = 0; I < N; ++I)
        {
            const float A = FMath::Max(FMath::Abs(O[2 * I]), FMath::Abs(O[2 * I + 1]));
            Peak = FMath::Max(A, Peak * 0.99994f);
            const float G = Peak > Ceiling ? Ceiling / Peak : 1.f;
            O[2 * I] *= G;
            O[2 * I + 1] *= G;
            Highest = FMath::Max(Highest, A * G);
        }
    }
    Loud.store(FMath::Max(Highest, Loud.load(std::memory_order_relaxed)), std::memory_order_relaxed);
    Rendered.fetch_add(1, std::memory_order_relaxed);
}

void FMix::Render(int16* Out, int32 Frames)
{
    float Part[2 * 256];
    for (int32 From = 0; From < Frames; From += 256)
    {
        const int32 N = FMath::Min(256, Frames - From);
        Render(Part, N);
        for (int32 I = 0; I < 2 * N; ++I) { Out[2 * From + I] = int16(FMath::Clamp(Part[I], -1.f, 1.f) * 32767.f); }
    }
}
}