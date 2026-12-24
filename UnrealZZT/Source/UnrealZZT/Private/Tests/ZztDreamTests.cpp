// The dream job's progress copy (dream.ts generationLines) and salvage.
#include "Misc/AutomationTest.h"
#include "ZztDream.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztDreamProgress, "UnrealZZT.Dream.ProgressLines", ZZT_TEST_FLAGS)
bool FZztDreamProgress::RunTest(const FString&)
{
	TestEqual(TEXT("before any progress"), ZztDream::GenerationLines({})[1], FString(TEXT("$Imagining the world...")));
	FZztGenerationJob Job;
	TestTrue(TEXT("parses"), ZztDream::ParseJob(TEXT(
		"{\"status\":\"running\",\"progress\":["
		"{\"stage\":\"planning\"},{\"stage\":\"planning\"},"
		"{\"stage\":\"painting\",\"board\":\"Cave\",\"index\":2,\"total\":5},"
		"{\"stage\":\"painting\",\"board\":\"Cave\",\"detail\":\"x\"},"
		"{\"stage\":\"painting\",\"board\":\"Cave\",\"attempt\":2,\"maxAttempts\":3},"
		"{\"stage\":\"naming\",\"detail\":\"DREAM042\"},"
		"{\"stage\":\"salvaging\",\"board\":\"A board with a remarkably long name indeed\"}]}"), Job));
	const TArray<FString> Lines = ZztDream::GenerationLines(Job.Progress);
	TestEqual(TEXT("twins collapsed"), Lines.Num(), 5);
	if (Lines.Num() == 5)
	{
		TestEqual(TEXT("planning"), Lines[0], FString(TEXT("Imagining the world...")));
		TestEqual(TEXT("placement"), Lines[1], FString(TEXT("Painting board 2 of 5: Cave")));
		// 44 characters, so the 42-column clamp ends it in periods.
		TestEqual(TEXT("attempt"), Lines[2], FString(TEXT("Painting board 2 of 5: Cave (attempt 2 ...")));
		TestEqual(TEXT("naming"), Lines[3], FString(TEXT("Your world is called DREAM042")));
		TestEqual(TEXT("clamped"), Lines[4].Len(), ZztDream::ProgressLineWidth);
		TestTrue(TEXT("with periods"), Lines[4].EndsWith(TEXT("...")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztDreamSalvage, "UnrealZZT.Dream.Salvage", ZZT_TEST_FLAGS)
bool FZztDreamSalvage::RunTest(const FString&)
{
	FZztGenerationJob Job;
	Job.StubbedBoards = {TEXT("Cave"), TEXT("Tower")};
	TestTrue(TEXT("not retryable: nothing to offer"), ZztDream::SalvagedBoards(Job).IsEmpty());
	Job.bRetryable = true;
	TestEqual(TEXT("lost rooms"), ZztDream::SalvagedBoards(Job), FString(TEXT("Cave, Tower")));
	Job.FailedBoard = TEXT("Cave");
	TestEqual(TEXT("the failed board first"), ZztDream::SalvagedBoards(Job), FString(TEXT("Cave")));
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
