// Scroll parsing and answering, on a scroll recorded from TOWN
// (tools/capture_scroll.py) and on hand-built lines. A scroll left unanswered
// freezes the player server-side, so the reply rules are what matter here.
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ZztProtocol.h"
#include "ZztScroll.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	FZztProtocolEvent MakeScroll(int32 StatId, int32 PlayerStatId, TArray<FString> Lines)
	{
		FZztProtocolEvent Ev;
		Ev.Type = TEXT("scroll");
		Ev.StatId = StatId;
		Ev.PlayerStatId = PlayerStatId;
		Ev.Title = TEXT("Test");
		Ev.Lines = MoveTemp(Lines);
		return Ev;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztRecordedScroll, "UnrealZZT.Scroll.RecordedTownScroll", ZZT_TEST_FLAGS)
bool FZztRecordedScroll::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Tests"), TEXT("Frames"), TEXT("scroll.json"));
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		AddError(FString::Printf(TEXT("cannot read %s"), *Path));
		return false;
	}
	FZztFrame Frame;
	FString Type;
	if (!TestTrue(TEXT("parses"), ZztProtocol::ParseFrame(Json, Frame, Type)))
	{
		return false;
	}
	TestEqual(TEXT("arrives in a diff"), Type, FString(TEXT("diff")));
	const FZztProtocolEvent* Scroll = Frame.Events.FindByPredicate([](const FZztProtocolEvent& E) { return E.Type == TEXT("scroll"); });
	if (!TestNotNull(TEXT("has a scroll event"), Scroll))
	{
		return false;
	}
	TestEqual(TEXT("title"), Scroll->Title, FString(TEXT("Town of ZZT")));
	TestEqual(TEXT("object stat"), Scroll->StatId, 3);
	TestEqual(TEXT("reader is the recording player"), Scroll->PlayerStatId, 0);
	TestEqual(TEXT("line count"), Scroll->Lines.Num(), 40);

	FZztScrollQueue Queue;
	TestFalse(TEXT("another player's touch is not shown"), Queue.Offer(*Scroll, 5));
	TestTrue(TEXT("my touch is shown"), Queue.Offer(*Scroll, 0));
	const FZztScroll* Open = Queue.Current();
	if (TestNotNull(TEXT("open"), Open))
	{
		const FZztScrollLine& First = Open->Lines[0];
		TestTrue(TEXT("$ line is centered"), First.bCentered);
		TestEqual(TEXT("$ is not drawn"), First.Text, FString(TEXT("Welcome to the Town of ZZT!")));
	}
	// The cursor stops at the last line.
	Queue.MoveCursor(1000);
	TestEqual(TEXT("cursor clamps"), Queue.Current()->Cursor, 39);

	const FZztScrollReply Reply = Queue.Choose();
	TestEqual(TEXT("reply names the object"), Reply.StatId, 3);
	TestTrue(TEXT("no hyperlink here, so a plain dismiss"), Reply.Label.IsEmpty());
	TestFalse(TEXT("closed"), Queue.IsOpen());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztScrollLines, "UnrealZZT.Scroll.LineMarkup", ZZT_TEST_FLAGS)
