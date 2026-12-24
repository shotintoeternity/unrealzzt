#include "ZztTextScreen.h"

#include "ZztColorPicker.h"

namespace
{
	FString Bytes(std::initializer_list<uint8> Codes)
	{
		FString Out;
		for (uint8 Code : Codes)
		{
			Out.AppendChar(static_cast<TCHAR>(Code));
		}
		return Out;
	}

	FString Repeat(TCHAR Ch, int32 N)
	{
		return N > 0 ? FString::ChrN(N, Ch) : FString();
	}

	FString PadEnd(const FString& S, int32 N)
	{
		return S.Len() >= N ? S : S + FString::ChrN(N - S.Len(), TEXT(' '));
	}

	// ElementDefs[...].Character for the elements the sidebar draws.
	constexpr uint8 CharPlayer = 0x02;
	constexpr uint8 CharAmmo = 0x84;
	constexpr uint8 CharTorch = 0x9D;
	constexpr uint8 CharGem = 0x04;
	constexpr uint8 CharKey = 0x0C;
	constexpr int32 TorchDuration = 200;

	// textwindow.ts geometry, from the engine's TextWindowInit(5, 3, 50, 18).
	constexpr int32 TwX = 5;
	constexpr int32 TwY = 3;
	constexpr int32 TwW = 50;
	constexpr int32 TwH = 18;

	// Pascal Pos: 1-based index of Ch in S, or 0.
	int32 Pos(TCHAR Ch, const FString& S)
	{
		int32 Index = INDEX_NONE;
		return S.FindChar(Ch, Index) ? Index + 1 : 0;
	}

	// Pascal Copy, matching lib.go's clamping.
	FString Copy(const FString& S, int32 Index, int32 Count)
	{
		if (Index < 1)
		{
			Index = 1;
		}
		if (Count < 0 || Count > S.Len() - Index + 1)
		{
			Count = S.Len() - Index + 1;
		}
		return Count <= 0 ? FString() : S.Mid(Index - 1, Count);
	}
}

void FZztTextScreen::Clear()
{
	for (FZztScreenCell& Cell : Cells)
	{
		Cell = FZztScreenCell();
	}
}

void FZztTextScreen::Set(int32 X, int32 Y, uint8 Ch, uint8 Color)
{
	if (X >= 0 && X < Cols && Y >= 0 && Y < Rows)
	{
		FZztScreenCell& Cell = Cells[Y * Cols + X];
		Cell.Ch = Ch;
		Cell.Color = Color;
		Cell.bSet = true;
	}
}

void FZztTextScreen::Write(int32 X, int32 Y, uint8 Color, const FString& Text)
{
	for (int32 I = 0; I < Text.Len(); ++I)
	{
		Set(X + I, Y, static_cast<uint8>(Text[I] & 0xFF), Color);
	}
}

void FZztTextScreen::SidebarClearLine(int32 Y)
{
	Write(60, Y, 0x11, Bytes({0xB3}) + Repeat(TEXT(' '), 19));
}

