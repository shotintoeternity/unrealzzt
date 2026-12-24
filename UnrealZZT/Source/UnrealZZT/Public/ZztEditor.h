// The board editor (zztmmo's E): the client half of the server's editor
// session. The session owns the world; this holds what the client keeps
// around it (the cursor, the brush, the open menus), reads the session's
// messages, and draws the editor chrome (editor.ts drawEditorSidebar).
// Plain data, tested on its own; the game mode drives it and ZztHud draws it.
#pragma once

#include "CoreMinimal.h"
#include "ZztProtocol.h"

class FZztTextScreen;
class FJsonObject;

// What the session says about one board cell (EditorTileInspect).
struct FZztEditorInspect
{
	int32 X = 30;
	int32 Y = 12;
	int32 ElementId = 0;
	FString Element;
	uint8 Character = 32;
	uint8 Color = 0x0F;
	bool bHasStat = false;
	int32 StatId = -1;
	int32 P1 = 0;
	int32 P2 = 0;
	int32 P3 = 0;
	int32 StepX = 0;
	int32 StepY = 0;
	int32 Cycle = 0;
	FString Param1Name;
	FString Param2Name;
	FString ParamBulletTypeName;
	FString ParamBoardName;
	FString ParamDirName;
	FString ParamTextName;
};

struct FZztEditorBoardOption
{
	int32 Id = 0;
	FString Name;
};

// Board Information plus the world's board list (EditorProperties).
struct FZztEditorProperties
{
	int32 BoardId = 0;
	FString BoardName;
	FString WorldName;
	int32 MaxShots = 0;
	bool bIsDark = false;
	int32 NeighborBoards[4] = {0, 0, 0, 0};
	bool bReenterWhenZapped = false;
	int32 TimeLimitSec = 0;
	TArray<FZztEditorBoardOption> Boards;
};

// One element of an F1/F2/F3 category (EditorElementItem).
struct FZztEditorElementItem
{
	int32 ElementId = 0;
	FString Name;
	FString Shortcut;
	uint8 Character = 0;
	uint8 Color = 0;
	FString CategoryName;
};

struct FZztEditorMenu
{
	FString Key;
	FString Title;
	TArray<FZztEditorElementItem> Items;
};

// Another member's cursor. BoardId is -1 when the server did not say.
struct FZztEditorPresence
{
	FString Id;
	FString Name;
	uint8 Color = 0;
	int32 BoardId = -1;
	int32 X = 0;
	int32 Y = 0;
};

struct FZztEditorBrush
{
	int32 Element = 21;
	uint8 Character = 0xDB;
	uint8 Color = 0x0E;
	bool bCopied = false;
};

// A board or stat lease: asked for before a dialog that changes the board,
// so two members never edit the same board settings or stat at once.
struct FZztEditorLease
{
	FString Op;
	FString Kind;
	int32 BoardId = 0;
	int32 StatId = -1;
	FString HolderId;
	FString HolderName;
	FString Error;

	bool Matches(const FZztEditorLease& Other) const
	{
		return Kind == Other.Kind && BoardId == Other.BoardId && StatId == Other.StatId;
	}
};

struct FZztOopLabel
{
	FString Name;
	int32 Line = 0;
};

struct FZztOopWarning
{
	int32 Line = 0;
	FString Message;
};

// One message from the editor session, whatever its type; only the fields
// that type carries are filled in.
struct FZztEditorMessage
{
	FString Type;
	FString MemberId;
	bool bReadOnly = false;
	bool bHasBoardId = false;
	int32 BoardId = 0;
	bool bHasScreen = false;
	TArray<FZztCell> Cells; // "screen" or "cells", 0-based
	bool bHasInspect = false;
	FZztEditorInspect Inspect;
	bool bHasProperties = false;
	FZztEditorProperties Properties;
	bool bHasMenus = false;
	TArray<FZztEditorMenu> Menus;
	bool bHasPresence = false;
	TArray<FZztEditorPresence> Presence; // "presence" or "members"
	FString ResumeToken;
	FZztEditorLease Lease;
	int32 StatId = -1;
	FString Prompt;
	TArray<FString> Lines;
	TArray<FZztOopLabel> Labels;
	TArray<FZztOopWarning> Warnings;
	FString Name;
	FString Data; // base64 file bytes
	FString World;
	FString Error;
};

// EditorEditStatSettings' prompts, edited in place on the sidebar.
enum class EZztStatItemKind : uint8
{
	Slider,
	Character,
	Choice,
	Board,
	Program,
};

