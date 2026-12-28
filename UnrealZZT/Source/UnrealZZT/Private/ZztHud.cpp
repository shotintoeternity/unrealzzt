#include "ZztHud.h"

#include "ZztTitle.h"
#include "ZztWorldSearch.h"
#include "ZztColorPicker.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "ZztConnection.h"
#include "ZztGameMode.h"
#include "ZztPawn.h"
#include "ZztScroll.h"
#include "ZztTextRuns.h"
#include "ZztView3D.h"

namespace
{
	// palette.ts: the sixteen EGA colors, in DOS attribute order.
	const FColor Ega[16] = {
		FColor(0x00, 0x00, 0x00), FColor(0x00, 0x00, 0xAA), FColor(0x00, 0xAA, 0x00), FColor(0x00, 0xAA, 0xAA),
		FColor(0xAA, 0x00, 0x00), FColor(0xAA, 0x00, 0xAA), FColor(0xAA, 0x55, 0x00), FColor(0xAA, 0xAA, 0xAA),
		FColor(0x55, 0x55, 0x55), FColor(0x55, 0x55, 0xFF), FColor(0x55, 0xFF, 0x55), FColor(0x55, 0xFF, 0xFF),
		FColor(0xFF, 0x55, 0x55), FColor(0xFF, 0x55, 0xFF), FColor(0xFF, 0xFF, 0x55), FColor(0xFF, 0xFF, 0xFF),
	};
}

void AZztHud::DrawHUD()
{
	Super::DrawHUD();

	const AZztGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AZztGameMode>() : nullptr;
	const AZztPawn* Pawn = Cast<AZztPawn>(GetOwningPawn());
	AZztView3D* View = Mode ? Mode->GetView() : nullptr;
	UTexture2D* Atlas = View ? View->GetAtlas() : nullptr;
	if (!Canvas || !Mode || !Pawn || !View || !Atlas)
	{
		return;
	}

	const FZztCameraRig& Rig = Pawn->GetRig();
	const bool bInWorld = Rig.Mode == EZztViewMode::World;
	AZztGameMode* MutableMode = const_cast<AZztGameMode*>(Mode);
	MutableMode->FrameTick();
	const double Now = GetWorld()->GetRealTimeSeconds();
	const bool bBlinkOn = FMath::Fmod(Now, 0.5) < 0.25; // PAUSE_BLINK_MS, 250

	Screen.Clear();
	if (Mode->IsEditing())
	{
		// The editor is the text screen alone, as in the browser.
		Mode->DrawEditor(Screen);
	}
	else if (Mode->IsOnTitle())
	{
		// showTitle: board 0, animated by the server, behind the monitor sidebar.
		const UZztTitle* TitleScreen = Mode->GetTitle();
		for (int32 Y = 0; Y < FZztTextScreen::Rows; ++Y)
		{
			for (int32 X = 0; X < FZztTextScreen::BoardCols; ++X)
			{
				Screen.Set(X, Y, TitleScreen->ChAt(X, Y), TitleScreen->ColorAt(X, Y));
			}
		}
		Screen.DrawTitleSidebar(TitleScreen->GetWorldName(), TitleScreen->Occupancy, TitleScreen->EditorOccupancy, !Mode->GetPlayerColor().IsEmpty());
	}
	else
	{
		DrawPlay(Mode, Pawn, View, Rig, bInWorld, bBlinkOn);
	}
	DrawWindows(Mode, bBlinkOn);
	// main.ts paintOverlay: an announcement sits on the top row in white on
	// red, on every screen; losing this one is losing your game.
	const FString Announcement = Mode->GetAnnouncement();
	if (!Announcement.IsEmpty())
	{
		Screen.Write(0, 0, 0x4F, Announcement.Left(FZztTextScreen::BoardCols).RightPad(FZztTextScreen::BoardCols));
	}
	DrawCells(Mode, Atlas);
}

