// -TerraSoundTest=<folder>: renders every sound without an audio device, writes each to a WAV file and measures peak, loudness,
// edges and spectrum. Nobody listens here: a pass means clean, balanced and different, not beautiful.
#include "Audio/TerraSoundscape.h"

#include "Game/TerraGameSubsystem.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/AudioComponent.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "TerraWorldSubsystem.h"
#include "UI/TerraHUD.h"
#include "UI/TerraUiSettings.h"
#include "UnrealClient.h"
#include "UObject/UObjectIterator.h"
#include "Vehicles/TerraVehicleActor.h"
#include "Vehicles/TerraVehicleSound.h"

using namespace TerraSound;

namespace
{
using FStereo = TArray<float>; // interleaved, 48 kHz

struct FBiquad
{
    double B0, B1, B2, A1, A2, X1 = 0, X2 = 0, Y1 = 0, Y2 = 0;
    double Run(double X) { const double Y = B0 * X + B1 * X1 + B2 * X2 - A1 * Y1 - A2 * Y2; X2 = X1; X1 = X; Y2 = Y1; Y1 = Y; return Y; }
};
// ITU-R BS.1770 weighting at 48 kHz, without the gate: these are short sounds or steady ones.
double Loudness(const FStereo& S, int32 From, int32 To)
{
    double Sum = 0.0;
    for (int32 C = 0; C < 2; ++C)
    {
        FBiquad Shelf{ 1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585 }, High{ 1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621 };
        for (int32 I = 0; I < To; ++I) { const double Y = High.Run(Shelf.Run(S[2 * I + C])); if (I >= From) { Sum += Y * Y; } }
    }
    return -0.691 + 10.0 * FMath::LogX(10.0, FMath::Max(Sum / FMath::Max(1, To - From), 1.e-12));
}

// Power in 2048-point windows, averaged; Out has 1024 lines of 23.4 Hz.
void Spectrum(const FStereo& S, TArray<double>& Out)
{
    constexpr int32 N = 2048;
    Out.Init(0.0, N / 2);
    TArray<double> Re, Im;
    for (int32 From = 0; From == 0 || From + N <= S.Num() / 2; From += N / 2)
    {
        Re.Init(0.0, N);
        Im.Init(0.0, N);
        for (int32 I = 0; I < N && From + I < S.Num() / 2; ++I)
        {
            uint32 R = 0;
            for (int32 B = 0; B < 11; ++B) { R |= ((uint32(I) >> B) & 1u) << (10 - B); }
            Re[R] = 0.5 * (S[2 * (From + I)] + S[2 * (From + I) + 1]) * (0.5 - 0.5 * FMath::Cos(2.0 * UE_DOUBLE_PI * I / (N - 1)));
        }
        for (int32 L = 2; L <= N; L *= 2)
        {
            for (int32 K = 0; K < L / 2; ++K)
            {
                const double A = -2.0 * UE_DOUBLE_PI * K / L, Wr = FMath::Cos(A), Wi = FMath::Sin(A);
                for (int32 I = K; I < N; I += L)
                {
                    const int32 J = I + L / 2;
                    const double Tr = Wr * Re[J] - Wi * Im[J], Ti = Wr * Im[J] + Wi * Re[J];
                    Re[J] = Re[I] - Tr; Im[J] = Im[I] - Ti;
                    Re[I] += Tr; Im[I] += Ti;
                }
            }
        }
        for (int32 I = 0; I < N / 2; ++I) { Out[I] += Re[I] * Re[I] + Im[I] * Im[I]; }
    }
}

// How much of the power sits in the three loudest neighbouring lines, in the worst tenth of the windows: high for whistles and blips.
float Whistle(const FStereo& S)
{
    TArray<float> Share;
    TArray<double> P;
    for (int32 At = 2 * Rate; At + 4096 <= S.Num(); At += 8192)
    {
        Spectrum(FStereo(S.GetData() + At, 4096), P);
        double Sum = 0.0, Most = 0.0;
        for (int32 I = 3; I < 400; ++I) { Sum += P[I]; Most = FMath::Max(Most, P[I - 1] + P[I] + P[I + 1]); }
        Share.Add(float(Most / FMath::Max(Sum, 1.e-12)));
    }
    Share.Sort();
    return Share.Num() ? Share[Share.Num() * 9 / 10] : 1.f;
}

struct FMeasured { float Peak = 0.f, Lufs = -99.f, First = 0.f, Last = 0.f, Jump = 0.f, Middle = 0.f, Low = 0.f, Mid = 0.f, High = 0.f, Air = 0.f; };

FMeasured Measure(const FStereo& S)
{
    FMeasured M;
    const int32 N = S.Num() / 2;
    int32 A = 0, B = N;
    for (int32 I = 0; I < 2 * N; ++I) { M.Peak = FMath::Max(M.Peak, FMath::Abs(S[I])); }
    while (A < N && FMath::Max(FMath::Abs(S[2 * A]), FMath::Abs(S[2 * A + 1])) < 0.01f * M.Peak) { ++A; }
    while (B > A && FMath::Max(FMath::Abs(S[2 * B - 1]), FMath::Abs(S[2 * B - 2])) < 0.01f * M.Peak) { --B; }
    M.Lufs = float(Loudness(S, A, B));
    M.First = FMath::Max(FMath::Abs(S[0]), FMath::Abs(S[1]));
    M.Last = FMath::Max(FMath::Abs(S[2 * N - 1]), FMath::Abs(S[2 * N - 2]));
    for (int32 I = 1; I < N; ++I) // steepest step at the very ends against the steepest inside the sound
    {
        const float D = FMath::Max(FMath::Abs(S[2 * I] - S[2 * I - 2]), FMath::Abs(S[2 * I + 1] - S[2 * I - 1]));
        float& Where = I < 24 || I > N - 24 ? M.Jump : M.Middle;
        Where = FMath::Max(Where, D);
    }
    TArray<double> P;
    Spectrum(S, P);
    double Sum = 0.0, Part = 0.0;
    for (int32 I = 1; I < P.Num(); ++I)
    {
        const double Hz = I * 23.4375;
        Sum += P[I];
        Part += Hz * P[I];
        (Hz < 250.0 ? M.Low : Hz < 1000.0 ? M.Mid : Hz < 4000.0 ? M.High : M.Air) += float(P[I]);
    }
    Sum = FMath::Max(Sum, 1.e-12);
    M.Low /= float(Sum); M.Mid /= float(Sum); M.High /= float(Sum); M.Air /= float(Sum);
    M.Middle = FMath::Max(M.Middle, 1.e-6f);
    return M;
}

void WriteWav(const FString& Path, const FStereo& S)
{
    TArray<uint8> F;
    const auto Put = [&F](const void* D, int32 N) { F.Append(static_cast<const uint8*>(D), N); };
    const auto Put32 = [&Put](uint32 X) { Put(&X, 4); };
    const uint32 Bytes = uint32(S.Num()) * 2;
    const uint16 Head[2] = { 1, 2 }, Tail[2] = { 4, 16 };
    Put("RIFF", 4); Put32(36 + Bytes); Put("WAVEfmt ", 8); Put32(16); Put(Head, 4); Put32(Rate); Put32(Rate * 4); Put(Tail, 4); Put("data", 4); Put32(Bytes);
    for (float X : S) { const int16 Y = int16(FMath::Clamp(X, -1.f, 1.f) * 32767.f); Put(&Y, 2); }
    FFileHelper::SaveArrayToFile(F, *Path);
}

FStereo OfHit(const FHit& H)
{
    FMix Mix;
    FStereo S;
    S.SetNumZeroed(2 * Rate); // one second, with the buses settled first
    float Warm[1024];
    for (int32 I = 0; I < 60; ++I) { Mix.Render(Warm, 512); }
    Mix.Play(H);
    Mix.Render(S.GetData(), Rate);
    return S;
}
FStereo OfBed(EVoice Voice, const FBed& B, float Seconds = 4.f)
{
    FMix Mix;
    FStereo S;
    const int32 On = int32(Seconds * Rate), Off = Rate;
    S.SetNumZeroed(2 * (On + Off));
    float Warm[1024];
    for (int32 I = 0; I < 60; ++I) { Mix.Render(Warm, 512); }
    Mix.Set(Voice, B);
    Mix.Render(S.GetData(), On);
    Mix.Set(Voice, FBed());
    Mix.Render(S.GetData() + 2 * On, Off);
    return S;
}
// The machine runs at 44.1 kHz: brought to 48 kHz by straight lines, which is enough to measure.
FStereo OfMachine(FTerraSynth& Synth, float Seconds)
{
    TArray<int16> Raw;
    Raw.SetNumUninitialized(int32(44100 * Seconds) + 2);
    Synth.Render(Raw.GetData(), Raw.Num());
    FStereo S;
    S.SetNumUninitialized(2 * int32(Rate * Seconds));
    for (int32 I = 0; I < S.Num() / 2; ++I)
    {
        const double At = I * 44100.0 / Rate;
        const int32 K = int32(At);
        S[2 * I] = S[2 * I + 1] = FMath::Lerp(float(Raw[K]), float(Raw[K + 1]), float(At - K)) / 32768.f * UE_INV_SQRT_2;
    }
    return S;
}
// How much a sound beats time: highest likeness of its loudness curve with itself 60 ms to 1 s later. 1 = a clock.
float Beat(const FStereo& S, float& Seconds)
{
    constexpr int32 Hop = 240; // 5 ms
    TArray<double> E;
    for (int32 I = 0; I + Hop <= S.Num() / 2; I += Hop) { double X = 0.0; for (int32 K = 0; K < Hop; ++K) { X += FMath::Square(S[2 * (I + K)]); } E.Add(FMath::Sqrt(X)); }
    double Mean = 0.0, Var = 0.0;
    for (double X : E) { Mean += X / E.Num(); }
    for (double& X : E) { X -= Mean; Var += X * X; }
    float Best = 0.f;
    for (int32 L = 12; L < 200; ++L)
    {
        double C = 0.0;
        for (int32 I = 0; I + L < E.Num(); ++I) { C += E[I] * E[I + L]; }
        if (C / Var > Best) { Best = float(C / Var); Seconds = L * 0.005f; }
    }
    return Best;
}
}