bool FZztScrollLines::RunTest(const FString& Parameters)
{
	FZztScrollLine Link = FZztScrollLine::Parse(TEXT("!shop;Buy a torch"));
	TestTrue(TEXT("hyperlink"), Link.bHyperlink);
	TestEqual(TEXT("hyperlink label"), Link.Label, FString(TEXT("shop")));
	TestEqual(TEXT("hyperlink text"), Link.Text, FString(TEXT("Buy a torch")));

	// No ';': Pascal's Pos is 0, so the whole line shows and the label is
	// everything after '!'.
	FZztScrollLine Bare = FZztScrollLine::Parse(TEXT("!shop"));
	TestEqual(TEXT("bare hyperlink text"), Bare.Text, FString(TEXT("!shop")));
	TestEqual(TEXT("bare hyperlink label"), Bare.Label, FString(TEXT("shop")));

	FZztScrollLine Colon = FZztScrollLine::Parse(TEXT(":hidden;Shown in white"));
	TestFalse(TEXT("colon line is no hyperlink"), Colon.bHyperlink);
	TestTrue(TEXT("colon line is bold"), Colon.bBold);
	TestEqual(TEXT("colon text"), Colon.Text, FString(TEXT("Shown in white")));

	FZztScrollLine Plain = FZztScrollLine::Parse(TEXT("  plain text; with a semicolon"));
	TestFalse(TEXT("plain is not bold"), Plain.bBold);
	TestEqual(TEXT("plain text is untouched"), Plain.Text, FString(TEXT("  plain text; with a semicolon")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztScrollReplies, "UnrealZZT.Scroll.Replies", ZZT_TEST_FLAGS)
bool FZztScrollReplies::RunTest(const FString& Parameters)
{
	FZztScrollQueue Queue;
	// A board-wide scroll (no reader) is shown to everyone.
	TestTrue(TEXT("board-wide shown"), Queue.Offer(MakeScroll(7, -1, {TEXT("Hello"), TEXT("!yes;Yes"), TEXT("!-help;Help file")}), 2));
	TestTrue(TEXT("second queued"), Queue.Offer(MakeScroll(9, 2, {TEXT("Second")}), 2));

	// Enter on a hyperlink sends its label.
	Queue.MoveCursor(1);
	FZztScrollReply Reply = Queue.Choose();
	TestEqual(TEXT("first answered first"), Reply.StatId, 7);
	TestEqual(TEXT("hyperlink label sent"), Reply.Label, FString(TEXT("yes")));

	// The next scroll opens once the first is answered, cursor at the top.
	if (TestNotNull(TEXT("second now open"), Queue.Current()))
	{
		TestEqual(TEXT("second is the next object"), Queue.Current()->StatId, 9);
		TestEqual(TEXT("cursor starts at the top"), Queue.Current()->Cursor, 0);
	}
	Reply = Queue.Cancel();
	TestEqual(TEXT("escape answers it"), Reply.StatId, 9);
	TestTrue(TEXT("escape is a plain dismiss"), Reply.Label.IsEmpty());
	TestFalse(TEXT("queue empty"), Queue.IsOpen());

	// A help-file link closes like a dismiss: this client shows no help files.
	Queue.Offer(MakeScroll(7, -1, {TEXT("!-help;Help file")}), 2);
	Reply = Queue.Choose();
	TestTrue(TEXT("help link sends no label"), Reply.Label.IsEmpty());

	// Nothing open: nothing to answer.
	Reply = Queue.Choose();
	TestEqual(TEXT("no reply owed"), Reply.StatId, -1);

	// A lone event message parses as UI only.
	FZztFrame Frame;
	FString Type;
	TestTrue(TEXT("event message parses"), ZztProtocol::ParseFrame(
		TEXT("{\"type\":\"event\",\"event\":{\"type\":\"scroll\",\"statId\":4,\"playerStatId\":-1,\"title\":\"T\",\"lines\":[\"a\"]}}"), Frame, Type));
	TestFalse(TEXT("carries no board state"), Frame.bBoardState);
	TestEqual(TEXT("one event"), Frame.Events.Num(), 1);

	const FString Message = ZztProtocol::ScrollReplyMessage(42, 7, TEXT("yes"));
	TestTrue(TEXT("reply type"), Message.Contains(TEXT("\"type\":\"scrollReply\"")));
	TestTrue(TEXT("reply stat"), Message.Contains(TEXT("\"statId\":7")));
	TestTrue(TEXT("reply label"), Message.Contains(TEXT("\"label\":\"yes\"")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztScrollPickerSteps, "UnrealZZT.Scroll.PickerStepsByEntry", ZZT_TEST_FLAGS)
bool FZztScrollPickerSteps::RunTest(const FString&)
{
	FZztScrollQueue Queue;
	FString Picked;
	Queue.OfferLines(TEXT("Choose a World"),
		{TEXT("$Choose a world"), TEXT(""), TEXT("!TOWN;  TOWN"), TEXT("  by Tim"), TEXT("!CAVES;  CAVES"), TEXT("  by Tim"), TEXT("   (2 players currently online)")},
		2, [&Picked](const FString& Label) { Picked = Label; });
	Queue.MoveCursor(1);
	TestEqual(TEXT("down lands on the next world"), Queue.Current()->Cursor, 4);
	Queue.MoveCursor(1);
	TestEqual(TEXT("no world below: stays"), Queue.Current()->Cursor, 4);
	Queue.MoveCursor(-1);
	TestEqual(TEXT("up lands on the first world"), Queue.Current()->Cursor, 2);
	Queue.MoveCursor(1);
	Queue.Choose();
	TestEqual(TEXT("Enter picks it"), Picked, FString(TEXT("CAVES")));
	TestFalse(TEXT("closed"), Queue.IsOpen());
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
