// Parsing and board-merging checks against frames recorded from a real server
// (tools/capture_frames.py, saved under Tests/Frames). Run headless with
//   UnrealEditor-Cmd UnrealZZT.uproject -ExecCmds="Automation RunTests UnrealZZT;Quit" -nullrhi -unattended
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ZztBoardModel.h"
#include "ZztProtocol.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	bool LoadFrame(FAutomationTestBase& Test, const TCHAR* Name, FZztFrame& Out, FString& OutType)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Tests"), TEXT("Frames"), Name);
		FString Json;
		if (!FFileHelper::LoadFileToString(Json, *Path))
		{
			Test.AddError(FString::Printf(TEXT("cannot read %s"), *Path));
			return false;
		}
		if (!ZztProtocol::ParseFrame(Json, Out, OutType))
		{
			Test.AddError(FString::Printf(TEXT("%s did not parse as a board frame"), Name));
			return false;
		}
		return true;
	}

	const FZztStatView* FindIn(const TArray<FZztStatView>& Stats, uint32 Id)
	{
		return Stats.FindByPredicate([Id](const FZztStatView& S) { return S.Id == Id; });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztSnapshotParses, "UnrealZZT.Protocol.SnapshotParses", ZZT_TEST_FLAGS)
bool FZztSnapshotParses::RunTest(const FString& Parameters)
{
	FZztFrame Frame;
	FString Type;
	if (!LoadFrame(*this, TEXT("snapshot.json"), Frame, Type))
	{
		return false;
	}
	TestEqual(TEXT("type"), Type, FString(TEXT("snapshot")));
	TestTrue(TEXT("snapshot flag"), Frame.bSnapshot);
	TestTrue(TEXT("stats are a full list"), Frame.bStatsFull);
	TestEqual(TEXT("one cell per board square"), Frame.Cells.Num(), Zzt::BoardWidth * Zzt::BoardHeight);
	TestTrue(TEXT("has you"), Frame.bHasYou);
	TestEqual(TEXT("own stat identity"), static_cast<int64>(Frame.You.StatIdentity), static_cast<int64>(1));
	TestEqual(TEXT("own x"), Frame.You.X, 27);
	TestEqual(TEXT("own y"), Frame.You.Y, 19);

	const FZztStatView* Mine = FindIn(Frame.Stats, Frame.You.StatIdentity);
	if (TestNotNull(TEXT("own stat is listed"), Mine))
	{
		TestEqual(TEXT("own stat is a player"), static_cast<int32>(Mine->Element), static_cast<int32>(Zzt::Player));
		TestEqual(TEXT("own stat x matches you"), Mine->X, Frame.You.X);
		TestEqual(TEXT("own stat y matches you"), Mine->Y, Frame.You.Y);
	}

	// The cell under the player shows the player.
	FZztBoardModel Model;
	Model.Apply(Frame);
	TestEqual(TEXT("cell under the player"), static_cast<int32>(Model.CellUnder(27, 19).Element), static_cast<int32>(Zzt::Player));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztWalkKeepsIdentity, "UnrealZZT.Protocol.WalkKeepsIdentity", ZZT_TEST_FLAGS)
