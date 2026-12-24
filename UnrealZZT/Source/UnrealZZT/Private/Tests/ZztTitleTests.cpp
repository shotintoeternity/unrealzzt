// The title screen's server reads: the Server-Sent Events framing of
// /api/title/stream and the /api/worlds list.
#include "Misc/AutomationTest.h"
#include "ZztTitle.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztTitleStreamEventsTest, "UnrealZZT.Title.StreamEvents", ZZT_TEST_FLAGS)
bool FZztTitleStreamEventsTest::RunTest(const FString&)
{
	// Two whole events and the start of a third, split mid-line by the network.
	FString Buffer = TEXT("data: [{\"x\":1}]\n\ndata: [{\"x\":2}]\r\n\r\ndata: [{\"x\"");
	TArray<FString> Events = UZztTitle::TakeEvents(Buffer);
	TestEqual(TEXT("whole events"), Events.Num(), 2);
	if (Events.Num() == 2)
	{
		TestEqual(TEXT("first"), Events[0], FString(TEXT("[{\"x\":1}]")));
		TestEqual(TEXT("second, CRLF framing"), Events[1], FString(TEXT("[{\"x\":2}]")));
	}
	TestEqual(TEXT("partial kept"), Buffer, FString(TEXT("data: [{\"x\"")));
	Buffer += TEXT(":3}]\n\n");
	Events = UZztTitle::TakeEvents(Buffer);
	TestEqual(TEXT("completed"), Events.Num(), 1);
	TestTrue(TEXT("drained"), Buffer.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztTitleWorldListTest, "UnrealZZT.Title.WorldList", ZZT_TEST_FLAGS)
bool FZztTitleWorldListTest::RunTest(const FString&)
{
	const TArray<FZztWorldEntry> Worlds = UZztTitle::ParseWorlds(TEXT(
		"{\"worlds\":[{\"world\":\"TOWN\",\"title\":\"Town of ZZT\",\"author\":\"Tim Sweeney\",\"created\":\"1991\",\"players\":2,\"playCount\":5},"
		"{\"world\":\"CAVES\"},\"DUNGEONS (1 players)\"]}"));
	TestEqual(TEXT("count"), Worlds.Num(), 3);
	if (Worlds.Num() == 3)
	{
		TestEqual(TEXT("title"), Worlds[0].Title, FString(TEXT("Town of ZZT")));
		TestEqual(TEXT("players"), Worlds[0].Players, 2);
		TestEqual(TEXT("plays"), Worlds[0].PlayCount, 5);
		// world_list.ts normalizeWorldEntries' fallbacks.
		TestEqual(TEXT("title falls back to the file"), Worlds[1].Title, FString(TEXT("CAVES")));
		TestEqual(TEXT("unknown author"), Worlds[1].Author, FString(TEXT("Unknown")));
		TestEqual(TEXT("bare string"), Worlds[2].World, FString(TEXT("DUNGEONS")));
	}
	return true;
}

#endif
