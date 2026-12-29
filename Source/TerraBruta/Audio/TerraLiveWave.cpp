#include "Audio/TerraLiveWave.h"

void UTerraLiveWave::Setup(int32 SampleRateHz, int32 Channels, TFunction<void(int16*, int32)> InFill)
{
    Fill = MoveTemp(InFill);
    SetSampleRate(SampleRateHz);
    NumChannels = Channels;
    Duration = INDEFINITELY_LOOPING_DURATION;
    SoundGroup = SOUNDGROUP_Effects;
    bLooping = false;
    bRequiresStopFade = true; // otherwise the engine cuts a computed sound dead: a click when a sounding machine is removed
    VirtualizationMode = EVirtualizationMode::PlayWhenSilent;
}

int32 UTerraLiveWave::GeneratePCMData(uint8* PCMData, const int32 SamplesNeeded)
{
    const int32 Samples = FMath::Min(NumSamplesToGeneratePerCallback, SamplesNeeded) / NumChannels * NumChannels;
    SampleByteSize = sizeof(int16);
    if (Fill) { Fill(reinterpret_cast<int16*>(PCMData), Samples); }
    else { FMemory::Memzero(PCMData, Samples * sizeof(int16)); }
    return Samples * sizeof(int16);
}