#include "ZztSoundWave.h"

UZztSoundWave::UZztSoundWave(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetSampleRate(48000);
	NumChannels = 1;
	Duration = INDEFINITELY_LOOPING_DURATION;
	bLooping = false;
	bCanProcessAsync = true;
}

int32 UZztSoundWave::OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples)
{
	OutAudio.SetNumUninitialized(NumSamples * sizeof(float));
	float* Samples = reinterpret_cast<float*>(OutAudio.GetData());
	if (Speaker.IsValid())
	{
		Speaker->Render(Samples, NumSamples);
	}
	else
	{
		FMemory::Memzero(Samples, NumSamples * sizeof(float));
	}
	return NumSamples;
}