void FZztTextScreen::DrawSidebar()
{
	for (int32 Y = 3; Y <= 24; ++Y)
	{
		SidebarClearLine(Y);
	}
	SidebarClearLine(0);
	SidebarClearLine(1);
	SidebarClearLine(2);
	// zztmmo's banner (a DEVIATION there from vanilla's "ZZT"), centred on the
	// sidebar interior with an even row of dashes under it.
	Write(61, 0, 0x1F, TEXT("    -  -  -  -     "));
	Write(63, 1, 0x70, TEXT("    ZZTMMO     "));
	Write(61, 2, 0x1F, TEXT("    -  -  -  -     "));
	Write(64, 7, 0x1E, TEXT(" Health:"));
	Write(64, 8, 0x1E, TEXT("   Ammo:"));
	Write(64, 9, 0x1E, TEXT("Torches:"));
	Write(64, 10, 0x1E, TEXT("   Gems:"));
	Write(64, 11, 0x1E, TEXT("  Score:"));
	Write(64, 12, 0x1E, TEXT("   Keys:"));
	Write(62, 7, 0x1F, Bytes({CharPlayer}));
	Write(62, 8, 0x1B, Bytes({CharAmmo}));
	Write(62, 9, 0x16, Bytes({CharTorch}));
	Write(62, 10, 0x1B, Bytes({CharGem}));
	Write(62, 12, 0x1F, Bytes({CharKey}));
	Write(62, 14, 0x70, TEXT(" T "));
	Write(65, 14, 0x1F, TEXT(" Torch"));
	Write(62, 15, 0x30, TEXT(" B "));
	Write(62, 16, 0x70, TEXT(" H "));
	Write(65, 16, 0x1F, TEXT(" Help"));
	Write(62, 17, 0x30, TEXT(" C "));
	Write(65, 17, 0x1F, TEXT(" Chat"));
	Write(67, 18, 0x30, TEXT(" ") + Bytes({0x18, 0x19, 0x1A, 0x1B}) + TEXT(" "));
	Write(72, 18, 0x1F, TEXT(" Move"));
	Write(61, 19, 0x70, TEXT(" Shift ") + Bytes({0x18, 0x19, 0x1A, 0x1B}) + TEXT(" "));
	Write(72, 19, 0x1F, TEXT(" Shoot"));
	Write(62, 20, 0x30, TEXT(" L "));
	Write(65, 20, 0x1F, TEXT(" Players"));
	Write(62, 21, 0x70, TEXT(" S "));
	Write(65, 21, 0x1F, TEXT(" Save game"));
	Write(62, 22, 0x30, TEXT(" P "));
	Write(65, 22, 0x1F, TEXT(" Pause"));
	Write(62, 23, 0x70, TEXT(" Q "));
	Write(65, 23, 0x1F, TEXT(" Quit"));
}

void FZztTextScreen::UpdateSidebar(const FZztHud& Hud)
{
	if (Hud.TimeLimitSec > 0)
	{
		Write(64, 6, 0x1E, TEXT("   Time:"));
		Write(72, 6, 0x1E, FString::Printf(TEXT("%d "), Hud.TimeLimitSec - Hud.BoardTimeSec));
	}
	else
	{
		SidebarClearLine(6);
	}
	// The trailing spaces are how ZZT erases the tail of a longer old value.
	Write(72, 7, 0x1E, FString::Printf(TEXT("%d "), Hud.Health < 0 ? 0 : Hud.Health));
	Write(72, 8, 0x1E, FString::Printf(TEXT("%d  "), Hud.Ammo));
	Write(72, 9, 0x1E, FString::Printf(TEXT("%d "), Hud.Torches));
	Write(72, 10, 0x1E, FString::Printf(TEXT("%d "), Hud.Gems));
	Write(72, 11, 0x1E, FString::Printf(TEXT("%d "), Hud.Score));
	if (Hud.TorchTicks == 0)
	{
		Write(75, 9, 0x16, TEXT("    "));
	}
	else
	{
		for (int32 I = 2; I <= 5; ++I)
		{
			const bool bFilled = I <= (Hud.TorchTicks * 5) / TorchDuration;
			Write(73 + I, 9, 0x16, Bytes({static_cast<uint8>(bFilled ? 0xB1 : 0xB0)}));
		}
	}
	for (int32 I = 1; I <= 7; ++I)
	{
		if (Hud.Keys[I - 1])
		{
			Write(71 + I, 12, static_cast<uint8>(0x18 + I), Bytes({CharKey}));
		}
		else
		{
			Write(71 + I, 12, 0x1F, TEXT(" "));
		}
	}
	Write(65, 15, 0x1F, Hud.bSoundEnabled ? TEXT(" Be quiet") : TEXT(" Be noisy"));
}

