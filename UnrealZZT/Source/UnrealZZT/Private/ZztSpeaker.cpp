#include "ZztSpeaker.h"

namespace
{
	constexpr double TickSec = 1.0 / 18.2065;
	constexpr double DrumStepSec = 0.001;
	constexpr float Volume = 0.1f;
	constexpr double ClickSec = 0.0008;

	// sound.ts DRUM_TABLE: 0 tick, 1 tweet, 2 cowbell, 3 triplet marker,
	// 4 hi snare, 5 hi woodblock, 6 low snare, 7 low tom, 8 low woodblock,
	// 9 bass drum.
	struct FDrum
	{
		int32 Len;
		uint16 Data[14];
	};
	const FDrum Drums[10] = {
		{1, {3200}},
		{14, {1100, 1200, 1300, 1400, 1500, 1600, 1700, 1800, 1900, 2000, 2100, 2200, 2300, 2400}},
		{14, {4800, 4800, 8000, 1600, 4800, 4800, 8000, 1600, 4800, 4800, 8000, 1600, 4800, 4800}},
		{14, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}},
		{14, {500, 656, 4805, 1512, 1864, 3858, 2093, 1308, 2361, 2628, 910, 2873, 852, 4704}},
		{14, {1600, 895, 1600, 1269, 1600, 2267, 1600, 1388, 1600, 2039, 1600, 1324, 1600, 1916}},
		{14, {2200, 1760, 1760, 1320, 2640, 880, 2200, 1760, 1760, 1320, 2640, 880, 2200, 1760}},
		{14, {688, 676, 664, 652, 640, 628, 616, 604, 592, 580, 568, 556, 544, 532}},
		{14, {1192, 1216, 1241, 1228, 1207, 1261, 1109, 1271, 1207, 1341, 1036, 1303, 1059, 934}},
		{14, {436, 610, 583, 228, 282, 283, 440, 229, 480, 224, 560, 506, 559, 531}},
	};
}

int32 FZztSpeaker::NoteFrequency(uint8 Note)
{
	static int32 Table[255] = {};
	static bool bBuilt = false;
	if (!bBuilt)
	{
		const double FreqC1 = 32.0;
		const double Step = FMath::Pow(2.0, 1.0 / 12.0);
		for (int32 Octave = 1; Octave <= 15; ++Octave)
		{
			double Base = FMath::Exp(Octave * FMath::Loge(2.0)) * FreqC1;
			for (int32 Semitone = 0; Semitone <= 11; ++Semitone)
			{
				const int32 Index = Octave * 16 + Semitone - 1;
				if (Index >= 0 && Index < 255)
				{
					Table[Index] = static_cast<int32>(Base);
				}
				Base *= Step;
			}
		}
		bBuilt = true;
	}
	return Note >= 1 ? Table[Note - 1] : 0;
}

FZztSpeaker::FZztSpeaker(int32 InSampleRate) : SampleRate(InSampleRate)
{
}

void FZztSpeaker::SetEnabled(bool bOn)
{
	FScopeLock Guard(&Lock);
	if (bEnabled == bOn)
	{
		return;
	}
	bEnabled = bOn;
	if (!bOn)
	{
		Buffer.Reset();
		Pos = 0;
		bPlaying = false;
		Freq = 0.f;
		SamplesLeft = 0;
		DrumIndex = -1;
		ClickLeft = 0;
	}
}

bool FZztSpeaker::IsPlaying() const
{
	FScopeLock Guard(&Lock);
	return bPlaying;
}

void FZztSpeaker::Queue(int32 Priority, const TArray<uint8>& Notes)
{
	FScopeLock Guard(&Lock);
	if (!bEnabled || Notes.Num() == 0)
	{
		return;
	}
	const bool bCanQueue = !bPlaying || (Priority >= CurrentPriority && CurrentPriority != -1) || Priority == -1;
	if (!bCanQueue)
	{
		return;
	}
	if (Priority >= 0 || !bPlaying)
	{
		CurrentPriority = Priority;
		Buffer = Notes;
		Pos = 0;
		bPlaying = true;
		// resetScheduleNow: the new tune starts at once.
		SamplesLeft = 0;
		DrumIndex = -1;
		TailSamples = 0;
	}
	else
	{
		// A -1 priority appends to what is still playing, within 255 bytes.
		TArray<uint8> Tail;
		Tail.Append(Buffer.GetData() + Pos, Buffer.Num() - Pos);
		if (Tail.Num() + Notes.Num() < 255)
		{
			Tail.Append(Notes);
			Buffer = MoveTemp(Tail);
			Pos = 0;
			bPlaying = true;
		}
	}
}

void FZztSpeaker::Click(float FreqHz)
{
	FScopeLock Guard(&Lock);
	if (!bEnabled || bPlaying || FreqHz <= 0.f)
	{
		return;
	}
	ClickFreq = FreqHz;
	ClickLeft = FMath::Max<int64>(1, static_cast<int64>(ClickSec * SampleRate));
}

void FZztSpeaker::NextEvent()
{
	// sound.ts schedule: take the next (note, duration) pair.
	if (Pos >= Buffer.Num() - 1)
	{
		bPlaying = false;
		Freq = 0.f;
		SamplesLeft = 0;
		return;
	}
	const uint8 Note = Buffer[Pos];
	const uint8 Duration = Buffer[Pos + 1];
	Pos += 2;
	const int64 DurationSamples = static_cast<int64>(Duration * TickSec * SampleRate);
	if (Note == 0)
	{
		Freq = 0.f;
		SamplesLeft = DurationSamples;
	}
	else if (Note < 240)
	{
		Freq = static_cast<float>(NoteFrequency(Note));
		SamplesLeft = DurationSamples;
	}
	else
	{
		DrumIndex = Note - 240;
		DrumStep = 0;
		const int64 StepSamples = static_cast<int64>(DrumStepSec * SampleRate);
		const int32 Len = DrumIndex < 10 ? Drums[DrumIndex].Len : 0;
		DrumStepLeft = StepSamples;
		Freq = (DrumIndex < 10 && Len > 0) ? static_cast<float>(Drums[DrumIndex].Data[0]) : 0.f;
		TailSamples = DurationSamples;
		SamplesLeft = Len * StepSamples + DurationSamples;
	}
}

void FZztSpeaker::Render(float* Out, int32 Count)
{
	FScopeLock Guard(&Lock);
	const int64 StepSamples = static_cast<int64>(DrumStepSec * SampleRate);
	for (int32 I = 0; I < Count; ++I)
	{
		float Tone = 0.f;
		if (bEnabled && bPlaying)
		{
			while (bPlaying && SamplesLeft <= 0)
			{
				DrumIndex = -1;
				NextEvent();
			}
			if (DrumIndex >= 0 && DrumIndex < 10)
			{
				// A drum steps its frequency list each millisecond, then is
				// silent for the note's duration.
				if (--DrumStepLeft <= 0)
				{
					++DrumStep;
					DrumStepLeft = StepSamples;
					Freq = DrumStep < Drums[DrumIndex].Len ? static_cast<float>(Drums[DrumIndex].Data[DrumStep]) : 0.f;
				}
			}
			Tone = Freq;
			--SamplesLeft;
		}
		else if (ClickLeft > 0)
		{
			Tone = ClickFreq;
			--ClickLeft;
		}
		if (Tone > 0.f)
		{
			Phase += Tone / SampleRate;
			Phase -= FMath::FloorToDouble(Phase);
			Out[I] = Phase < 0.5 ? Volume : -Volume;
		}
		else
		{
			Out[I] = 0.f;
		}
	}
}
