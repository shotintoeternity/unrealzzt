// The sample frames zztmmo writes for clients outside its repository
// (fixtures/protocol there, copied to Tests/Contract by tools/parity.py sync).
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ZztProtocol.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	bool LoadContract(FAutomationTestBase& Test, const FString& Name, FZztFrame& Out)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Tests"), TEXT("Contract"), Name);
		FString Json;
		if (!FFileHelper::LoadFileToString(Json, *Path))
		{
			Test.AddError(FString::Printf(TEXT("cannot read %s"), *Path));
			return false;
		}
		FString Type;
		if (!ZztProtocol::ParseFrame(Json, Out, Type))
		{
			Test.AddError(FString::Printf(TEXT("%s did not parse"), *Name));
			return false;
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztContractSnapshots, "UnrealZZT.Contract.Snapshots", ZZT_TEST_FLAGS)
bool FZztContractSnapshots::RunTest(const FString& Parameters)
{
	FZztFrame Lit;
	FZztFrame Dark;
	FZztFrame Change;
	if (!LoadContract(*this, TEXT("snapshot.json"), Lit) || !LoadContract(*this, TEXT("snapshot_dark.json"), Dark)
		|| !LoadContract(*this, TEXT("board_change.json"), Change))
	{
		return false;
	}
	TestEqual(TEXT("protocol version"), Lit.Protocol, Zzt::ProtocolVersion);
	TestTrue(TEXT("no warning for it"), ZztProtocol::VersionWarning(Lit.Protocol).IsEmpty());
	TestFalse(TEXT("lit board"), Lit.bDark);
	TestTrue(TEXT("dark board"), Dark.bDark);
	TestTrue(TEXT("board change"), Change.bBoardChange && Change.bDark);
	TestEqual(TEXT("name"), Lit.You.Name, FString(TEXT("Ana")));
	TestEqual(TEXT("color"), Lit.You.Color, FString(TEXT("#2040c0")));
	TestTrue(TEXT("own identity"), Lit.You.StatIdentity != 0);
	TestTrue(TEXT("a lit lion is listed"), Lit.Stats.ContainsByPredicate([](const FZztStatView& S) { return S.Element == Zzt::Lion; }));
	TestFalse(TEXT("a lion in the dark is not"), Dark.Stats.ContainsByPredicate([](const FZztStatView& S) { return S.Element == Zzt::Lion; }));
	TestTrue(TEXT("sidebar"), Lit.bHasHud && Lit.Hud.Health == 100);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztContractWorldEvents, "UnrealZZT.Contract.WorldEvents", ZZT_TEST_FLAGS)
bool FZztContractWorldEvents::RunTest(const FString& Parameters)
{
	for (const TCHAR* Kind : {TEXT("move"), TEXT("push"), TEXT("transport"), TEXT("shoot"), TEXT("destroy"), TEXT("explode")})
	{
		FZztFrame Frame;
		if (!LoadContract(*this, FString::Printf(TEXT("diff_%s.json"), Kind), Frame))
		{
			continue;
		}
		const FZztWorldEvent* Event = Frame.World.FindByPredicate([Kind](const FZztWorldEvent& E) { return E.Type == Kind; });
		if (TestNotNull(Kind, Event))
		{
			TestTrue(TEXT("it names an element"), Event->Element != 0);
			TestTrue(TEXT("it names both squares"), Event->FromX > 0 && Event->FromY > 0 && Event->X > 0 && Event->Y > 0);
		}
	}
	FZztFrame Gone;
	if (LoadContract(*this, TEXT("diff_stats_gone.json"), Gone))
	{
		TestTrue(TEXT("a stat gone"), Gone.StatsGone == TArray<uint32>{2});
		TestFalse(TEXT("a partial list"), Gone.bStatsFull);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztContractUiEvents, "UnrealZZT.Contract.UiEvents", ZZT_TEST_FLAGS)
bool FZztContractUiEvents::RunTest(const FString& Parameters)
{
	FZztFrame Scroll;
	FZztFrame Sound;
	if (!LoadContract(*this, TEXT("event_scroll.json"), Scroll) || !LoadContract(*this, TEXT("event_sound.json"), Sound))
	{
		return false;
	}
	if (TestEqual(TEXT("one scroll"), Scroll.Events.Num(), 1))
	{
		TestEqual(TEXT("scroll title"), Scroll.Events[0].Title, FString(TEXT("Sign")));
		TestEqual(TEXT("scroll lines"), Scroll.Events[0].Lines.Num(), 2);
		TestEqual(TEXT("scroll reader"), Scroll.Events[0].PlayerStatId, 0);
	}
	if (TestEqual(TEXT("one sound"), Sound.Events.Num(), 1))
	{
		TestTrue(TEXT("sound notes"), Sound.Events[0].Notes == TArray<uint8>{0x20, 0x01});
		TestEqual(TEXT("sound priority"), Sound.Events[0].Priority, 2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztContractVersionWarning, "UnrealZZT.Contract.VersionWarning", ZZT_TEST_FLAGS)
bool FZztContractVersionWarning::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("an older server"), ZztProtocol::VersionWarning(0).Contains(TEXT("older")));
	TestTrue(TEXT("a newer server"), ZztProtocol::VersionWarning(Zzt::ProtocolVersion + 1).Contains(TEXT("newer")));
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