void FZztTextScreen::DrawView3DRows(bool bInWorld, bool bEyeLevel, int32 Facing, int32 Look, bool bIsometric)
{
	// This client's own rows, in the two the sidebar leaves free in 3D: the
	// look (M) and, in the isometric view, its quarter turns.
	SidebarClearLine(3);
	SidebarClearLine(4);
	if (bInWorld)
	{
		Write(62, 3, 0x30, TEXT(" M "));
		// M steps through the looks; the row names the next one.
		Write(65, 3, 0x1F, PadEnd(Look == 0 ? TEXT(" Diorama") : Look == 1 ? TEXT(" Photoreal") : TEXT(" Flat DOS"), 14));
		if (bIsometric)
		{
			Write(61, 4, 0x70, TEXT(" [ ] "));
			Write(66, 4, 0x1F, TEXT(" Turn view"));
		}
	}
	SidebarClearLine(13);
	Write(62, 13, 0x30, TEXT(" 3 "));
	// 3 steps through the views; the row names the next one.
	Write(65, 13, 0x1F, PadEnd(!bInWorld ? TEXT(" 3D view") : bIsometric ? TEXT(" Standard view") : TEXT(" Isometric"), 14));
	SidebarClearLine(24);
	if (bInWorld)
	{
		Write(61, 24, 0x30, bEyeLevel ? TEXT("  AD  ") : TEXT(" WASD "));
		Write(67, 24, 0x1F, bEyeLevel ? TEXT(" Turn") : TEXT(" Look"));
		if (bEyeLevel)
		{
			// Where north is from where you stand: ahead facing north, left
			// facing east, behind facing south, right facing west.
			const uint8 Needles[4] = {0x18, 0x1B, 0x19, 0x1A};
			Write(73, 24, 0x1E, Bytes({Needles[Facing & 3]}) + TEXT("N"));
		}
	}
	// In the world S looks down instead, so the row must not promise a save.
	Write(62, 21, 0x70, TEXT(" S "));
	Write(65, 21, 0x1F, PadEnd(bInWorld ? TEXT(" Save: press 3") : TEXT(" Save game"), 14));
}

void FZztTextScreen::DrawTextWindow(const FString& Title, const TArray<FString>& Lines, int32 LinePos, bool bViewingFile, bool bRaw)
{
	const FString InnerEmpty = Repeat(TEXT(' '), TwW - 5);
	const FString InnerLine = Repeat(static_cast<TCHAR>(0xCD), TwW - 5);
	const FString StrTop = Bytes({0xC6, 0xD1}) + InnerLine + Bytes({0xD1, 0xB5});
	const FString StrBottom = Bytes({0xC6, 0xCF}) + InnerLine + Bytes({0xCF, 0xB5});
	const FString StrSep = TEXT(" ") + Bytes({0xC6}) + InnerLine + Bytes({0xB5}) + TEXT(" ");
	const FString StrText = TEXT(" ") + Bytes({0xB3}) + InnerEmpty + Bytes({0xB3}) + TEXT(" ");
	const FString StrInnerArrows = Bytes({0xAF}) + InnerEmpty.Mid(1, InnerEmpty.Len() - 2) + Bytes({0xAE});
	FString StrInnerSep = InnerEmpty;
	for (int32 I = 1; I < TwW / 5; ++I)
	{
		StrInnerSep[I * 5 + (TwW % 5) / 2 - 1] = static_cast<TCHAR>(0x07);
	}

	auto DrawTitle = [&](uint8 Color)
	{
		Write(TwX + 2, TwY + 1, Color, InnerEmpty);
		Write(TwX + (TwW - Title.Len()) / 2, TwY + 1, Color, Title);
	};

	// drawFrame: TextWindowDrawOpen's settled state.
	for (int32 IY = TwH / 2; IY >= 0; --IY)
	{
		Write(TwX, TwY + IY + 1, 0x0F, StrText);
		Write(TwX, TwY + TwH - IY - 1, 0x0F, StrText);
		Write(TwX, TwY + IY, 0x0F, StrTop);
		Write(TwX, TwY + TwH - IY, 0x0F, StrBottom);
	}
	Write(TwX, TwY + 2, 0x0F, StrSep);
	DrawTitle(0x1E);

	// drawLine, for each visible line.
	const int32 LineCount = Lines.Num();
	for (int32 I = 0; I <= TwH - 4; ++I)
	{
		const int32 LPos = LinePos - TwH / 2 + I + 2;
		const int32 LineY = TwY + LPos - LinePos + TwH / 2 + 1;
		if (LPos == LinePos)
		{
			Write(TwX + 2, LineY, 0x1C, StrInnerArrows);
		}
		else
		{
			Write(TwX + 2, LineY, 0x1E, InnerEmpty);
		}
		if (LPos > 0 && LPos <= LineCount)
		{
			const FString& Line = Lines[LPos - 1];
			int32 TextOffset = 1;
			uint8 TextColor = 0x1E;
			int32 TextX = TwX + 4;
			if (Line.Len() > 0 && !bRaw)
			{
				switch (Line[0])
				{
				case TEXT('!'):
					TextOffset = Pos(TEXT(';'), Line) + 1;
					Write(TextX + 2, LineY, 0x1D, Bytes({0x10}));
					TextX += 5;
					TextColor = 0x1F;
					break;
				case TEXT(':'):
					TextOffset = Pos(TEXT(';'), Line) + 1;
					TextColor = 0x1F;
					break;
				case TEXT('$'):
					TextOffset = 2;
					TextColor = 0x1F;
					TextX = TextX - 4 + (TwW - Line.Len()) / 2;
					break;
				default:
					break;
				}
			}
			if (TextOffset > 0)
			{
				Write(TextX, LineY, TextColor, Copy(Line, TextOffset, Line.Len() - TextOffset + 1));
			}
		}
		else if (LPos == 0 || LPos == LineCount + 1)
		{
			Write(TwX + 2, LineY, 0x1E, StrInnerSep);
		}
		else if (LPos == -4 && bViewingFile)
		{
			Write(TwX + 2, LineY, 0x1A, TEXT("   Use            to view text,"));
			Write(TwX + 2 + 7, LineY, 0x1F, Bytes({0x18}) + TEXT(" ") + Bytes({0x19}) + TEXT(", Enter"));
		}
	}
	DrawTitle(0x1E);
}

