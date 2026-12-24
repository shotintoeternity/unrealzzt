// The board editor's client half: reading the session's messages, the
// sidebar it draws, the collaborator legend and the program editor's keys.
#include "InputCoreTypes.h"
#include "Misc/AutomationTest.h"
#include "ZztEditor.h"
#include "ZztTextScreen.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	FString RowText(const FZztTextScreen& Screen, int32 X, int32 Y, int32 Len)
	{
		FString Out;
		for (int32 I = 0; I < Len; ++I)
		{
			Out.AppendChar(static_cast<TCHAR>(Screen.At(X + I, Y).Ch));
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztEditorParseSnapshot, "UnrealZZT.Editor.ParseSnapshot", ZZT_TEST_FLAGS)
bool FZztEditorParseSnapshot::RunTest(const FString&)
{
	FZztEditorMessage M;
	TestFalse(TEXT("a game frame is not the editor's"), ZztEditor::ParseMessage(TEXT("{\"type\":\"snapshot\"}"), M));
	TestTrue(TEXT("parses"), ZztEditor::ParseMessage(TEXT(
		"{\"type\":\"editorSnapshot\",\"memberId\":\"m1\",\"boardId\":2,"
		"\"screen\":[{\"x\":3,\"y\":4,\"ch\":219,\"color\":14}],"
		"\"inspect\":{\"x\":30,\"y\":12,\"elementId\":36,\"element\":\"Object\",\"character\":2,\"color\":15,\"hasStat\":true,\"statId\":3,\"p1\":1,"
		"\"param1Name\":\"Character?\",\"paramTextName\":\"Edit Program\"},"
		"\"properties\":{\"boardId\":2,\"boardName\":\"Cave\",\"worldName\":\"TOWN\",\"maxShots\":10,\"isDark\":true,"
		"\"neighborBoards\":[0,1,0,3],\"timeLimitSec\":60,\"boards\":[{\"id\":0,\"name\":\"Title\"},{\"id\":2,\"name\":\"Cave\"}]},"
		"\"menus\":[{\"key\":\"F1\",\"title\":\"Items\",\"items\":[{\"elementId\":4,\"name\":\"Player\",\"shortcut\":\"Z\",\"character\":2,\"color\":31,\"categoryName\":\"Items:\"}]}],"
		"\"presence\":[{\"id\":\"m1\",\"name\":\"me\",\"color\":12,\"boardId\":2,\"x\":30,\"y\":12}],"
		"\"resumeToken\":\"tok\"}"), M));
	TestEqual(TEXT("type"), M.Type, FString(TEXT("editorSnapshot")));
	TestEqual(TEXT("member"), M.MemberId, FString(TEXT("m1")));
	TestTrue(TEXT("a screen"), M.bHasScreen);
	TestEqual(TEXT("one cell"), M.Cells.Num(), 1);
	TestEqual(TEXT("its glyph"), static_cast<int32>(M.Cells[0].Ch), 219);
	TestEqual(TEXT("inspected element"), M.Inspect.Element, FString(TEXT("Object")));
	TestEqual(TEXT("stat id"), M.Inspect.StatId, 3);
	TestEqual(TEXT("board name"), M.Properties.BoardName, FString(TEXT("Cave")));
	TestTrue(TEXT("dark"), M.Properties.bIsDark);
	TestEqual(TEXT("east exit"), M.Properties.NeighborBoards[3], 3);
	TestEqual(TEXT("two boards"), M.Properties.Boards.Num(), 2);
	TestTrue(TEXT("menus"), M.bHasMenus);
	TestEqual(TEXT("shortcut"), M.Menus[0].Items[0].Shortcut, FString(TEXT("Z")));
	TestEqual(TEXT("presence board"), M.Presence[0].BoardId, 2);
	TestEqual(TEXT("token"), M.ResumeToken, FString(TEXT("tok")));

	// statId is omitted when zero: the player's stat reads as none.
	FZztEditorMessage Player;
	ZztEditor::ParseMessage(TEXT("{\"type\":\"editorInspect\",\"inspect\":{\"x\":5,\"y\":5,\"hasStat\":true}}"), Player);
	TestEqual(TEXT("no stat id"), Player.Inspect.StatId, -1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztEditorMessages, "UnrealZZT.Editor.OutgoingMessages", ZZT_TEST_FLAGS)
bool FZztEditorMessages::RunTest(const FString&)
{
	TestEqual(TEXT("first entry has no token"), ZztEditor::EnterMessage(TEXT("TOWN"), FString()), FString(TEXT("{\"type\":\"editorEnter\",\"world\":\"TOWN\"}")));
	TestTrue(TEXT("a re-entry carries it"), ZztEditor::EnterMessage(TEXT("TOWN"), TEXT("abc")).Contains(TEXT("\"resumeToken\":\"abc\"")));
	FZztEditorBrush Brush;
	const FString Edit = ZztEditor::EditMessage(TEXT("place"), 3, 4, Brush);
	TestTrue(TEXT("edit op"), Edit.Contains(TEXT("\"op\":\"place\"")));
	TestTrue(TEXT("edit brush"), Edit.Contains(TEXT("\"element\":21")));
	FZztEditorLease Board;
	Board.Kind = TEXT("board");
	Board.BoardId = 2;
	TestFalse(TEXT("a board lease names no stat"), ZztEditor::LeaseMessage(TEXT("request"), Board).Contains(TEXT("statId")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztEditorSidebar, "UnrealZZT.Editor.Sidebar", ZZT_TEST_FLAGS)
bool FZztEditorSidebar::RunTest(const FString&)
{
	FZztTextScreen Screen;
	Screen.Clear();
	FZztEditorInspect Inspect;
	Inspect.Element = TEXT("Empty");
	FZztEditorBrush Brush;
	ZztEditor::FSidebarOverlays Overlays;
	ZztEditor::DrawSidebar(Screen, Inspect, Brush, false, false, Overlays);
	TestEqual(TEXT("banner"), RowText(Screen, 62, 1, 15), FString(TEXT("  ZZT Editor   ")));
	TestEqual(TEXT("plot row"), RowText(Screen, 68, 15, 5), FString(TEXT(" Plot")));
	TestEqual(TEXT("colour"), RowText(Screen, 72, 19, 6), FString(TEXT("Yellow")));
	TestEqual(TEXT("mode"), RowText(Screen, 68, 24, 11), FString(TEXT("Drawing off")));
	// The solid pattern is selected: the arrow sits over the first slot.
	TestEqual(TEXT("pattern arrow"), static_cast<int32>(Screen.At(62, 21).Ch), 0x1F);

	// F4 text entry blinks its mode, as drawing on does.
	ZztEditor::DrawSidebar(Screen, Inspect, Brush, false, true, Overlays);
	TestEqual(TEXT("text entry"), RowText(Screen, 68, 24, 11), FString(TEXT("Text entry ")));
	TestEqual(TEXT("its colour"), static_cast<int32>(Screen.At(68, 24).Color), 0x9E);

	// The F1 picker lists its elements over rows 3-20.
	FZztEditorMenu Menu;
	Menu.Items.Add({4, TEXT("Player"), TEXT("Z"), 0x02, 0x1F, TEXT("Items:")});
	Overlays.CategoryMenu = &Menu;
	ZztEditor::DrawSidebar(Screen, Inspect, Brush, false, false, Overlays);
	TestEqual(TEXT("category"), RowText(Screen, 65, 4, 6), FString(TEXT("Items:")));
	TestEqual(TEXT("badge"), RowText(Screen, 61, 5, 3), FString(TEXT(" Z ")));
	TestEqual(TEXT("name"), RowText(Screen, 65, 5, 6), FString(TEXT("Player")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztEditorLegend, "UnrealZZT.Editor.PresenceLegend", ZZT_TEST_FLAGS)
bool FZztEditorLegend::RunTest(const FString&)
{
	TArray<FZztEditorPresence> Presence = {
		{TEXT("c"), TEXT("zed"), 0x0C, 1, 5, 5},
		{TEXT("a"), TEXT("me"), 0x0A, 1, 3, 3},
		{TEXT("b"), TEXT("amy"), 0x0B, 1, 4, 4},
		{TEXT("d"), TEXT("bob"), 0x0D, 2, 4, 4},
	};
	TArray<ZztEditor::FLegendEntry> Here;
	TArray<ZztEditor::FLegendEntry> Elsewhere;
	ZztEditor::PresenceLegend(Presence, TEXT("a"), 1, Here, Elsewhere);
	TestEqual(TEXT("here"), Here.Num(), 3);
	TestEqual(TEXT("me first"), Here[0].Name, FString(TEXT("me")));
	TestTrue(TEXT("marked as me"), Here[0].bSelf);
	TestEqual(TEXT("drawn white"), static_cast<int32>(Here[0].Color), 0x0F);
	TestEqual(TEXT("then by name"), Here[1].Name, FString(TEXT("amy")));
	TestEqual(TEXT("elsewhere"), Elsewhere.Num(), 1);
	TestEqual(TEXT("on another board"), Elsewhere[0].Name, FString(TEXT("bob")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztEditorCursor, "UnrealZZT.Editor.Cursor", ZZT_TEST_FLAGS)
bool FZztEditorCursor::RunTest(const FString&)
{
	TArray<FZztCell> Board;
	Board.Init(FZztCell(), ZztEditor::BoardCols * ZztEditor::Rows);
	Board[2 * ZztEditor::BoardCols + 4].Ch = 0x02;
	TArray<FZztEditorPresence> Presence = {{TEXT("o"), TEXT("other"), 0x0C, 2, 10, 10}, {TEXT("x"), TEXT("far"), 0x0D, 7, 11, 11}};
	FZztTextScreen Screen;
	Screen.Clear();
	ZztEditor::DrawBoard(Screen, Board, 0, 5, 3, Presence, TEXT("me"), 2);
	TestEqual(TEXT("the tile phase shows the tile"), static_cast<int32>(Screen.At(4, 2).Ch), 0x02);
	ZztEditor::DrawBoard(Screen, Board, 1, 5, 3, Presence, TEXT("me"), 2);
	TestEqual(TEXT("the cross"), static_cast<int32>(Screen.At(4, 2).Ch), static_cast<int32>(ZztEditor::CursorChar));
	TestEqual(TEXT("a collaborator in their colour"), static_cast<int32>(Screen.At(9, 9).Color), 0x0C);
	TestNotEqual(TEXT("not one on another board"), static_cast<int32>(Screen.At(10, 10).Ch), static_cast<int32>(ZztEditor::CursorChar));
	TestEqual(TEXT("text colour"), static_cast<int32>(ZztEditor::TextRenderColor(0x0E)), 0x6F);
	TestEqual(TEXT("white text"), static_cast<int32>(ZztEditor::TextRenderColor(0x0F)), 0x0F);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztEditorStatPrompt, "UnrealZZT.Editor.StatPrompt", ZZT_TEST_FLAGS)
bool FZztEditorStatPrompt::RunTest(const FString&)
{
	FZztEditorInspect Inspect;
	Inspect.bHasStat = true;
	Inspect.StatId = 4;
	Inspect.Element = TEXT("Passage");
	Inspect.ParamBoardName = TEXT("Room thru passage?");
	Inspect.P3 = 2;
	FZztStatPrompt Passage = ZztEditor::BuildStatPrompt({}, Inspect);
	TestEqual(TEXT("one prompt"), Passage.Items.Num(), 1);
	TestTrue(TEXT("a board"), Passage.Items[0].Kind == EZztStatItemKind::Board);

	FZztEditorInspect Tiger;
	Tiger.bHasStat = true;
	Tiger.StatId = 5;
	Tiger.Param1Name = TEXT("Intelligence?");
	Tiger.Param2Name = TEXT("Firing rate?");
	Tiger.ParamBulletTypeName = TEXT("Firing type?");
	Tiger.P2 = 0x83;
	FZztStatPrompt Prompt = ZztEditor::BuildStatPrompt({}, Tiger);
	TestEqual(TEXT("three prompts"), Prompt.Items.Num(), 3);
	TestEqual(TEXT("rate without the star bit"), Prompt.Items[1].Value, 3);
	TestEqual(TEXT("stars"), Prompt.Items[2].Selected, 1);

	FZztEditorInspect Object;
	Object.bHasStat = true;
	Object.StatId = 6;
	Object.Param1Name = TEXT("Character?");
	Object.ParamTextName = TEXT("Edit Program");
	FZztStatPrompt Code = ZztEditor::BuildStatPrompt({}, Object);
	TestTrue(TEXT("a character"), Code.Items[0].Kind == EZztStatItemKind::Character);
	TestTrue(TEXT("then the program"), Code.Items[1].Kind == EZztStatItemKind::Program);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztEditorProgram, "UnrealZZT.Editor.ProgramEditor", ZZT_TEST_FLAGS)
bool FZztEditorProgram::RunTest(const FString&)
{
	FZztProgramEditor Program;
	Program.Lines = {TEXT("@bob")};
	Program.CharPos = 5;
	Program.Key(EKeys::Enter, false);
	TestEqual(TEXT("Enter opens a line"), Program.Lines.Num(), 2);
	TestEqual(TEXT("on it"), Program.LinePos, 2);
	Program.Char(TEXT('#'));
	Program.Char(TEXT('e'));
	TestEqual(TEXT("typed"), Program.Lines[1], FString(TEXT("#e")));
	Program.Key(EKeys::BackSpace, false);
	TestEqual(TEXT("erased"), Program.Lines[1], FString(TEXT("#")));
	Program.Key(EKeys::Y, true);
	TestEqual(TEXT("Ctrl+Y deletes the line"), Program.Lines.Num(), 1);
	TestEqual(TEXT("Escape saves"), static_cast<int32>(Program.Key(EKeys::Escape, false)), static_cast<int32>(FZztProgramEditor::EResult::Close));
	TestEqual(TEXT("a plain Y is a character"), static_cast<int32>(Program.Key(EKeys::Y, false)), static_cast<int32>(FZztProgramEditor::EResult::Ignore));
	return true;
}

#endif