void AZztHud::DrawPlay(const AZztGameMode* Mode, const AZztPawn* Pawn, AZztView3D* View, const FZztCameraRig& Rig, bool bInWorld, bool bBlinkOn)
{
	if (!bInWorld)
	{
		// The classic view is the text screen itself: the board as ZZT drew it.
		const FZztBoardModel& Model = View->GetModel();
		for (int32 Y = 0; Y < FZztTextScreen::Rows; ++Y)
		{
			for (int32 X = 0; X < FZztTextScreen::BoardCols; ++X)
			{
				const FZztCell& Cell = Model.CellAt(X, Y);
				uint8 Ch = Cell.Ch;
				uint8 Color = Cell.Color;
				Mode->TransitionCell(X, Y, Ch, Color);
				Screen.Set(X, Y, Ch, Color);
			}
		}
	}
	else
	{
		// main.ts drawScreen: in 3D the board columns are clear, except the
		// board message the view lifted out of the scene, written where ZZT
		// puts it so it reads as text.
		const FZztBoardText& BoardText = View->GetBoardText();
		if (BoardText.bHasMessage)
		{
			const FZztBoardModel& Model = View->GetModel();
			for (int32 Index : BoardText.Message.Cells)
			{
				const FZztCell& Cell = Model.CellAt(Index % ZztTextRuns::Cols, Index / ZztTextRuns::Cols);
				Screen.Set(Index % ZztTextRuns::Cols, Index / ZztTextRuns::Cols, Cell.Ch, Cell.Color);
			}
		}
		// drawSignReadout: in first person, the sign you stand at (within 8,
		// rows counting double) is read out along the bottom of the board,
		// white on blue, up to three lines.
		const UZztConnection* Connection = Mode->GetConnection();
		int32 EyeX = -1;
		int32 EyeY = -1;
		if (Rig.bGhost)
		{
			EyeX = FMath::FloorToInt(Rig.GhostAt.X);
			EyeY = FMath::FloorToInt(Rig.GhostAt.Z / FZztCameraRig::TileDepth);
		}
		else if (Connection && Connection->GetMyX() > 0)
		{
			EyeX = Connection->GetMyX() - 1;
			EyeY = Connection->GetMyY() - 1;
		}
		const FZztSignGroup* Sign = (Rig.IsFirstPerson() && !Rig.bIsometric && EyeX >= 0)
			? ZztTextRuns::SignInRange(View->GetSignGroups(), EyeX, EyeY, 8) : nullptr;
		if (Sign)
		{
			const int32 Count = FMath::Min(Sign->Lines.Num(), 3);
			const int32 Top = FZztTextScreen::Rows - Count;
			for (int32 I = 0; I < Count; ++I)
			{
				const FString Line = Sign->Lines[I].Left(FZztTextScreen::BoardCols - 2);
				Screen.Write(FMath::Max(0, (FZztTextScreen::BoardCols - Line.Len()) / 2), Top + I, 0x1F, Line);
			}
		}
	}
	Screen.DrawSidebar();
	if (const FZztHud* Hud = Mode->GetHud())
	{
		Screen.UpdateSidebar(*Hud);
	}
	Screen.DrawView3DRows(bInWorld, Pawn->AtEyeLevel(), Rig.Facing, Mode->IsReal() ? 2 : Mode->IsPhotoreal() ? 1 : 0, Rig.bIsometric);
	if (Mode->IsPaused())
	{
		// GAME.PAS:1518-1533: the label is written every frame; it is the
		// player's glyph that alternates with a blank.
		Screen.DrawPausing();
		const UZztConnection* Connection = Mode->GetConnection();
		if (!bInWorld && Connection && Connection->GetMyX() > 0)
		{
			if (bBlinkOn)
			{
				Screen.Set(Connection->GetMyX() - 1, Connection->GetMyY() - 1, 0x02, 0x1F);
			}
			else
			{
				Screen.Set(Connection->GetMyX() - 1, Connection->GetMyY() - 1, ' ', 0x0F);
			}
		}
	}
	// drawConnectionNotice: the sidebar's bottom row, until the server answers.
	const UZztConnection* Link = Mode->GetConnection();
	if (Link && !Link->GetNotice().IsEmpty())
	{
		constexpr int32 SidebarCols = FZztTextScreen::Cols - FZztTextScreen::BoardCols;
		Screen.Write(FZztTextScreen::BoardCols, FZztTextScreen::Rows - 1, 0x1E, (TEXT(" ") + Link->GetNotice()).Left(SidebarCols).RightPad(SidebarCols));
	}
	// main.ts paintOverlay: the newest chat line on the board's bottom row.
	const FString ChatLine = Mode->GetChatLine();
	if (!ChatLine.IsEmpty())
	{
		FString Row = ChatLine.Left(FZztTextScreen::BoardCols);
		Row += FString::ChrN(FZztTextScreen::BoardCols - Row.Len(), TEXT(' '));
		Screen.Write(0, 24, 0x1E, Row);
	}
}