void FZztTextScreen::DrawYesNo(const FString& Message, bool bCursorOn)
{
	// modal.ts: PROMPT_X 63, PROMPT_Y 5, YESNO_COLOR 0x1f, and the cursor in
	// 0x9e, whose blink bit the text screen shows as a blink.
	Write(63, 5, 0x1F, Message);
	if (bCursorOn)
	{
		Write(63 + Message.Len(), 5, 0x1E, TEXT("_"));
	}
}

void FZztTextScreen::DrawEntry(const FString& Label, const FString& Buffer, int32 Width, const FString& Suffix)
{
	// renderEntry: label right-aligned to column 75 on row 3, then
	// promptField at 63,5 (arrow row above in 0x1e, text in 0x0f).
	const int32 X = 63;
	const int32 Y = 5;
	if (!Label.IsEmpty())
	{
		Write(75 - Label.Len(), 3, 0x1F, Label);
	}
	for (int32 I = 0; I < Width; ++I)
	{
		Write(X + I, Y, 0x0F, TEXT(" "));
		Write(X + I, Y - 1, 0x1E, TEXT(" "));
	}
	Write(X + Width, Y - 1, 0x1E, TEXT(" "));
	const uint8 CursorColor = static_cast<uint8>((0x1E / 0x10) * 16 + 0x0F);
	Write(X + Buffer.Len(), Y - 1, CursorColor, Bytes({0x1F}));
	Write(X, Y, 0x0F, Buffer);
	if (!Suffix.IsEmpty())
	{
		Write(X + Width, Y, 0x0F, Suffix);
	}
}

TArray<FString> FZztTextScreen::Wrap(const FString& Text, int32 Width)
{
	TArray<FString> Words;
	Text.ParseIntoArrayWS(Words);
	TArray<FString> Lines;
	if (Words.Num() == 0)
	{
		Lines.Add(FString());
		return Lines;
	}
	FString Line;
	for (const FString& Word : Words)
	{
		if (Word.Len() > Width)
		{
			if (!Line.IsEmpty())
			{
				Lines.Add(Line);
				Line.Reset();
			}
			for (int32 Offset = 0; Offset < Word.Len(); Offset += Width)
			{
				const FString Piece = Word.Mid(Offset, Width);
				if (Piece.Len() == Width)
				{
					Lines.Add(Piece);
				}
				else
				{
					Line = Piece;
				}
			}
			continue;
		}
		if (Line.IsEmpty())
		{
			Line = Word;
		}
		else if (Line.Len() + 1 + Word.Len() <= Width)
		{
			Line += TEXT(" ") + Word;
		}
		else
		{
			Lines.Add(Line);
			Line = Word;
		}
	}
	if (!Line.IsEmpty())
	{
		Lines.Add(Line);
	}
	return Lines;
}

void FZztTextScreen::DrawChat(const TArray<FString>& History, const FString& Buffer)
{
	TArray<FString> Lines;
	Lines.Add(TEXT("$Global Chat"));
	Lines.Add(FString());
	for (const FString& Message : History)
	{
		Lines.Append(Wrap(Message));
	}
	Lines.Add(FString());
	Lines.Add(TEXT("Type a message; Enter sends:"));
	TArray<FString> Input = Buffer.IsEmpty() ? TArray<FString>{FString()} : Wrap(Buffer);
	for (int32 I = 0; I < Input.Num() - 1; ++I)
	{
		Lines.Add(Input[I]);
	}
	FString Last = TEXT("> ") + Input.Last();
	Last.AppendChar(static_cast<TCHAR>(0xDB));
	Lines.Add(Last);
	DrawTextWindow(TEXT("Global Chat"), Lines, Lines.Num());
}