struct FZztStatPromptItem
{
	EZztStatItemKind Kind = EZztStatItemKind::Slider;
	FString Field;
	FString Label;
	int32 Value = 0;
	FString StartChar = TEXT("1");
	FString EndChar = TEXT("9");
	TArray<FString> Choices;
	TArray<int32> Values;
	int32 Selected = 0;
	int32 StatId = -1;
};

struct FZztStatPrompt
{
	FString CategoryName;
	FString ElementName;
	TArray<FZztStatPromptItem> Items;
	int32 Active = 0;
};

// SidebarPromptChoice in editor chrome (EditorTransferBoard).
struct FZztSidebarMenuItem
{
	FString Label;
	FString Shortcut;
	TFunction<void()> OnPick;
};

struct FZztSidebarMenu
{
	FString Title;
	TArray<FZztSidebarMenuItem> Items;
	int32 Selected = 0;
	bool bReleaseLeaseOnClose = false;
};

// TextWindowEdit (txtwind.go:255): an object's or scroll's program, edited
// in the text window. Escape saves; vanilla has no cancel.
struct UNREALZZT_API FZztProgramEditor
{
	static constexpr int32 WindowWidth = 50;
	static constexpr int32 WindowHeight = 18;
	static constexpr int32 LineMax = WindowWidth - 8;
	static constexpr int32 CharMax = WindowWidth - 7;
	static constexpr int32 Page = WindowHeight - 4;
	static constexpr int32 MaxLines = 1024;

	enum class EResult : uint8
	{
		Ignore,
		Redraw,
		Close,
	};

	FString Title;
	TArray<FString> Lines;
	int32 LinePos = 1; // 1-based, as in the Pascal
	int32 CharPos = 1;
	bool bInsertMode = true;
	int32 StatId = -1;
	TArray<FZztOopLabel> Labels;
	TArray<FZztOopWarning> Warnings;

	// A key that is not a character: the arrows, the page keys, Enter,
	// Backspace, Delete, Insert, Escape, and Ctrl+Y.
	EResult Key(const FKey& Key, bool bCtrl);
	// A typed character.
	EResult Char(TCHAR Ch);
	// Draws the window, its cursor and the labels and warnings beside it.
	void Draw(FZztTextScreen& Screen) const;
};

// The editor's whole client-side state (editor_controller.ts editor): one
// value, reset at every entry.
struct FZztEditorState
{
	int32 Blink = 2;
	double NextBlink = 0.0;
	int32 CursorX = 30;
	int32 CursorY = 12;
	FZztEditorInspect Inspect;
	FZztEditorProperties Properties;
	FZztEditorBrush Brush;
	bool bDrawing = false;
	bool bPointerDrawing = false;
	// F4: printable keys paint text tiles and the cursor advances.
	bool bTextMode = false;
	// Changed since the last save, so leaving offers "Save first?".
	bool bModified = false;
	bool bExitAfterSave = false;
	FString MemberId;
	TArray<FZztEditorPresence> Presence;
	bool bReadOnly = false;
	bool bHavePendingLease = false;
	FZztEditorLease PendingLease;
	TFunction<void()> OnLeaseGranted;
	bool bHaveActiveLease = false;
	FZztEditorLease ActiveLease;
	bool bRetainLeaseOnClose = false;
	// Around a reconnect: the board this client was on and its cursor.
	bool bRestore = false;
	bool bRestoreAsked = false;
	int32 RestoreBoardId = 0;
	int32 RestoreX = 0;
	int32 RestoreY = 0;
	TArray<FZztEditorMenu> Menus;
	// The open F1/F2/F3 category, an index into Menus, or -1.
	int32 CategoryMenu = -1;
	bool bPresencePanel = false;
	TOptional<FZztSidebarMenu> SidebarMenu;
	TOptional<FZztStatPrompt> StatPrompt;
	TOptional<FZztProgramEditor> ProgramEditor;
	// A placed stat-backed element opens its stat editor once the diff
	// carrying the new stat arrives (EDITOR.PAS:766-772).
	bool bStatEditAfterPlace = false;
	// The board picture, BoardCols by Rows.
	TArray<FZztCell> Board;
};

namespace ZztEditor
{
	constexpr int32 BoardCols = 60;
	constexpr int32 Rows = 25;
	constexpr uint8 CursorChar = 0xC5;
	constexpr uint8 CursorColor = 0x0F;
	constexpr int32 BlinkPhases = 3;
	// SoundHasTimeElapsed(_, 15): the cursor blink's phase step.
	constexpr double BlinkSeconds = 0.15;

