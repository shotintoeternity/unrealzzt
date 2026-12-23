// The PC speaker as an endless procedural sound: the audio thread asks for
// samples and FZztSpeaker renders them.
#pragma once

#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "ZztSpeaker.h"
#include "ZztSoundWave.generated.h"

UCLASS()
class UNREALZZT_API UZztSoundWave : public USoundWaveProcedural
{
	GENERATED_BODY()

public:
	UZztSoundWave(const FObjectInitializer& ObjectInitializer);

	TSharedPtr<FZztSpeaker, ESPMode::ThreadSafe> Speaker;

	virtual int32 OnGeneratePCMAudio(TArray<uint8>& OutAudio, int32 NumSamples) override;
	virtual Audio::EAudioMixerStreamDataFormat::Type GetGeneratedPCMDataFormat() const override { return Audio::EAudioMixerStreamDataFormat::Float; }
};