void TerraSound::RunCheck(const FString& Folder)
{
    IFileManager::Get().MakeDirectory(*Folder, true);
    bool bPass = true;
    const auto Tell = [&](const FString& Name, const FStereo& S, float LufsMin, float LufsMax, float Most, bool bEdges = true)
    {
        const FMeasured M = Measure(S);
        const bool bClean = !bEdges || (M.First < 0.004f && M.Last < 0.002f && M.Jump < FMath::Max(0.6f * M.Middle, 0.002f));
        const bool bOk = M.Peak <= Most && bClean && M.Lufs > LufsMin && M.Lufs < LufsMax;
        bPass &= bOk;
        UE_LOG(LogTerra, Display, TEXT("TERRA_SOUNDTEST %-18s peak %.3f, %6.1f LUFS, first %.4f, last %.4f, edge step %.4f of %.4f | <250 Hz %2.0f%%, <1k %2.0f%%, <4k %2.0f%%, above %2.0f%%  %s"),
            *Name, M.Peak, M.Lufs, M.First, M.Last, M.Jump, M.Middle, 100.f * M.Low, 100.f * M.Mid, 100.f * M.High, 100.f * M.Air, bOk ? TEXT("ok") : (bClean ? TEXT("LEVEL") : TEXT("EDGE")));
        WriteWav(Folder / Name + TEXT(".wav"), S);
        return M;
    };
    using terra::ESoil;
    const struct { const TCHAR* Name; ESoil Soil; float Moisture; } Soils[] = { { TEXT("topsoil"), ESoil::Topsoil, 0.3f }, { TEXT("sand"), ESoil::Sand, 0.1f }, { TEXT("clay"), ESoil::Clay, 0.35f }, { TEXT("gravel"), ESoil::Gravel, 0.1f }, { TEXT("mud"), ESoil::Mud, 0.95f }, { TEXT("rock"), ESoil::Bedrock, 0.f }, { TEXT("rubble"), ESoil::Rubble, 0.f } };
    for (const auto& S : Soils)
    {
        const float Light = Tell(FString::Printf(TEXT("cut_%s_light"), S.Name), OfBed(Cut0, Cutting(S.Soil, S.Moisture, 0.1f, 0.6f)), -50.f, -22.f, Ceiling).Lufs;
        const float Heavy = Tell(FString::Printf(TEXT("cut_%s_heavy"), S.Name), OfBed(Cut0, Cutting(S.Soil, S.Moisture, 0.9f, 1.4f)), -34.f, -15.f, Ceiling).Lufs;
        if (Heavy < Light + 5.f) { bPass = false; UE_LOG(LogTerra, Error, TEXT("TERRA_SOUNDTEST %s: more force is hardly louder (%.1f dB)"), S.Name, Heavy - Light); }
        Tell(FString::Printf(TEXT("pour_%s"), S.Name), OfBed(Dumping, Pouring(S.Soil, S.Moisture, 1.5f, 5.f)), -34.f, -15.f, Ceiling);
        Tell(FString::Printf(TEXT("thud_%s"), S.Name), OfHit(Thud(S.Soil, S.Moisture, 8.f, 4.f)), -45.f, -15.f, Ceiling);
    }
    static const TCHAR* const Grounds[] = { TEXT("grass"), TEXT("earth"), TEXT("sand"), TEXT("clay"), TEXT("gravel"), TEXT("mud"), TEXT("rock"), TEXT("water") };
    for (int32 G = 0; G < int32(EGround::Count); ++G)
    {
        Tell(FString::Printf(TEXT("step_%s"), Grounds[G]), OfHit(StepOn(EGround(G), 0.25f, 1.6f)), -48.f, -20.f, Ceiling);
    }
    Tell(TEXT("step_earth_wet"), OfHit(StepOn(EGround::Earth, 0.7f, 1.6f)), -48.f, -20.f, Ceiling);
    Tell(TEXT("splash_big"), OfHit(Splash(1.f)), -45.f, -15.f, Ceiling);
    Tell(TEXT("stream_small"), OfBed(Stream, Running(0.2f, 0.4f)), -48.f, -28.f, Ceiling);
    Tell(TEXT("stream_flood"), OfBed(Stream, Running(1.f, 2.5f)), -34.f, -17.f, Ceiling);
    Tell(TEXT("wading"), OfBed(Wading, Wade(0.4f, 1.4f)), -42.f, -20.f, Ceiling);
    const struct { const TCHAR* Name; EVoice Voice; FBed Bed; } Waters[] = { { TEXT("small stream"), Stream, Running(0.35f, 0.5f) }, { TEXT("flood"), Stream, Running(1.f, 2.5f) }, { TEXT("wading"), Wading, Wade(0.4f, 1.4f) } };
    for (const auto& Q : Waters)
    {
        FMix Mix;
        FStereo S;
        S.SetNumZeroed(2 * 10 * Rate);
        Mix.Set(Q.Voice, Q.Bed);
        Mix.Render(S.GetData(), 10 * Rate);
        const float Share = Whistle(S);
        bPass &= Share < 0.28f;
        UE_LOG(LogTerra, Display, TEXT("TERRA_SOUNDTEST %s: %.0f%% of the power in one pitch  %s"), Q.Name, 100.f * Share, Share < 0.28f ? TEXT("ok") : TEXT("WHISTLES"));
    }
    Tell(TEXT("wind_valley"), OfBed(Wind, Blowing(0.12f, false), 8.f), -50.f, -30.f, Ceiling);
    Tell(TEXT("wind_top"), OfBed(Wind, Blowing(0.8f, false), 8.f), -38.f, -20.f, Ceiling);
    Tell(TEXT("rain_light"), OfBed(Rain, Raining(3.f, false)), -46.f, -26.f, Ceiling);
    Tell(TEXT("rain_heavy"), OfBed(Rain, Raining(25.f, false)), -36.f, -20.f, Ceiling);
    Tell(TEXT("rain_cab_roof"), OfBed(Rain, Raining(25.f, true)), -42.f, -20.f, Ceiling);
    Tell(TEXT("menu_click"), OfHit(Click()), -48.f, -24.f, 0.2f);

    // Machines: tracks alone, then a dozer at work.
    {
        const auto Make = [](FTerraSynth& S, float Rpm, float Load, float Speed, float Soft) { S.LinkPitch = 0.203f; S.TRpm = Rpm; S.TLoad = Load; S.THyd = Load; S.TSpeed = Speed; S.TDig = Load; S.TSoft = Soft; S.TVol = 1.f; };
        FTerraSynth Tracks, Idle, Work;
        Make(Tracks, 51.f, 0.f, 1.5f, 0.1f);
        Tracks.Cylinders = Tracks.Bright = 0.f; // no engine at all
        Make(Idle, 800.f, 0.05f, 0.f, 0.3f);
        Make(Work, 1900.f, 0.95f, 1.4f, 0.3f);
        OfMachine(Tracks, 2.f);
        OfMachine(Idle, 2.f);
        OfMachine(Work, 2.f);
        const FStereo T = OfMachine(Tracks, 12.f);
        float Every = 0.f;
        const float B = Beat(T, Every);
        const FMeasured M = Tell(TEXT("machine_tracks"), T, -50.f, -20.f, Ceiling, false);
        const bool bDull = B < 0.35f && M.High + M.Air < 0.15f;
        bPass &= bDull;
        UE_LOG(LogTerra, Display, TEXT("TERRA_SOUNDTEST tracks: strongest beat %.2f of 1 (every %.2f s), above 1 kHz %.1f%%  %s"), B, Every, 100.f * (M.High + M.Air), bDull ? TEXT("ok") : TEXT("RINGS OR BEATS"));
        Tell(TEXT("machine_idle"), OfMachine(Idle, 6.f), -45.f, -18.f, Ceiling, false);
        Tell(TEXT("machine_work"), OfMachine(Work, 6.f), -36.f, -14.f, Ceiling, false);

        // Everything at once, as loud as it can be, with a machine beside the ear. Then an ordinary scene of work.
        for (int32 Scene = 0; Scene < 2; ++Scene)
        {
            const bool bAll = Scene == 0;
            FMix Mix;
            Mix.Set(Cut0, Cutting(ESoil::Gravel, 0.1f, bAll ? 1.f : 0.5f, 1.4f));
            Mix.Set(Landing, Pouring(ESoil::Gravel, 0.1f, bAll ? 6.f : 0.15f, bAll ? 8.f : 2.f));
            Mix.Set(Wind, Blowing(bAll ? 1.f : 0.3f, false));
            if (bAll)
            {
                Mix.Set(Cut1, Cutting(ESoil::Bedrock, 0.f, 1.f, 1.5f));
                Mix.Set(Dumping, Pouring(ESoil::Topsoil, 0.3f, 6.f, 8.f));
                Mix.Set(Stream, Running(1.f, 3.f));
                Mix.Set(Wading, Wade(1.f, 3.f));
                Mix.Set(Rain, Raining(50.f, false));
            }
            constexpr int32 Seconds = 20, Part = 2400;
            FStereo S;
            S.SetNumZeroed(2 * Seconds * Rate);
            double Spent = 0.0;
            for (int32 I = 0; I < Seconds * Rate; I += Part)
            {
                if (bAll) { Mix.Play(Thud(ESoil::Rubble, 0.f, 50.f, 8.f)); Mix.Play(StepOn(EGround::Gravel, 0.f, 5.f)); Mix.Play(Splash(1.f)); }
                else if (I % (4 * Part) == 0) { Mix.Play(Thud(ESoil::Gravel, 0.f, 2.f, 3.f)); }
                const double T0 = FPlatformTime::Seconds();
                Mix.Render(S.GetData() + 2 * I, Part);
                Spent += FPlatformTime::Seconds() - T0;
            }
            const FStereo Engine = OfMachine(Work, float(Seconds));
            float Own = 0.f;
            for (int32 I = 0; I < S.Num(); ++I) { Own = FMath::Max(Own, FMath::Abs(S[I])); S[I] += Engine[I] * UE_SQRT_2; } // the machine full in both ears
            Tell(bAll ? TEXT("scene_everything") : TEXT("scene_work"), S, bAll ? -30.f : -32.f, bAll ? -8.f : -14.f, 1.f, false);
            UE_LOG(LogTerra, Display, TEXT("TERRA_SOUNDTEST %s: own peak %.3f, audio thread %.2f%% of one core"), bAll ? TEXT("everything") : TEXT("work"), Own, 100.0 * Spent / Seconds);
            bPass &= Own <= Ceiling + 0.001f;
        }
    }
    // Switches in the middle of the noise: a pause, and an engine that stops and starts. The steepest step of the 20 ms after
    // the switch may not exceed the steepest of the steady sound before it, and the end of the off time must be silent.
    const auto Switch = [&](const TCHAR* Name, const FStereo& S, int32 Off, int32 On)
    {
        const auto Steepest = [&S](int32 From, int32 To) { float M = 0.f; for (int32 I = From + 1; I < To; ++I) { M = FMath::Max(M, FMath::Abs(S[2 * I] - S[2 * I - 2])); } return M; };
        float Left = 0.f;
        for (int32 I = On - 2400; I < On - 2; ++I) { Left = FMath::Max(Left, FMath::Abs(S[2 * I])); }
        const float Steady = Steepest(Rate / 2, Off - 100), AtOff = Steepest(Off - 8, Off + 960), AtOn = Steepest(On - 8, On + 960);
        const bool bOk = AtOff <= 1.05f * Steady && AtOn <= 1.05f * Steady && Left < 0.002f;
        bPass &= bOk;
        UE_LOG(LogTerra, Display, TEXT("TERRA_SOUNDTEST %s: step at the stop %.4f, at the start %.4f, steady %.4f; left while off %.5f  %s"), Name, AtOff, AtOn, Steady, Left, bOk ? TEXT("ok") : TEXT("CLICK OR LEAK"));
        WriteWav(Folder / Name + TEXT(".wav"), S);
    };
    {
        FMix Mix;
        Mix.Set(Cut0, Cutting(ESoil::Gravel, 0.1f, 0.9f, 1.4f));
        Mix.Set(Dumping, Pouring(ESoil::Topsoil, 0.3f, 1.5f, 5.f));
        Mix.Set(Stream, Running(1.f, 2.5f));
        Mix.Set(Wind, Blowing(0.8f, false));
        FStereo S;
        S.SetNumZeroed(2 * 5 * Rate);
        Mix.Render(S.GetData(), 2 * Rate);
        Mix.SetBus(EBus::Soil, 0.f); Mix.SetBus(EBus::World, 0.f);
        Mix.Render(S.GetData() + 4 * Rate, Rate);
        Mix.SetBus(EBus::Soil, 1.f); Mix.SetBus(EBus::World, 1.f);
        Mix.Render(S.GetData() + 6 * Rate, 2 * Rate);
        Switch(TEXT("switch_pause"), S, 2 * Rate, 3 * Rate);

        FTerraSynth Machine;
        const auto Turn = [&Machine](bool bOn) { Machine.LinkPitch = 0.203f; Machine.TRpm = bOn ? 1400.f : 0.f; Machine.TLoad = bOn ? 0.5f : 0.f; Machine.THyd = Machine.TDig = 0.f; Machine.TSpeed = bOn ? 1.f : 0.f; Machine.TSoft = 0.3f; Machine.TVol = 1.f; };
        Turn(true);
        OfMachine(Machine, 1.f);
        FStereo E = OfMachine(Machine, 2.f);
        Turn(false);
        E.Append(OfMachine(Machine, 3.f));
        Turn(true);
        E.Append(OfMachine(Machine, 2.f));
        Switch(TEXT("switch_engine"), E, 2 * Rate, 5 * Rate);
        FStereo V = OfMachine(Machine, 2.f);
        Machine.TVol = 0.f;
        V.Append(OfMachine(Machine, 3.f));
        Machine.TVol = 1.f;
        V.Append(OfMachine(Machine, 2.f));
        Switch(TEXT("switch_machine_pause"), V, 2 * Rate, 5 * Rate);
    }
    UE_LOG(LogTerra, Display, TEXT("TERRA_SOUNDTEST %s"), bPass ? TEXT("PASS") : TEXT("FAIL"));
}

