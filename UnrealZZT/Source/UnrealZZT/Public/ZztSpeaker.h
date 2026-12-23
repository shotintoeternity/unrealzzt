// The PC speaker: zztmmo's web/src/sound.ts, ported to sample generation. One
// square wave gated on and off with no envelope (a PC speaker had none), stepping
// through ZZT's own note stream on the DOS timer (1/18.2065 s a tick), ZZT's
// priority rules (a low-priority tune never interrupts a higher one still
// playing), the ten percussion patterns, and the footstep click. Plain data,
// rendered on the audio thread by ZztSound; queue and click are thread-safe.
#pragma once

#include "CoreMinimal.h"
#include "HAL/CriticalSection.h"

class UNREALZZT_API FZztSpeaker
{
public:
	explicit FZztSpeaker(int32 InSampleRate = 48000);

	void SetEnabled(bool bOn);
	// sound.ts queue: a "sound" event's notes, as (note, duration) pairs.
	void Queue(int32 Priority, const TArray<uint8>& Notes);
	// sound.ts click: vanilla's direct Sound(110)/NoSound footstep poke, only
	// when no melody is sounding.
	void Click(float FreqHz);

	// Fills Out with mono samples in -1..1.
	void Render(float* Out, int32 Count);

	bool IsPlaying() const;

	// ZZT's note table (sound.ts buildFreqTable): note N is FreqTable(N - 1).
	static int32 NoteFrequency(uint8 Note);

private:
	void NextEvent(); // called with Lock held when the current event has elapsed

	mutable FCriticalSection Lock;
	const int32 SampleRate;
	bool bEnabled = true;
	TArray<uint8> Buffer;
	int32 Pos = 0;
	int32 CurrentPriority = 0;
	bool bPlaying = false;

	// What sounds now: the frequency (0 is silence) and how many samples until
	// the next note; a drum steps its own frequency list each millisecond.
	float Freq = 0.f;
	int64 SamplesLeft = 0;
	int32 DrumIndex = -1;
	int32 DrumStep = 0;
	int64 DrumStepLeft = 0;
	int64 TailSamples = 0; // the note duration that follows a drum's steps
	int64 ClickLeft = 0;
	float ClickFreq = 0.f;
	double Phase = 0.0;
};