bool FZztWalkKeepsIdentity::RunTest(const FString& Parameters)
{
	FZztBoardModel Model;
	FZztFrame Snapshot;
	FString Type;
	if (!LoadFrame(*this, TEXT("snapshot.json"), Snapshot, Type))
	{
		return false;
	}
	const FZztBoardChanges First = Model.Apply(Snapshot);
	TestTrue(TEXT("first snapshot is a board change"), First.bBoardChanged);
	const int32 StatCount = Model.GetStats().Num();
	TestEqual(TEXT("every stat added"), First.Added.Num(), StatCount);

	const uint32 Me = Snapshot.You.StatIdentity;
	int32 ExpectedX = Snapshot.You.X;
	const TCHAR* Diffs[] = {TEXT("diff_move_1.json"), TEXT("diff_move_2.json"), TEXT("diff_move_3.json")};
	for (int32 Step = 0; Step < UE_ARRAY_COUNT(Diffs); ++Step)
	{
		FZztFrame Diff;
		if (!LoadFrame(*this, Diffs[Step], Diff, Type))
		{
			return false;
		}
		TestEqual(TEXT("type"), Type, FString(TEXT("diff")));
		// Only the first diff after a snapshot resends the whole list.
		TestTrue(TEXT("statsFull only on the first diff"), Diff.bStatsFull == (Step == 0));

		const FZztBoardChanges Changes = Model.Apply(Diff);
		--ExpectedX; // the recording walks west

		TestEqual(TEXT("one move event"), Diff.World.Num(), 1);
		if (Diff.World.Num() == 1)
		{
			const FZztWorldEvent& Ev = Diff.World[0];
			TestEqual(TEXT("event type"), Ev.Type, FString(TEXT("move")));
			TestTrue(TEXT("event names my identity"), Ev.Id == Me);
			TestEqual(TEXT("event from"), Ev.FromX, ExpectedX + 1);
			TestEqual(TEXT("event to"), Ev.X, ExpectedX);
		}
		TestTrue(TEXT("my stat moved"), Changes.Moved.Contains(Me));
		TestEqual(TEXT("nothing added"), Changes.Added.Num(), 0);
		TestEqual(TEXT("nothing removed"), Changes.Removed.Num(), 0);
		TestFalse(TEXT("same board"), Changes.bBoardChanged);
		TestEqual(TEXT("stats kept across delta diffs"), Model.GetStats().Num(), StatCount);

		const FZztStatView* Mine = Model.FindStat(Me);
		if (TestNotNull(TEXT("still tracked"), Mine))
		{
			TestEqual(TEXT("x after step"), Mine->X, ExpectedX);
			TestEqual(TEXT("y unchanged"), Mine->Y, Snapshot.You.Y);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztBoardChangeStartsOver, "UnrealZZT.Protocol.BoardChangeStartsOver", ZZT_TEST_FLAGS)
bool FZztBoardChangeStartsOver::RunTest(const FString& Parameters)
{
	FZztBoardModel Model;
	FZztFrame Snapshot;
	FZztFrame Change;
	FString Type;
	if (!LoadFrame(*this, TEXT("snapshot.json"), Snapshot, Type) ||
		!LoadFrame(*this, TEXT("board_change.json"), Change, Type))
	{
		return false;
	}
	TestEqual(TEXT("type"), Type, FString(TEXT("boardChange")));
	Model.Apply(Snapshot);
	const int32 OldCount = Model.GetStats().Num();

	const FZztBoardChanges Changes = Model.Apply(Change);
	TestTrue(TEXT("board changed"), Changes.bBoardChanged);
	TestNotEqual(TEXT("new board id"), Model.GetBoardId(), Snapshot.BoardId);
	// Identities restart on the new board, so even the player's identity 1 is
	// removed and added again rather than tweened across boards.
	TestEqual(TEXT("every old stat removed"), Changes.Removed.Num(), OldCount);
	TestEqual(TEXT("every new stat added"), Changes.Added.Num(), Change.Stats.Num());
	TestEqual(TEXT("nothing tweened across boards"), Changes.Moved.Num(), 0);
	TestTrue(TEXT("has you"), Change.bHasYou);
	TestNotNull(TEXT("own stat listed on the new board"), Model.FindStat(Change.You.StatIdentity));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztDeltaRules, "UnrealZZT.Protocol.DeltaRules", ZZT_TEST_FLAGS)
bool FZztDeltaRules::RunTest(const FString& Parameters)
{
	FZztBoardModel Model;
	FZztFrame Snapshot;
	Snapshot.bSnapshot = true;
	Snapshot.bStatsFull = true;
	Snapshot.BoardId = 7;
	Snapshot.Stats = {{10, Zzt::Lion, 5, 5}, {11, Zzt::Lion, 6, 5}, {12, Zzt::Gem, 7, 5}};
	Model.Apply(Snapshot);

	// A delta: one gone, one moved, one changed element, one new.
	FZztFrame Diff;
	Diff.BoardId = 7;
	Diff.Stats = {{11, Zzt::Lion, 6, 6}, {12, Zzt::Bullet, 7, 5}, {13, Zzt::Tiger, 1, 1}};
	Diff.StatsGone = {10};
	FZztBoardChanges Changes = Model.Apply(Diff);
	TestTrue(TEXT("removed"), Changes.Removed == TArray<uint32>{10});
	TestTrue(TEXT("moved"), Changes.Moved == TArray<uint32>{11});
	TestTrue(TEXT("restyled"), Changes.Restyled == TArray<uint32>{12});
	TestTrue(TEXT("added"), Changes.Added == TArray<uint32>{13});

	// A full list drops whatever it leaves out.
	FZztFrame Full;
	Full.BoardId = 7;
	Full.bStatsFull = true;
	Full.Stats = {{13, Zzt::Tiger, 1, 1}};
	Changes = Model.Apply(Full);
	TestEqual(TEXT("full list removes the rest"), Changes.Removed.Num(), 2);
	TestEqual(TEXT("one stat left"), Model.GetStats().Num(), 1);

	// A snapshot of the same board keeps identities that are still listed.
	FZztFrame Again = Snapshot;
	Again.Stats = {{13, Zzt::Tiger, 2, 1}};
	Changes = Model.Apply(Again);
	TestFalse(TEXT("same board"), Changes.bBoardChanged);
	TestTrue(TEXT("tiger moved, not re-added"), Changes.Moved == TArray<uint32>{13} && Changes.Added.Num() == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztOutgoingMessages, "UnrealZZT.Protocol.OutgoingMessages", ZZT_TEST_FLAGS)
bool FZztOutgoingMessages::RunTest(const FString& Parameters)
{
	const FString Join = ZztProtocol::JoinMessage(TEXT("Unreal"));
	TestTrue(TEXT("join type"), Join.Contains(TEXT("\"type\":\"join\"")));
	TestTrue(TEXT("join asks for semantic fields"), Join.Contains(TEXT("\"semantic\":true")));

	const FString Input = ZztProtocol::InputMessage(42, 3, Zzt::MaskUp | Zzt::MaskShoot);
	TestTrue(TEXT("input type"), Input.Contains(TEXT("\"type\":\"input\"")));
	TestTrue(TEXT("player id"), Input.Contains(TEXT("\"playerId\":42")));
	TestTrue(TEXT("keymask"), Input.Contains(TEXT("\"keymask\":33")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztAnnouncements, "UnrealZZT.Protocol.Announcements", ZZT_TEST_FLAGS)
bool FZztAnnouncements::RunTest(const FString& Parameters)
{
	FString Type;
	FZztFrame Warning;
	TestTrue(TEXT("announce parses"), ZztProtocol::ParseFrame(TEXT("{\"type\":\"announce\",\"text\":\"Restarting\",\"seconds\":45}"), Warning, Type));
	TestTrue(TEXT("is an announcement"), Warning.bHasAnnounce && !Warning.bBoardState && !Warning.bSessionEnded);
	TestEqual(TEXT("its text"), Warning.AnnounceText, FString(TEXT("Restarting")));
	TestEqual(TEXT("its seconds"), Warning.AnnounceSeconds, 45);
	FZztFrame Kick;
	TestTrue(TEXT("a notice parses"), ZztProtocol::ParseFrame(TEXT("{\"type\":\"moderationNotice\",\"action\":\"kick\",\"text\":\"Out\",\"ended\":true}"), Kick, Type));
	TestTrue(TEXT("a kick ends the session"), Kick.bHasAnnounce && Kick.bSessionEnded);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztReconnecting, "UnrealZZT.Protocol.Reconnecting", ZZT_TEST_FLAGS)
bool FZztReconnecting::RunTest(const FString& Parameters)
{
	// resume.test.mjs: 0.5, 1, 2, 4, 8 and then no longer.
	TestEqual(TEXT("first retry"), ZztProtocol::ReconnectDelay(0), 0.5f);
	TestEqual(TEXT("third retry"), ZztProtocol::ReconnectDelay(2), 2.f);
	TestEqual(TEXT("capped"), ZztProtocol::ReconnectDelay(50), 8.f);

	TestFalse(TEXT("a fresh join names no token"), ZztProtocol::JoinMessage(TEXT("A")).Contains(TEXT("resumeToken")));
	TestTrue(TEXT("a dropped run's join does"), ZztProtocol::JoinMessage(TEXT("A"), FString(), TEXT("abc")).Contains(TEXT("\"resumeToken\":\"abc\"")));
	FZztFrame Snapshot;
	FString Type;
	if (LoadFrame(*this, TEXT("snapshot.json"), Snapshot, Type))
	{
		TestEqual(TEXT("the snapshot's token is kept"), Snapshot.ResumeToken, FString(TEXT("recorded-token")));
	}

	FZztFrame Refusal;
	TestTrue(TEXT("a refusal parses"), ZztProtocol::ParseFrame(
		TEXT("{\"type\":\"event\",\"event\":{\"type\":\"scroll\",\"statId\":-1,\"playerStatId\":-1,\"title\":\"Start crowded\",\"lines\":[\"x\"]}}"), Refusal, Type));
	TestTrue(TEXT("refused before the snapshot"), ZztProtocol::IsJoinRefusal(Refusal, false));
	TestFalse(TEXT("an object talking after it"), ZztProtocol::IsJoinRefusal(Refusal, true));
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
