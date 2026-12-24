// The "Choose a World" window: shelves on an empty query, typed search, and
// the selection's window line (modal.ts worldSearchSections and friends).
#include "Misc/AutomationTest.h"
#include "ZztWorldSearch.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	FZztWorldEntry World(const TCHAR* Name, const TCHAR* Title, const TCHAR* Author, const TCHAR* Kind, int32 Players = 0)
	{
		FZztWorldEntry E;
		E.World = Name;
		E.Id = Name;
		E.Title = Title;
		E.Author = Author;
		E.Kind = Kind;
		E.Players = Players;
		return E;
	}

	FZztWorldSearch Sample()
	{
		FZztWorldSearch S;
		S.Entries = {
			World(TEXT("TOWN"), TEXT("Town of ZZT"), TEXT("Tim Sweeney"), TEXT("classic")),
			World(TEXT("CAVES"), TEXT("Caves of ZZT"), TEXT("Tim Sweeney"), TEXT("classic"), 2),
			World(TEXT("1ENCY3C"), TEXT("1ENCY3C"), TEXT("Unknown"), TEXT("local")),
		};
		return S;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztWorldSearchCurated, "UnrealZZT.WorldSearch.CuratedFirstScreen", ZZT_TEST_FLAGS)
bool FZztWorldSearchCurated::RunTest(const FString&)
{
	FZztWorldSearch S = Sample();
	// No shelves: the local, uncatalogued world waits for a search.
	TestEqual(TEXT("classics only"), S.Matches().Num(), 2);
	S.Shelves = {{TEXT("active"), TEXT("Active now"), {TEXT("1ENCY3C")}}, {TEXT("classics"), TEXT("Classics"), {TEXT("TOWN"), TEXT("CAVES"), TEXT("GONE")}}};
	const TArray<FZztWorldSection> Sections = S.Sections();
	TestEqual(TEXT("two shelves"), Sections.Num(), 2);
	TestEqual(TEXT("missing world dropped"), Sections.Num() == 2 ? Sections[1].Entries.Num() : -1, 2);
	// Shelf titles take a line each: the first entry sits under the first one.
	TestEqual(TEXT("first entry's line"), S.LinePos(), 4);
	S.Move(1);
	// Active now's entry (2 lines), then the Classics title.
	TestEqual(TEXT("second entry's line"), S.LinePos(), 7);
	S.Move(1);
	// TOWN (2 lines) then CAVES, which has a players line of its own.
	TestEqual(TEXT("third entry's line"), S.LinePos(), 9);
	S.Move(5);
	TestEqual(TEXT("clamped to the last"), S.Current() ? S.Current()->World : FString(), FString(TEXT("CAVES")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztWorldSearchTyped, "UnrealZZT.WorldSearch.TypedSearch", ZZT_TEST_FLAGS)
bool FZztWorldSearchTyped::RunTest(const FString&)
{
	FZztWorldSearch S = Sample();
	for (const TCHAR Ch : FString(TEXT("sweeney caves")))
	{
		S.Type(Ch);
	}
	TestEqual(TEXT("every term must match"), S.Matches().Num(), 1);
	TestEqual(TEXT("found"), S.Current() ? S.Current()->World : FString(), FString(TEXT("CAVES")));
	S.Query.Reset();
	S.Type(TEXT('1'));
	TestEqual(TEXT("typing reaches local worlds"), S.Current() ? S.Current()->World : FString(), FString(TEXT("1ENCY3C")));
	S.Type(TEXT('x'));
	const TArray<FString> Lines = S.Lines();
	TestEqual(TEXT("no match message"), Lines.Num() > 2 ? Lines[2] : FString(), FString(TEXT("  No matching worlds.")));
	TestTrue(TEXT("backspace"), S.Backspace());
	TestEqual(TEXT("query"), S.Query, FString(TEXT("1")));
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