void UTerraSoundscape::Act()
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    UTerraGameSubsystem* Game = GetWorld()->GetSubsystem<UTerraGameSubsystem>();
    if (!PC || !PC->GetPawn() || !Game) { return; }
    ATerraHUD* Hud = Cast<ATerraHUD>(PC->GetHUD());
    if (ActFrom.IsZero()) { ActFrom = PC->GetPawn()->GetActorLocation(); ActTime = FPlatformTime::Seconds(); } // the level is there
    const auto Press = [PC](const FKey& Key, bool bDown_) { PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, bDown_ ? IE_Pressed : IE_Released, bDown_ ? 1.f : 0.f)); };
    const auto Shot = [this](const TCHAR* Name) { FScreenshotRequest::RequestScreenshot(ActFolder / Name, true, false); };
    const auto Next = [&](const TCHAR* What)
    {
        int32 Playing = 0;
        for (TObjectIterator<UAudioComponent> It; It; ++It) { Playing += It->GetWorld() == GetWorld() && It->IsPlaying() ? 1 : 0; }
        UE_LOG(LogTerra, Display, TEXT("TERRA_SOUND after '%s': %d sounds playing in the engine, the mix is %s"), What, Playing, Player && Player->IsPlaying() ? TEXT("one of them") : TEXT("NOT PLAYING"));
        if (const ATerraVehicleActor* Ride = Cast<ATerraVehicleActor>(PC->GetPawn()))
        {
            const UAudioComponent* Engine = Ride->FindComponentByClass<UAudioComponent>();
            const terra::VehicleTelemetry Now = Ride->Core()->Telemetry();
            UE_LOG(LogTerra, Display, TEXT("TERRA_SOUND machine: engine %s at %.0f rpm, %.1f m/s, driver %s, its sound %s"), Now.engineRunning ? TEXT("on") : TEXT("off"), Now.rpm, Now.speed, Ride->Driver() ? TEXT("seated") : TEXT("none"), !Engine ? TEXT("missing") : Engine->IsPlaying() ? TEXT("playing") : TEXT("STOPPED"));
        }
        UE_LOG(LogTerra, Display, TEXT("TERRA_SOUND after '%s': went %.1f m"), What, FVector::Dist2D(PC->GetPawn()->GetActorLocation(), ActFrom) * 0.01);
        Report();
        ActFrom = PC->GetPawn()->GetActorLocation();
        ActTime = FPlatformTime::Seconds();
        ++ActStep;
    };
    UTerraUiSettings* Prefs = GetMutableDefault<UTerraUiSettings>();
    const double T = FPlatformTime::Seconds() - ActTime;
    switch (ActStep)
    {
    case 0: if (T > 3.0 && Hud && GetWorld()->IsPaused()) { Hud->CloseAll(); } if (T > 6.0) { Next(TEXT("start")); Press(EKeys::W, true); } break;
    case 1: if (T > 8.0) { Next(TEXT("walk")); Press(EKeys::W, false); Press(EKeys::S, true); Press(EKeys::LeftShift, true); } break;
    case 2: if (T > 5.0) { Next(TEXT("run")); Press(EKeys::LeftShift, false); Press(EKeys::S, false); } break;
    case 3: if (T > 2.0) { Next(TEXT("stand")); Press(EKeys::SpaceBar, true); } break;
    case 4: if (T > 2.0) { Press(EKeys::SpaceBar, false); Next(TEXT("jump")); Shot(TEXT("bright_100.png")); } break;
    case 5: if (T > 1.0) { Prefs->Brightness = 1.4f; Next(TEXT("picture")); } break;
    case 6: if (T > 1.0) { Shot(TEXT("bright_140.png")); Next(TEXT("brighter")); } break;
    case 7: if (T > 1.0) { Prefs->Brightness = 1.f; Game->SetWeather(20.f); Next(TEXT("picture")); } break;
    case 8: if (T > 3.0) { Next(TEXT("rain")); if (Hud) { Hud->OpenScreen(ETerraScreen::Settings); } } break;
    case 9: if (T > 1.5) { Shot(TEXT("settings.png")); PlayClick(); Next(TEXT("settings opened, world paused")); } break;
    case 10: if (T > 1.5)
        {
            Next(TEXT("click while paused"));
            if (Hud) { Hud->CloseAll(); }
            // The nearest water a person can stand in.
            const terra::ITerrain& G = World->Terrain();
            const terra::Vec3 O = G.Origin();
            double Best = 1.e18;
            FVector To = FVector::ZeroVector;
            terra::TerrainVertex V;
            for (int32 Y = 40; Y < G.CellsY() - 40; Y += 8)
            {
                for (int32 X = 40; X < G.CellsX() - 40; X += 8)
                {
                    terra::ReadTerrainPatch(G, X, Y, 1, 1, 1, &V);
                    const FVector At(100.0 * (O.x + X * G.CellSize()), 100.0 * (O.y + Y * G.CellSize()), 100.0 * V.height + 120.0);
                    if (V.water > 0.25f && V.water < 0.5f && FVector::DistSquared(At, ActFrom) < Best) { Best = FVector::DistSquared(At, ActFrom); To = At; }
                }
            }
            if (To.IsZero()) { UE_LOG(LogTerra, Warning, TEXT("TERRA_SOUND no water to wade in")); FPlatformMisc::RequestExit(false); break; }
            PC->GetPawn()->SetActorLocation(To);
            ActFrom = To;
            Press(EKeys::W, true);
        }
        break;
    case 11: if (T > 6.0)
        {
            Next(TEXT("wade"));
            Press(EKeys::W, false);
            for (const TWeakObjectPtr<ATerraVehicleActor>& V : World->Vehicles())
            {
                if (V.IsValid() && V->VehicleType == ETerraVehicle::Dozer) { PC->GetPawn()->SetActorLocation(V->GetActorLocation() + V->GetActorRightVector() * 330.0 + FVector(0.0, 0.0, 150.0)); break; }
            }
        }
        break;
    case 12: if (T > 1.5) { Next(TEXT("beside the bulldozer")); Game->ToggleEnterVehicle(PC); } break;
    case 13: if (T > 9.0) { Next(Cast<ATerraVehicleActor>(PC->GetPawn()) ? TEXT("in the machine, engine on") : TEXT("DID NOT ENTER")); Press(EKeys::W, true); } break;
    case 14: if (T > 4.0) { Next(TEXT("driving")); Press(EKeys::W, false); Hud->OpenScreen(ETerraScreen::Pause); } break;
    case 15: if (T > 1.5) { Next(TEXT("paused in the machine")); Hud->CloseAll(); } break;
    case 16: if (T > 1.5) { const bool bSaved = Game->SaveGame(9); Next(bSaved ? TEXT("saved") : TEXT("SAVE FAILED")); } break;
    case 17: if (T > 3.0) { const bool bLoaded = Game->LoadGame(9); Next(bLoaded ? TEXT("loaded") : TEXT("LOAD FAILED")); } break;
    case 18: if (T > 5.0) { Next(TEXT("five seconds after loading")); if (Cast<ATerraVehicleActor>(PC->GetPawn())) { Game->ToggleEnterVehicle(PC); } } break;
    case 19: if (T > 9.0) { Next(Cast<ATerraVehicleActor>(PC->GetPawn()) ? TEXT("STILL INSIDE") : TEXT("out of the machine")); FPlatformMisc::RequestExit(false); } break;
    default: break;
    }
}