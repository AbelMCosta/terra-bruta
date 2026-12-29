// A sound that the audio thread computes as it plays: Fill writes straight into the engine's buffer.
#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "TerraLiveWave.generated.h"

UCLASS(Transient)
class UTerraLiveWave : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    // Set before the first play. Fill(samples, count) runs on the audio thread and must not allocate or lock.
    void Setup(int32 SampleRateHz, int32 Channels, TFunction<void(int16*, int32)> InFill);
    virtual int32 GeneratePCMData(uint8* PCMData, const int32 SamplesNeeded) override;

private:
    TFunction<void(int16*, int32)> Fill;
};