void FZztTextScreen::DrawPopupEntry(const FString& Question, const FString& Buffer)
{
	const FString InnerEmpty = Repeat(TEXT(' '), TwW - 5);
	const FString InnerLine = Repeat(static_cast<TCHAR>(0xCD), TwW - 5);
	const FString Rows[6] = {
		Bytes({0xC6, 0xD1}) + InnerLine + Bytes({0xD1, 0xB5}),
		TEXT(" ") + Bytes({0xB3}) + InnerEmpty + Bytes({0xB3}) + TEXT(" "),
		TEXT(" ") + Bytes({0xC6}) + InnerLine + Bytes({0xB5}) + TEXT(" "),
		TEXT(" ") + Bytes({0xB3}) + InnerEmpty + Bytes({0xB3}) + TEXT(" "),
		TEXT(" ") + Bytes({0xB3}) + InnerEmpty + Bytes({0xB3}) + TEXT(" "),
		Bytes({0xC6, 0xCF}) + InnerLine + Bytes({0xCF, 0xB5}),
	};
	const int32 PopupX = 3;
	const int32 PopupY = 18;
	const uint8 PopupColor = 0x4F;
	for (int32 I = 0; I < 6; ++I)
	{
		Write(PopupX, PopupY + I, PopupColor, Rows[I]);
	}
	Write(PopupX + 1 + (TwW - Question.Len()) / 2, PopupY + 1, PopupColor, Question);
	// promptField(10, 22, arrow 0x4f, text 0x4e, width 34).
	const int32 FieldX = 10;
	const int32 FieldY = 22;
	const int32 Width = TwW - 16;
	for (int32 I = 0; I < Width; ++I)
	{
		Write(FieldX + I, FieldY, 0x4E, TEXT(" "));
		Write(FieldX + I, FieldY - 1, PopupColor, TEXT(" "));
	}
	Write(FieldX + Width, FieldY - 1, PopupColor, TEXT(" "));
	const uint8 CursorColor = static_cast<uint8>((PopupColor / 0x10) * 16 + 0x0F);
	Write(FieldX + Buffer.Len(), FieldY - 1, CursorColor, Bytes({0x1F}));
	Write(FieldX, FieldY, 0x4E, Buffer);
}

void FZztTextScreen::DrawTitleSidebar(const FString& WorldName, int32 Players, int32 Editors, bool bColorPicked)
{
	for (int32 Y = 3; Y <= 24; ++Y)
	{
		SidebarClearLine(Y);
	}
	SidebarClearLine(0);
	SidebarClearLine(1);
	SidebarClearLine(2);
	Write(61, 0, 0x1F, TEXT("    -  -  -  -     "));
	Write(63, 1, 0x70, TEXT("    ZZTMMO     "));
	Write(61, 2, 0x1F, TEXT("    -  -  -  -     "));
	// A quiet server draws no count, and a lone count moves up a row.
	int32 Row = 4;
	if (Players > 0)
	{
		Write(65, Row, 0x1E, TEXT(" Playing:"));
		Write(75, Row, 0x1F, FString::FromInt(Players));
		++Row;
	}
	if (Editors > 0)
	{
		Write(65, Row, 0x1E, TEXT(" Editing:"));
		Write(75, Row, 0x1F, FString::FromInt(Editors));
	}
	Write(62, 7, 0x30, TEXT(" W "));
	Write(65, 7, 0x1E, TEXT(" World:"));
	Write(69, 8, 0x1F, WorldName.IsEmpty() ? TEXT("Untitled") : WorldName);

	Write(62, 11, 0x70, TEXT(" P "));
	Write(65, 11, 0x1F, TEXT(" Play"));
	Write(62, 12, 0x30, TEXT(" R "));
	Write(65, 12, 0x1E, TEXT(" Restore game"));
	Write(62, 13, 0x70, TEXT(" Q "));
	Write(65, 13, 0x1E, TEXT(" Quit"));
	Write(62, 16, 0x30, TEXT(" A "));
	Write(65, 16, 0x1F, TEXT(" About ZZT!"));
	Write(62, 17, 0x70, TEXT(" H "));
	Write(65, 17, 0x1E, TEXT(" High Scores"));
	Write(62, 19, 0x30, TEXT(" D "));
	Write(65, 19, 0x1F, TEXT(" Dream a world"));
	Write(62, 20, 0x70, TEXT(" E "));
	Write(65, 20, 0x1F, TEXT(" Board editor"));
	Write(62, 21, 0x30, TEXT(" F "));
	Write(65, 21, 0x1E, TEXT(" Feedback"));
	Write(62, 23, 0x70, TEXT(" C "));
	Write(65, 23, 0x1E, TEXT(" Your color"));
	// The swatch, only once a colour has been picked; the HUD tints it.
	if (bColorPicked)
	{
		Set(78, 23, 0x02, 0x1F);
	}
}

