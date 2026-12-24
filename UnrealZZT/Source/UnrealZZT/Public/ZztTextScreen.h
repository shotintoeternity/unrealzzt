// The 80x25 text screen the client paints over (or instead of) the 3D board:
// the classic board, the ZZT sidebar and the text window. Ported from zztmmo's
// browser client, coordinate for coordinate: web/src/sidebar.ts (GameDrawSidebar
// and GameUpdateSidebar), the 3D view's own sidebar rows (main.ts
// drawView3DRows) and web/src/textwindow.ts (TextWindowDrawOpen / Draw /
// DrawLine). ZztHud draws it with the same 8x14 EGA atlas as the board.
#pragma once

#include "CoreMinimal.h"
#include "ZztProtocol.h"

struct FZztScreenCell
{
	uint8 Ch = 0;
	uint8 Color = 0;
	bool bSet = false; // false: transparent, the 3D world shows through
};

class UNREALZZT_API FZztTextScreen
{
public:
	static constexpr int32 Cols = 80;
	static constexpr int32 Rows = 25;
	static constexpr int32 BoardCols = 60;

	void Clear();
	const FZztScreenCell& At(int32 X, int32 Y) const { return Cells[Y * Cols + X]; }
	void Set(int32 X, int32 Y, uint8 Ch, uint8 Color);

	// VideoWriteText: each code unit of Text is a CP437 byte (zztmmo sends
	// byte N as code point N), laid out left to right under one attribute.
	void Write(int32 X, int32 Y, uint8 Color, const FString& Text);

	// sidebar.ts
	void SidebarClearLine(int32 Y);
	void DrawSidebar();
	// title.ts drawTitleSidebar: GameDrawSidebar's E_MONITOR branch, the
	// title screen's menu. Players and Editors are the server's occupancy.
	void DrawTitleSidebar(const FString& WorldName, int32 Players, int32 Editors, bool bColorPicked = false);
	// color_picker.ts renderColorPicker.
	void DrawColorPicker(const struct FZztColorPicker& Picker);
	void UpdateSidebar(const FZztHud& Hud);

	// main.ts drawView3DRows: the 3 key's row, and in the world the camera
	// keys and the north needle.
	// Look: 0 flat DOS, 1 the diorama, 2 true photoreal.
	void DrawView3DRows(bool bInWorld, bool bEyeLevel, int32 Facing, int32 Look = 0, bool bIsometric = false);

	// textwindow.ts renderTextWindow: frame and lines. LinePos is 1-based.
	// bRaw draws every line as it is, markup and all (the program editor).
	void DrawTextWindow(const FString& Title, const TArray<FString>& Lines, int32 LinePos, bool bViewingFile = false, bool bRaw = false);

	// modal.ts: SidebarPromptYesNo and SidebarPromptString.
	void DrawYesNo(const FString& Message, bool bCursorOn);
	// renderPopupEntry: the six-row red box at 3,18, the question centred on
	// row 19, the field on row 22.
	void DrawPopupEntry(const FString& Question, const FString& Buffer);
	void DrawEntry(const FString& Label, const FString& Buffer, int32 Width, const FString& Suffix);

	// modal.ts textWindowWrap: words wrapped to Width, long words split.
	static TArray<FString> Wrap(const FString& Text, int32 Width = 42);

	// modal.ts renderChat: the Global Chat window, history then the input.
	void DrawChat(const TArray<FString>& History, const FString& Buffer);

	// GAME.PAS:1518-1533: "Pausing..." in the sidebar.
	void DrawPausing() { Write(64, 5, 0x1F, TEXT("Pausing...")); }

private:
	FZztScreenCell Cells[Cols * Rows];
};