void AZztHud::DrawWindows(const AZztGameMode* Mode, bool bBlinkOn)
{
	if (const FZztScroll* Scroll = Mode->GetScrolls().Current())
	{
		// modal.ts resolveTitle: once the cursor has moved onto a hyperlink,
		// the title says what Enter will do.
		FString Title = Scroll->Title;
		const int32 Line = Scroll->Cursor;
		// The world picker keeps its own title (modal.ts renderWorldSearch).
		if (Scroll->bMoved && !Scroll->bLinksOnly && Scroll->RawLines.IsValidIndex(Line) && Scroll->RawLines[Line].StartsWith(TEXT("!")))
		{
			Title.Reset();
			Title.AppendChar(static_cast<TCHAR>(0xAE));
			Title += Scroll->StatId >= 0 ? TEXT("Press ENTER to select this") : TEXT("Press ENTER for more info");
			Title.AppendChar(static_cast<TCHAR>(0xAF));
		}
		Screen.DrawTextWindow(Title, Scroll->RawLines, Scroll->Cursor + 1, Scroll->bViewingFile);
	}
	switch (Mode->GetPrompt())
	{
	case EZztPrompt::Chat:
		Screen.DrawChat(Mode->GetChatHistory(), Mode->GetPromptBuffer());
		break;
	case EZztPrompt::YesNo:
		Screen.DrawYesNo(Mode->GetPromptMessage(), bBlinkOn);
		break;
	case EZztPrompt::Dream:
	{
		// renderMultiLineEntry: the premise wrapped, the cursor on its last line.
		TArray<FString> Input = Mode->GetPromptBuffer().IsEmpty() ? TArray<FString>{FString()} : FZztTextScreen::Wrap(Mode->GetPromptBuffer());
		if (Input.Num() == 0)
		{
			Input.Add(FString());
		}
		TArray<FString> Lines = {TEXT("$Describe the world you want"), TEXT("Enter: dream  Esc: cancel"), FString()};
		for (int32 I = 0; I < Input.Num() - 1; ++I)
		{
			Lines.Add(Input[I]);
		}
		FString Last = Input.Last();
		Last.AppendChar(static_cast<TCHAR>(0xDB));
		Lines.Add(Last);
		Screen.DrawTextWindow(TEXT("Dream a world"), Lines, Lines.Num(), false);
		break;
	}
	case EZztPrompt::ColorPicker:
		Screen.DrawColorPicker(Mode->GetColorPicker());
		break;
	case EZztPrompt::WorldSearch:
	{
		// modal.ts renderWorldSearch: the list, its match count under the
		// instruction, and the search row near the window's foot.
		const FZztWorldSearch& Search = Mode->GetWorldSearch();
		const int32 LinePos = Search.LinePos();
		Screen.DrawTextWindow(TEXT("Choose a World"), Search.Lines(), LinePos, false);
		constexpr int32 WindowX = 5, WindowY = 3, WindowHeight = 18;
		constexpr int32 SearchRow = WindowY + WindowHeight - 2;
		const int32 Count = Search.Matches().Num();
		const int32 CountY = WindowY + 2 - LinePos + WindowHeight / 2 + 1;
		if (CountY >= WindowY + 3 && CountY < SearchRow)
		{
			const FString CountText = Count == 1 ? FString(TEXT("1 match")) : FString::Printf(TEXT("%d matches"), Count);
			Screen.Write(WindowX + 4 + FZztWorldSearch::DetailWidth - CountText.Len(), CountY, 0x1F, CountText);
		}
		const FString Label = TEXT("Type to search: ");
		FString Input = Search.Query;
		Input.AppendChar(static_cast<TCHAR>(0xDB));
		const int32 MaxInput = FZztWorldSearch::DetailWidth - Label.Len();
		Input = FZztWorldSearch::Fit(Input, MaxInput);
		Input += FString::ChrN(MaxInput - Input.Len(), TEXT(' '));
		Screen.Write(WindowX + 4, SearchRow, 0x70, Label + Input);
		break;
	}
	case EZztPrompt::PopupEntry:
		Screen.DrawPopupEntry(Mode->GetPromptMessage(), Mode->GetPromptBuffer());
		break;
	case EZztPrompt::SaveName:
		Screen.DrawEntry(TEXT("Save game:"), Mode->GetPromptBuffer(), 8, TEXT(".SAV"));
		break;
	case EZztPrompt::Entry:
		Screen.DrawEntry(Mode->GetEntryLabel(), Mode->GetPromptBuffer(), Mode->GetEntryWidth(), Mode->GetEntrySuffix());
		break;
	default:
		break;
	}
}