void FZztTextScreen::DrawColorPicker(const FZztColorPicker& Picker)
{
	DrawTextWindow(TEXT("Your Player Color"), TArray<FString>(), 1);
	const int32 FirstRow = TwY + 3;
	const int32 LastRow = TwY + TwH - 1;
	const int32 ColumnX[2] = {TwX + 4, TwX + 25};
	const int32 VanillaRow = FirstRow + 1;
	const int32 GridTop = VanillaRow + 2;
	const int32 CustomRow = GridTop + FZztColorPicker::GridRows;
	const FString InnerEmpty = FString::ChrN(TwW - 5, TEXT(' '));
	for (int32 Y = FirstRow; Y <= LastRow; ++Y)
	{
		Write(TwX + 2, Y, 0x1E, InnerEmpty);
	}
	auto Cursor = [this](int32 X, int32 Y, bool bOn)
	{
		FString Glyph;
		Glyph.AppendChar(bOn ? static_cast<TCHAR>(0x10) : TEXT(' '));
		Write(X, Y, bOn ? 0x1C : 0x1E, Glyph);
	};
	Write(TwX + 4, FirstRow, 0x1A, TEXT("Pick a color for your smiley:"));
	Cursor(ColumnX[0], VanillaRow, Picker.Selected == FZztColorPicker::VanillaIndex);
	Set(ColumnX[0] + 2, VanillaRow, 0x02, 0x1F);
	Write(ColumnX[0] + 4, VanillaRow, Picker.Selected == FZztColorPicker::VanillaIndex ? 0x1F : 0x1E, TEXT("Default (white on blue)"));
	for (int32 I = 0; I < 16; ++I)
	{
		const int32 X = ColumnX[I / FZztColorPicker::GridRows];
		const int32 Y = GridTop + I % FZztColorPicker::GridRows;
		Cursor(X, Y, Picker.Selected == I);
		// The player in the colour as foreground, on black.
		Set(X + 1, Y, ' ', 0x00);
		Set(X + 2, Y, 0x02, static_cast<uint8>(I));
		Set(X + 3, Y, ' ', 0x00);
		Write(X + 4, Y, Picker.Selected == I ? 0x1F : 0x1E, FZztColorPicker::DosPicks[I].Name);
	}
	const bool bCustom = Picker.Selected == FZztColorPicker::CustomIndex;
	Cursor(ColumnX[0], CustomRow, bCustom);
	FString Typed = TEXT("#") + Picker.Custom;
	while (Typed.Len() < 1 + FZztColorPicker::HexDigits)
	{
		Typed.AppendChar(static_cast<TCHAR>(0xFA));
	}
	Write(ColumnX[0] + 2, CustomRow, bCustom ? 0x1F : 0x1E, TEXT("Any color: "));
	Write(ColumnX[0] + 14, CustomRow, bCustom ? 0x70 : 0x1E, Typed);
	if (Picker.Custom.Len() == FZztColorPicker::HexDigits)
	{
		Set(ColumnX[0] + 22, CustomRow, 0x02, 0x1F);
	}
	FString Hint;
	Hint.AppendChar(0x18);
	Hint.AppendChar(0x19);
	Hint.AppendChar(0x1B);
	Hint.AppendChar(0x1A);
	Hint += TEXT(" move   Enter picks   Esc cancels");
	Write(TwX + (TwW - Hint.Len()) / 2, LastRow, 0x1A, Hint);
}
