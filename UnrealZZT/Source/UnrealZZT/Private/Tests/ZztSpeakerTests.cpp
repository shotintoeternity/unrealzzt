// The PC speaker's note stream (sound.ts), checked on rendered samples.
#include "Misc/AutomationTest.h"
#include "ZztSpeaker.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	// Sign changes per second of a stretch of samples: twice the frequency.
	float MeasureFrequency(const TArray<float>& Samples, int32 From, int32 Count, int32 Rate)
	{
		int32 Flips = 0;
		for (int32 I = From + 1; I < From + Count; ++I)
		{
			if ((Samples[I] > 0.f) != (Samples[I - 1] > 0.f) && Samples[I] != 0.f && Samples[I - 1] != 0.f)
			{
				++Flips;
			}
		}
		return Flips * Rate / (2.f * Count);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztSpeakerNotes, "UnrealZZT.Sound.NoteStream", ZZT_TEST_FLAGS)
bool FZztSpeakerNotes::RunTest(const FString& Parameters)
{
	// Note 0x30 (octave 3, C) is 255 Hz in zztmmo's table (exp(3 ln 2) * 32
	// lands a hair under 256 and truncates); 0x31 is 271.
	TestEqual(TEXT("C in octave 3"), FZztSpeaker::NoteFrequency(0x30), 255);
	TestEqual(TEXT("C# in octave 3"), FZztSpeaker::NoteFrequency(0x31), 271);

	const int32 Rate = 48000;
	FZztSpeaker Speaker(Rate);
	// Two notes, four ticks each: 0x30 then a rest.
	Speaker.Queue(1, {0x30, 4, 0x00, 4});
	TArray<float> Samples;
	const int32 Total = static_cast<int32>(Rate * 9 / 18.2065);
	Samples.SetNumZeroed(Total);
	Speaker.Render(Samples.GetData(), Total);
	const int32 FourTicks = static_cast<int32>(Rate * 4 / 18.2065);
	TestTrue(TEXT("the note sounds at about 255 Hz"), FMath::Abs(MeasureFrequency(Samples, 100, FourTicks - 200, Rate) - 255.f) < 8.f);
	float RestPeak = 0.f;
	for (int32 I = FourTicks + 50; I < 2 * FourTicks - 50; ++I)
	{
		RestPeak = FMath::Max(RestPeak, FMath::Abs(Samples[I]));
	}
	TestEqual(TEXT("the rest is silent"), RestPeak, 0.f);
	TestFalse(TEXT("the tune has ended"), Speaker.IsPlaying());

	// A lower priority does not interrupt a higher one still playing.
	Speaker.Queue(3, {0x30, 50});
	Speaker.Queue(1, {0x40, 50});
	TArray<float> More;
	More.SetNumZeroed(4800);
	Speaker.Render(More.GetData(), 4800);
	TestTrue(TEXT("the higher-priority tune keeps playing"), FMath::Abs(MeasureFrequency(More, 0, 4800, Rate) - 255.f) < 8.f);

	// Muted, nothing sounds and nothing queues.
	Speaker.SetEnabled(false);
	Speaker.Queue(5, {0x30, 10});
	TestFalse(TEXT("muted queues nothing"), Speaker.IsPlaying());
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