void AZztHud::DrawCells(const AZztGameMode* Mode, UTexture2D* Atlas)
{
	FTextureResource* AtlasResource = Atlas->GetResource();
	if (!AtlasResource)
	{
		return;
	}
	// player_tint.ts playerTintCells: a white-on-blue ☻ standing where a
	// player with a chosen colour stands is drawn on that colour, in white.
	TMap<int32, FColor> Tints;
	for (const FZztPlayer& Player : Mode->GetRoster())
	{
		if (Player.X <= 0 || Player.Y <= 0 || Player.X > FZztTextScreen::BoardCols || Player.Color.Len() != 7 || Player.Color[0] != TEXT('#'))
		{
			continue;
		}
		const FColor Tint = FColor::FromHex(Player.Color);
		Tints.Add((Player.Y - 1) * FZztTextScreen::Cols + (Player.X - 1), Tint);
	}
	// The title menu's swatch and the picker's typed preview are painted by
	// the same tint as the board's players (TITLE_COLOR_SWATCH, colorPickerPreview).
	if (Mode->IsOnTitle() && !Mode->GetPlayerColor().IsEmpty())
	{
		Tints.Add(23 * FZztTextScreen::Cols + 78, FColor::FromHex(Mode->GetPlayerColor()));
	}
	if (Mode->GetPrompt() == EZztPrompt::ColorPicker && Mode->GetColorPicker().Custom.Len() == FZztColorPicker::HexDigits)
	{
		Tints.Add(17 * FZztTextScreen::Cols + 31, FColor::FromHex(Mode->GetColorPicker().Custom));
	}

	const float CellW = Canvas->ClipX / FZztTextScreen::Cols;
	const float CellH = Canvas->ClipY / FZztTextScreen::Rows;
	for (int32 Y = 0; Y < FZztTextScreen::Rows; ++Y)
	{
		const float Y0 = FMath::FloorToFloat(Y * CellH);
		const float Y1 = FMath::FloorToFloat((Y + 1) * CellH);
		for (int32 X = 0; X < FZztTextScreen::Cols; ++X)
		{
			const FZztScreenCell& Cell = Screen.At(X, Y);
			if (!Cell.bSet)
			{
				continue;
			}
			const float X0 = FMath::FloorToFloat(X * CellW);
			const float X1 = FMath::FloorToFloat((X + 1) * CellW);
			FColor Background = Ega[(Cell.Color >> 4) & 0x0F];
			FColor Foreground = Ega[Cell.Color & 0x0F];
			const FColor* Tint = Tints.Find(Y * FZztTextScreen::Cols + X);
			if (Tint && Cell.Ch == 0x02 && Cell.Color == 0x1F)
			{
				Background = *Tint;
				Foreground = Ega[0x0F];
			}
			DrawRect(FLinearColor(Background), X0, Y0, X1 - X0, Y1 - Y0);
			// The glyph's cell of the 32x8 atlas, white ink tinted to the
			// foreground.
			const FVector2D UV0((Cell.Ch % 32) / 32.f, (Cell.Ch / 32) / 8.f);
			const FVector2D UV1(UV0.X + 1.f / 32.f, UV0.Y + 1.f / 8.f);
			FCanvasTileItem Glyph(FVector2D(X0, Y0), AtlasResource, FVector2D(X1 - X0, Y1 - Y0), UV0, UV1, FLinearColor(Foreground));
			Glyph.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Glyph);
		}
	}
}