	// Parses one server message. Returns false unless its type is an
	// editor type ("editorSnapshot" and the rest).
	bool ParseMessage(const FString& Json, FZztEditorMessage& Out);

	// The messages this client sends.
	FString EnterMessage(const FString& World, const FString& Token);
	FString ExitMessage();
	FString InspectMessage(int32 X, int32 Y);
	FString EditMessage(const FString& Op, int32 X, int32 Y, const FZztEditorBrush& Brush, int32 Char = 0);
	FString LeaseMessage(const FString& Op, const FZztEditorLease& Lease);
	FString StatMessage(int32 StatId, const FString& Field, int32 Value);
	FString ProgramMessage(int32 StatId);
	FString ProgramSaveMessage(int32 StatId, const TArray<FString>& Lines);
	// Field is boardTitle, worldName, maxShots, timeLimit, dark, reenter or exit.
	FString PropertyMessage(const FString& Field, const FString* Text, const int32* Value, const bool* Bool, const int32* Exit);
	FString BoardMessage(const FString& Op, const FString& Name = FString(), int32 BoardId = -1, const FString& Data = FString());
	FString WorldMessage(const FString& Op, const FString& Name = FString(), const FString& Data = FString(), const FString& AccountId = FString());
	FString TestPlayMessage();

	// EDITOR.PAS:89-186 cursorBlinker: phase 0 shows the tile, 1 and 2 the cross.
	bool CursorShown(int32 Blink);

	// A reply is applied only if it still describes where the cursor is.
	inline bool ReplyMatchesCursor(int32 CursorX, int32 CursorY, const FZztEditorInspect& Reply)
	{
		return CursorX == Reply.X && CursorY == Reply.Y;
	}

	// editor.ts editorMessageIsForBoard: either side unknown (-1) accepts.
	inline bool MessageIsForBoard(int32 MessageBoardId, int32 ViewerBoardId)
	{
		return MessageBoardId < 0 || ViewerBoardId < 0 || MessageBoardId == ViewerBoardId;
	}

	// editor_input.ts: the colour F4 text takes from the brush colour.
	uint8 TextRenderColor(uint8 BrushColor);

	// EDITOR.PAS:834-837: a glyph on a black background is shown on blue.
	uint8 MenuGlyphColor(uint8 Color);

	// EditorGetBoardName with titleScreenIsNone true: board 0 is "None".
	FString BoardName(const FZztEditorProperties& Properties, int32 Id);
	// EditorSelectBoard's list, each entry "id: name".
	TArray<FString> BoardEntries(const FZztEditorProperties& Properties, bool bTitleScreenIsNone);
	// The category heading the element sits under in the F1/F2/F3 menus.
	FString StatCategoryName(const TArray<FZztEditorMenu>& Menus, const FZztEditorInspect& Inspect);
	// EditorEditStatSettings' prompt list for a stat-backed tile.
	FZztStatPrompt BuildStatPrompt(const TArray<FZztEditorMenu>& Menus, const FZztEditorInspect& Inspect);

	struct FLegendEntry
	{
		FString Name;
		uint8 Color = 0;
		bool bSelf = false;
	};
	// editor_cursor.ts editorPresenceLegend: this viewer first, then the
	// others by name, split by whether their cursor is on this board.
	void PresenceLegend(const TArray<FZztEditorPresence>& Presence, const FString& SelfId, int32 BoardId,
		TArray<FLegendEntry>& OutHere, TArray<FLegendEntry>& OutElsewhere);

	// The menus and prompts that overlay the editor sidebar.
	struct FSidebarOverlays
	{
		const FZztEditorMenu* CategoryMenu = nullptr;
		const FZztSidebarMenu* ActionMenu = nullptr;
		const FZztStatPrompt* StatPrompt = nullptr;
		const FZztEditorProperties* Properties = nullptr; // for a passage's board
		bool bPresence = false;
		const TArray<FZztEditorPresence>* Presence = nullptr;
		FString SelfId;
		int32 BoardId = -1;
	};

	// editor.ts drawEditorSidebar, row for row.
	void DrawSidebar(FZztTextScreen& Screen, const FZztEditorInspect& Inspect, const FZztEditorBrush& Brush,
		bool bDrawing, bool bTextMode, const FSidebarOverlays& Overlays);

	// The editor's board picture and its blinking cursors.
	void DrawBoard(FZztTextScreen& Screen, const TArray<FZztCell>& Board, int32 Blink, int32 CursorX, int32 CursorY,
		const TArray<FZztEditorPresence>& Presence, const FString& SelfId, int32 BoardId);
}
