// The board editor's half of the game mode: main.ts's editor flow, from E on
// the title to leaving again. The session on the server owns the world;
// every change goes there and comes back as the message that draws it.
#include "ZztGameMode.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ZztConnection.h"
#include "ZztEditor.h"
#include "ZztTextScreen.h"
#include "ZztTitle.h"
#include "ZztView3D.h"

namespace
{
	// The keys that change the board at once; a read-only member is told so
	// instead. Z and N ask for a board lease, which the server refuses them.
	bool KeyMutates(const FKey& Key)
	{
		return Key == EKeys::SpaceBar || Key == EKeys::Delete || Key == EKeys::BackSpace || Key == EKeys::X;
	}

	// A key that also arrives as a typed character.
	bool IsPrintableKey(const FKey& Key)
	{
		static const FKey Printable[] = {
			EKeys::SpaceBar, EKeys::Zero, EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six,
			EKeys::Seven, EKeys::Eight, EKeys::Nine, EKeys::Semicolon, EKeys::Equals, EKeys::Comma, EKeys::Hyphen,
			EKeys::Period, EKeys::Slash, EKeys::Tilde, EKeys::LeftBracket, EKeys::Backslash, EKeys::RightBracket,
			EKeys::Apostrophe, EKeys::NumPadZero, EKeys::NumPadOne, EKeys::NumPadTwo, EKeys::NumPadThree,
			EKeys::NumPadFour, EKeys::NumPadFive, EKeys::NumPadSix, EKeys::NumPadSeven, EKeys::NumPadEight,
			EKeys::NumPadNine, EKeys::Multiply, EKeys::Add, EKeys::Subtract, EKeys::Decimal, EKeys::Divide,
		};
		for (const FKey& K : Printable)
		{
			if (Key == K)
			{
				return true;
			}
		}
		// The letters are named by themselves.
		const FString Name = Key.GetFName().ToString();
		return Name.Len() == 1 && FChar::IsAlpha(Name[0]);
	}

	// The board number at the front of an "id: name" entry, or -1.
	int32 EntryBoardId(const FString& Entry)
	{
		int32 Colon = INDEX_NONE;
		if (!Entry.FindChar(TEXT(':'), Colon))
		{
			return -1;
		}
		const FString Number = Entry.Left(Colon);
		return Number.IsNumeric() ? FCString::Atoi(*Number) : -1;
	}

	// A folder's path in lines that fit the text window, broken after a slash.
	TArray<FString> PathLines(const FString& Path)
	{
		constexpr int32 Width = 42;
		TArray<FString> Lines;
		FString Rest = Path;
		while (Rest.Len() > Width)
		{
			int32 Cut = Width;
			for (int32 I = Width - 1; I > 0; --I)
			{
				if (Rest[I] == TEXT('/') || Rest[I] == TEXT('\\'))
				{
					Cut = I + 1;
					break;
				}
			}
			Lines.Add(Rest.Left(Cut));
			Rest.RightChopInline(Cut);
		}
		Lines.Add(Rest);
		return Lines;
	}

	const int32 Patterns[5] = {21, 22, 23, 0, 31};
	const uint8 PatternChars[5] = {0xDB, 0xB2, 0xB1, 0x20, 0xCE};
}

void AZztGameMode::OpenEntry(const FString& Label, const FString& Suffix, int32 Width, const FString& Initial, TFunction<void(const FString*)> OnSubmit)
{
	Prompt = EZztPrompt::Entry;
	EntryLabel = Label;
	EntrySuffix = Suffix;
	EntryWidth = Width;
	PromptBuffer = Initial.Left(Width);
	EntrySubmit = MoveTemp(OnSubmit);
}

void AZztGameMode::EntryChar(TCHAR Ch)
{
	// entryKey "any": printable ASCII, up to the field's width.
	if (Ch >= TEXT(' ') && Ch < 0x7F && PromptBuffer.Len() < EntryWidth)
	{
		PromptBuffer.AppendChar(Ch);
	}
}

void AZztGameMode::StartEditor()
{
	// main.ts startEditor: a different kind of socket, never a room.
	Title->Stop();
	Scrolls.Clear();
	Prompt = EZztPrompt::None;
	AfterWindows = nullptr;
	bOnTitle = false;
	bEditing = true;
	bLeavingEditor = false;
	Editor = MakeShared<FZztEditorState>();
	Editor->Board.Init(FZztCell(), ZztEditor::BoardCols * ZztEditor::Rows);
	for (FZztCell& Cell : Editor->Board)
	{
		Cell.Ch = ' ';
		Cell.Color = 0x1F;
	}
	EditorWorld = Title->GetWorldName();
	EditorReconnectAttempt = 0;
	EditorReconnectAt = 0.0;
	EditorNotice.Reset();
	ConnectEditor();
}

void AZztGameMode::ConnectEditor()
{
	bEditorConnected = false;
	Connection->OnEditorMessage.Clear();
	Connection->OnEditorClosed.Clear();
	Connection->OnEditorMessage.AddUObject(this, &AZztGameMode::HandleEditorMessage);
	Connection->OnEditorClosed.AddUObject(this, &AZztGameMode::HandleEditorClosed);
	const FString* Token = EditorTokens.Find(EditorWorld);
	Connection->ConnectEditor(EditorWorld, Token ? *Token : FString());
}

void AZztGameMode::HandleEditorClosed()
{
	// main.ts reconnectEditor: the session outlives a dropped socket, so the
	// way back is a re-enter with the game path's capped backoff. Only what
	// this client owns is kept; the leases went with the old connection.
	if (!bEditing || bLeavingEditor || !Editor.IsValid())
	{
		return;
	}
	// Only a client that has seen a snapshot has a board and a cursor to go
	// back to; a first entry that never connected has neither.
	const bool bHadSession = bEditorConnected;
	bEditorConnected = false;
	Editor->bHavePendingLease = false;
	Editor->OnLeaseGranted = nullptr;
	Editor->bHaveActiveLease = false;
	Editor->bRetainLeaseOnClose = false;
	Prompt = EZztPrompt::None;
	Scrolls.Clear();
	Editor->CategoryMenu = -1;
	Editor->SidebarMenu.Reset();
	Editor->StatPrompt.Reset();
	Editor->ProgramEditor.Reset();
	Editor->bDrawing = false;
	Editor->MemberId.Reset();
	if (bHadSession || Editor->bRestore)
	{
		Editor->bRestore = true;
		Editor->bRestoreAsked = false;
		if (bHadSession)
		{
			Editor->RestoreBoardId = Editor->Properties.BoardId;
			Editor->RestoreX = Editor->CursorX;
			Editor->RestoreY = Editor->CursorY;
		}
	}
	EditorNotice = TEXT("Reconnecting...");
	const double Delay = FMath::Min(0.5 * FMath::Pow(2.0, static_cast<double>(EditorReconnectAttempt)), 8.0);
	++EditorReconnectAttempt;
	EditorReconnectAt = GetWorld()->GetRealTimeSeconds() + Delay;
}

void AZztGameMode::EditorTick(double Now)
{
	if (!bEditing || !Editor.IsValid())
	{
		return;
	}
	if (EditorReconnectAt > 0.0 && Now >= EditorReconnectAt)
	{
		EditorReconnectAt = 0.0;
		ConnectEditor();
	}
	if (Now >= Editor->NextBlink)
	{
		Editor->Blink = (Editor->Blink + 1) % ZztEditor::BlinkPhases;
		Editor->NextBlink = Now + ZztEditor::BlinkSeconds;
	}
	EditorMouse();
}

void AZztGameMode::EditorSend(const FString& Json)
{
	if (Connection && Connection->IsEditorSocket() && Connection->IsConnected())
	{
		Connection->SendRaw(Json);
	}
}

void AZztGameMode::LeaveEditor()
{
	// EditorAskSaveChanged on the way out (EDITOR.PAS:801-810).
	if (Editor->bModified)
	{
		OpenYesNo(TEXT("Save first? "), [this](bool bYes)
		{
			if (!bYes)
			{
				CloseEditor();
				return;
			}
			OpenEntry(TEXT("Save world as:"), FString(), 8, Editor->Properties.WorldName, [this](const FString* Name)
			{
				// An escaped or blank name keeps the editor open.
				if (Name && !Name->IsEmpty())
				{
					Editor->bExitAfterSave = true;
					SendEditorWorld(TEXT("save"), *Name);
				}
			});
		});
		return;
	}
	CloseEditor();
}

void AZztGameMode::CloseEditor()
{
	bLeavingEditor = true;
	// Leaving on purpose ends the membership, so its token is not shown again.
	EditorTokens.Remove(EditorWorld);
	EditorSend(ZztEditor::ExitMessage());
	Connection->OnEditorMessage.Clear();
	Connection->OnEditorClosed.Clear();
	Connection->Reset();
	bEditing = false;
	Editor.Reset();
	Prompt = EZztPrompt::None;
	Scrolls.Clear();
	EditorReconnectAt = 0.0;
	ReleaseEditorMouse();
	ShowTitle(EditorWorld);
}

void AZztGameMode::SetEditorBoardCell(const FZztCell& Cell)
{
	if (Cell.X >= 0 && Cell.X < ZztEditor::BoardCols && Cell.Y >= 0 && Cell.Y < ZztEditor::Rows)
	{
		Editor->Board[Cell.Y * ZztEditor::BoardCols + Cell.X] = Cell;
	}
}

void AZztGameMode::HandleEditorMessage(const FString& Json)
{
	if (!bEditing || !Editor.IsValid())
	{
		return;
	}
	FZztEditorMessage M;
	if (!ZztEditor::ParseMessage(Json, M))
	{
		return;
	}
	FZztEditorState& E = *Editor;
	if (M.Type == TEXT("editorSnapshot"))
	{
		bEditorConnected = true;
		EditorReconnectAttempt = 0;
		EditorNotice.Reset();
		if (!M.ResumeToken.IsEmpty())
		{
			EditorTokens.Add(EditorWorld, M.ResumeToken);
		}
		// Broadcast to every member with the acting member's id: only a
		// snapshot that is ours may move our cursor or say what we may do.
		const bool bForMe = E.MemberId.IsEmpty() || M.MemberId.IsEmpty() || M.MemberId == E.MemberId;
		if (!M.MemberId.IsEmpty() && E.MemberId.IsEmpty())
		{
			E.MemberId = M.MemberId;
		}
		if (bForMe)
		{
			E.bReadOnly = M.bReadOnly;
			E.Inspect = M.Inspect;
			E.CursorX = M.Inspect.X;
			E.CursorY = M.Inspect.Y;
		}
		if (M.bHasPresence)
		{
			E.Presence = M.Presence;
		}
		const bool bSameBoard = ZztEditor::MessageIsForBoard(M.Properties.BoardId, E.Properties.BoardId);
		// adoptEditorProperties: the board half only when it is ours; the
		// world half (the board list, the world name) always.
		if (bForMe || M.Properties.BoardId == E.Properties.BoardId)
		{
			E.Properties = M.Properties;
		}
		else
		{
			E.Properties.Boards = M.Properties.Boards;
			E.Properties.WorldName = M.Properties.WorldName;
		}
		if (M.bHasMenus)
		{
			E.Menus = M.Menus;
		}
		if (bForMe || bSameBoard)
		{
			for (FZztCell& Cell : E.Board)
			{
				Cell = FZztCell();
				Cell.Ch = ' ';
				Cell.Color = 0x1F;
			}
			for (const FZztCell& Cell : M.Cells)
			{
				SetEditorBoardCell(Cell);
			}
		}
		if (bForMe && E.bRestore)
		{
			// Back to the board this client was on, asked for once: the
			// switch answers with a snapshot of its own, and a switch the
			// session refuses (the board is gone) leaves this client on the
			// board it was given. Then the cursor goes back where it was.
			if (!E.bRestoreAsked && M.Properties.BoardId != E.RestoreBoardId)
			{
				E.bRestoreAsked = true;
				SendEditorBoard(TEXT("switch"), FString(), E.RestoreBoardId);
			}
			else
			{
				E.bRestore = false;
				E.bRestoreAsked = false;
				if (M.Properties.BoardId == E.RestoreBoardId)
				{
					E.CursorX = E.RestoreX;
					E.CursorY = E.RestoreY;
					SendEditorInspect();
				}
			}
		}
	}
	else if (M.Type == TEXT("editorInspect"))
	{
		if (ZztEditor::ReplyMatchesCursor(E.CursorX, E.CursorY, M.Inspect))
		{
			E.Inspect = M.Inspect;
		}
	}
	else if (M.Type == TEXT("editorPresence"))
	{
		E.Presence = M.Presence;
	}
	else if (M.Type == TEXT("editorLease"))
	{
		if (M.Lease.Op == TEXT("refused"))
		{
			E.bHavePendingLease = false;
			E.OnLeaseGranted = nullptr;
			if (M.Lease.Error == TEXT("read-only"))
			{
				ShowEditorReadOnly();
				return;
			}
			const FString Name = M.Lease.HolderName.IsEmpty() ? FString(TEXT("Another editor")) : M.Lease.HolderName;
			Scrolls.OfferSelectList(TEXT("Already editing"), {TEXT("Ok")}, [](const FString&) {},
				{FString::Printf(TEXT("%s is editing this %s."), *Name, *M.Lease.Kind)});
			return;
		}
		if (M.Lease.Op != TEXT("granted") || !E.bHavePendingLease || !M.Lease.Matches(E.PendingLease))
		{
			return;
		}
		TFunction<void()> Granted = MoveTemp(E.OnLeaseGranted);
		E.OnLeaseGranted = nullptr;
		E.bHavePendingLease = false;
		E.bHaveActiveLease = true;
		E.ActiveLease = M.Lease;
		if (Granted)
		{
			Granted();
		}
	}
	else if (M.Type == TEXT("editorDiff"))
	{
		if (!ZztEditor::MessageIsForBoard(M.bHasBoardId ? M.BoardId : -1, E.Properties.BoardId))
		{
			return;
		}
		// EditorPrepareModifyTile's wasModified, set on the reply: a refused
		// edit sends no cells and so cannot dirty the world.
		if (M.Cells.Num() > 0)
		{
			E.bModified = true;
		}
		for (const FZztCell& Cell : M.Cells)
		{
			SetEditorBoardCell(Cell);
		}
		if (M.MemberId.IsEmpty() || M.MemberId == E.MemberId)
		{
			if (ZztEditor::ReplyMatchesCursor(E.CursorX, E.CursorY, M.Inspect))
			{
				E.Inspect = M.Inspect;
			}
			if (E.bStatEditAfterPlace)
			{
				// EditorEditStat right after AddStat.
				E.bStatEditAfterPlace = false;
				if (M.Inspect.bHasStat && M.Inspect.StatId >= 0)
				{
					const FZztEditorInspect Placed = M.Inspect;
					RequestEditorLease(TEXT("stat"), Placed.StatId, [this, Placed]() { OpenEditorStatSettings(Placed); });
				}
			}
		}
	}
	else if (M.Type == TEXT("editorProperties"))
	{
		// Sent only for an accepted Board Information or world-name change.
		E.bModified = true;
		if (M.Properties.BoardId == E.Properties.BoardId)
		{
			E.Properties = M.Properties;
		}
		else
		{
			E.Properties.Boards = M.Properties.Boards;
			E.Properties.WorldName = M.Properties.WorldName;
		}
		if (M.bHasScreen && M.Cells.Num() > 0)
		{
			for (FZztCell& Cell : E.Board)
			{
				Cell = FZztCell();
				Cell.Ch = ' ';
				Cell.Color = 0x1F;
			}
			for (const FZztCell& Cell : M.Cells)
			{
				SetEditorBoardCell(Cell);
			}
		}
	}
	else if (M.Type == TEXT("editorStatSettings"))
	{
		if (M.Cells.Num() > 0)
		{
			E.bModified = true;
		}
		for (const FZztCell& Cell : M.Cells)
		{
			SetEditorBoardCell(Cell);
		}
		E.Inspect = M.Inspect;
		E.CursorX = M.Inspect.X;
		E.CursorY = M.Inspect.Y;
	}
	else if (M.Type == TEXT("editorProgramText"))
	{
		// The code editor; Escape saves (EditorEditStatText has no cancel).
		E.bRetainLeaseOnClose = false;
		FZztProgramEditor Program;
		Program.Title = M.Prompt.IsEmpty() ? FString(TEXT("Edit Program")) : M.Prompt;
		Program.Lines = M.Lines.Num() > 0 ? M.Lines : TArray<FString>{FString()};
		Program.StatId = M.StatId;
		Program.Labels = M.Labels;
		Program.Warnings = M.Warnings;
		E.ProgramEditor = MoveTemp(Program);
	}
	else if (M.Type == TEXT("editorBoardData"))
	{
		SaveEditorFile(M.Name, TEXT("BRD"), M.Data);
	}
	else if (M.Type == TEXT("editorWorldData"))
	{
		SaveEditorFile(M.Name, TEXT("ZZT"), M.Data);
	}
	else if (M.Type == TEXT("editorSaveResult"))
	{
		if (!M.Error.IsEmpty())
		{
			// A failed save on the way out keeps the editor open.
			E.bExitAfterSave = false;
			Scrolls.OfferSelectList(TEXT("Cannot save"), {TEXT("Ok")}, [](const FString&) {}, {M.Error});
			return;
		}
		E.bModified = false;
		if (E.bExitAfterSave)
		{
			E.bExitAfterSave = false;
			CloseEditor();
			return;
		}
		Scrolls.OfferSelectList(TEXT("Saved"), {TEXT("Ok")}, [](const FString&) {},
			{FString::Printf(TEXT("World published as %s."), *M.World), TEXT("It now appears in the world picker.")});
	}
	else if (M.Type == TEXT("editorTestPlay"))
	{
		if (!M.Error.IsEmpty() || M.World.IsEmpty())
		{
			Scrolls.OfferSelectList(TEXT("Cannot test"), {TEXT("Ok")}, [](const FString&) {},
				{M.Error.IsEmpty() ? FString(TEXT("Could not start test play.")) : M.Error});
			return;
		}
		// Test play leaves the session on purpose, token and all, and joins
		// the copy the session made as an ordinary room.
		bLeavingEditor = true;
		EditorTokens.Remove(EditorWorld);
		EditorSend(ZztEditor::ExitMessage());
		Connection->OnEditorMessage.Clear();
		Connection->OnEditorClosed.Clear();
		bEditing = false;
		Editor.Reset();
		EditorReconnectAt = 0.0;
		ReleaseEditorMouse();
		Title->Show(M.World);
		PlayWorld();
	}
}

void AZztGameMode::SendEditorInspect()
{
	EditorSend(ZztEditor::InspectMessage(Editor->CursorX, Editor->CursorY));
}

void AZztGameMode::SendEditorEdit(const FString& Op, int32 Char)
{
	EditorSend(ZztEditor::EditMessage(Op, Editor->CursorX, Editor->CursorY, Editor->Brush, Char));
}

void AZztGameMode::SendEditorStat(const FString& Field, int32 Value)
{
	if (!Editor->Inspect.bHasStat || Editor->Inspect.StatId < 0)
	{
		return;
	}
	EditorSend(ZztEditor::StatMessage(Editor->Inspect.StatId, Field, Value));
}

void AZztGameMode::SendEditorProgram(int32 StatId)
{
	RequestEditorLease(TEXT("stat"), StatId, [this, StatId]()
	{
		Editor->bRetainLeaseOnClose = true;
		EditorSend(ZztEditor::ProgramMessage(StatId));
	});
}

void AZztGameMode::SendEditorProperty(const FString& Field, const FString* Text, const int32* Value, const bool* BoolValue, const int32* Exit)
{
	EditorSend(ZztEditor::PropertyMessage(Field, Text, Value, BoolValue, Exit));
}

void AZztGameMode::SendEditorBoard(const FString& Op, const FString& Name, int32 BoardId, const FString& Data)
{
	if (Editor->bReadOnly && (Op == TEXT("add") || Op == TEXT("import") || Op == TEXT("clear") || Op == TEXT("new")))
	{
		ShowEditorReadOnly();
		return;
	}
	EditorSend(ZztEditor::BoardMessage(Op, Name, BoardId, Data));
}

void AZztGameMode::SendEditorWorld(const FString& Op, const FString& Name, const FString& Data, const FString& AccountId)
{
	if (Editor->bReadOnly && Op != TEXT("download"))
	{
		ShowEditorReadOnly();
		return;
	}
	EditorSend(ZztEditor::WorldMessage(Op, Name, Data, AccountId));
}

void AZztGameMode::RequestEditorLease(const FString& Kind, int32 StatId, TFunction<void()> OnGranted)
{
	if (!bEditorConnected)
	{
		return;
	}
	if (Editor->bReadOnly)
	{
		ShowEditorReadOnly();
		return;
	}
	FZztEditorLease Lease;
	Lease.Kind = Kind;
	Lease.BoardId = Editor->Properties.BoardId;
	Lease.StatId = StatId;
	if (Editor->bHaveActiveLease && Editor->ActiveLease.Matches(Lease))
	{
		OnGranted();
		return;
	}
	ReleaseEditorLease();
	Editor->bHavePendingLease = true;
	Editor->PendingLease = Lease;
	Editor->OnLeaseGranted = MoveTemp(OnGranted);
	EditorSend(ZztEditor::LeaseMessage(TEXT("request"), Lease));
}

void AZztGameMode::ReleaseEditorLease()
{
	if (!Editor.IsValid())
	{
		return;
	}
	const bool bHad = Editor->bHaveActiveLease;
	const FZztEditorLease Lease = Editor->ActiveLease;
	Editor->bHaveActiveLease = false;
	Editor->bRetainLeaseOnClose = false;
	if (bHad)
	{
		EditorSend(ZztEditor::LeaseMessage(TEXT("release"), Lease));
	}
}

void AZztGameMode::ShowEditorReadOnly()
{
	Scrolls.OfferSelectList(TEXT("Read-only"), {TEXT("Ok")}, [](const FString&) {},
		{TEXT("You can look around, but this world is read-only for this account.")});
}

void AZztGameMode::ShowEditorWindow(const FString& Title, const TArray<FString>& Lines)
{
	Scrolls.OfferSelectList(Title, {TEXT("Ok")}, [](const FString&) {}, Lines);
}

uint32 AZztGameMode::WindowState() const
{
	uint32 State = static_cast<uint32>(Prompt);
	State |= (Scrolls.IsOpen() ? 1u : 0u) << 8;
	State |= (bOnTitle ? 1u : 0u) << 9;
	State |= (bEditing ? 1u : 0u) << 10;
	if (Editor.IsValid())
	{
		State |= (Editor->SidebarMenu.IsSet() ? 1u : 0u) << 11;
		State |= (Editor->StatPrompt.IsSet() ? 1u : 0u) << 12;
		State |= (Editor->ProgramEditor.IsSet() ? 1u : 0u) << 13;
		State |= (Editor->CategoryMenu >= 0 ? 1u : 0u) << 14;
		State |= (Editor->bTextMode ? 1u : 0u) << 15;
	}
	if (const FZztScroll* Top = Scrolls.Current())
	{
		State ^= GetTypeHash(Top->Title) & 0xFFFF0000u;
	}
	return State;
}

void AZztGameMode::EditorMouse()
{
	// The editor shows the mouse and leaves it free, so a press reads the
	// cell under it (UZztGameViewportClient hands the presses and drags over).
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	if (PC && !PC->bShowMouseCursor)
	{
		PC->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetHideCursorDuringCapture(false);
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->SetInputMode(InputMode);
	}
}

void AZztGameMode::ReleaseEditorMouse()
{
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->bShowMouseCursor = false;
		PC->SetInputMode(FInputModeGameOnly());
	}
}

bool AZztGameMode::IsEditorWindowOpen() const
{
	return bEditing && Editor.IsValid() && Editor->ProgramEditor.IsSet();
}

void AZztGameMode::MoveEditorCursor(int32 X, int32 Y)
{
	Editor->CursorX = FMath::Clamp(X, 1, ZztEditor::BoardCols);
	Editor->CursorY = FMath::Clamp(Y, 1, ZztEditor::Rows);
	// The cursor answers at once; the tile readout follows in the reply.
	Editor->Inspect.X = Editor->CursorX;
	Editor->Inspect.Y = Editor->CursorY;
}

bool AZztGameMode::EditorTextKey(const FKey& Key)
{
	// F4 text entry (EDITOR.PAS:459-475): Enter or Escape leaves it,
	// Backspace erases leftwards; characters come in EditorTextChar.
	if (Key == EKeys::Enter || Key == EKeys::Escape)
	{
		Editor->bTextMode = false;
		return true;
	}
	if (Key == EKeys::BackSpace || Key == EKeys::Delete)
	{
		if (Editor->bReadOnly)
		{
			ShowEditorReadOnly();
			return true;
		}
		if (Editor->CursorX > 1)
		{
			// editor_input.ts optimisticEditorEraseCell: drawn before the reply.
			FZztCell Erased;
			Erased.X = Editor->CursorX - 2;
			Erased.Y = Editor->CursorY - 1;
			Erased.Ch = ' ';
			Erased.Color = 0x0F;
			MoveEditorCursor(Editor->CursorX - 1, Editor->CursorY);
			SendEditorEdit(TEXT("erase"));
			SetEditorBoardCell(Erased);
		}
		return true;
	}
	return false;
}

bool AZztGameMode::EditorTextChar(TCHAR Ch)
{
	if (Ch < 0x20 || Ch >= 0x80)
	{
		return false;
	}
	if (Editor->bReadOnly)
	{
		ShowEditorReadOnly();
		return true;
	}
	FZztCell Typed;
	Typed.X = Editor->CursorX - 1;
	Typed.Y = Editor->CursorY - 1;
	Typed.Ch = static_cast<uint8>(Ch);
	Typed.Color = ZztEditor::TextRenderColor(Editor->Brush.Color);
	SendEditorEdit(TEXT("text"), static_cast<int32>(Ch));
	SetEditorBoardCell(Typed);
	if (Editor->CursorX < ZztEditor::BoardCols)
	{
		MoveEditorCursor(Editor->CursorX + 1, Editor->CursorY);
	}
	return true;
}

bool AZztGameMode::EditorKey(const FKey& Key, bool bRepeat, bool bShift, bool bCtrl)
{
	if (!bEditing || !Editor.IsValid())
	{
		return false;
	}
	FZztEditorState& E = *Editor;
	if (E.ProgramEditor.IsSet())
	{
		if (E.ProgramEditor->Key(Key, bCtrl) == FZztProgramEditor::EResult::Close)
		{
			const int32 StatId = E.ProgramEditor->StatId;
			const TArray<FString> Lines = E.ProgramEditor->Lines;
			E.ProgramEditor.Reset();
			EditorSend(ZztEditor::ProgramSaveMessage(StatId, Lines));
			if (!E.bRetainLeaseOnClose)
			{
				ReleaseEditorLease();
			}
		}
		return true;
	}
	if (!bEditorConnected)
	{
		// While away only leaving works.
		if (Key == EKeys::Escape)
		{
			CloseEditor();
		}
		return true;
	}
	if (E.StatPrompt.IsSet())
	{
		return EditorStatPromptKey(Key);
	}
	if (E.SidebarMenu.IsSet())
	{
		FZztSidebarMenu& Menu = *E.SidebarMenu;
		if (Key == EKeys::Escape)
		{
			CloseEditorSidebarMenu();
		}
		else if (Key == EKeys::Up || Key == EKeys::Left)
		{
			Menu.Selected = FMath::Max(0, Menu.Selected - 1);
		}
		else if (Key == EKeys::Down || Key == EKeys::Right)
		{
			Menu.Selected = FMath::Min(Menu.Items.Num() - 1, Menu.Selected + 1);
		}
		else if (Key == EKeys::Home)
		{
			Menu.Selected = 0;
		}
		else if (Key == EKeys::End)
		{
			Menu.Selected = Menu.Items.Num() - 1;
		}
		else if (Key == EKeys::Enter || Key == EKeys::SpaceBar)
		{
			PickEditorSidebarItem(Menu.Selected);
		}
		// A shortcut letter arrives in EditorChar.
		return true;
	}
	if (E.CategoryMenu >= 0)
	{
		// The single key after F1/F2/F3: a shortcut (in EditorChar) places;
		// Escape or any other key closes the picker.
		if (!Key.IsModifierKey() && !IsPrintableKey(Key))
		{
			E.CategoryMenu = -1;
		}
		return true;
	}
	if (E.bTextMode)
	{
		if (EditorTextKey(Key))
		{
			return true;
		}
		// The printable keys type; the rest (arrows, F-keys) act as usual.
		if (IsPrintableKey(Key) || Key.IsModifierKey())
		{
			return true;
		}
	}
	// Escape closes the collaborator legend before it means leave.
	if (E.bPresencePanel && Key == EKeys::Escape)
	{
		E.bPresencePanel = false;
		return true;
	}
	if (E.bReadOnly && KeyMutates(Key))
	{
		ShowEditorReadOnly();
		return true;
	}
	int32 NextX = E.CursorX;
	int32 NextY = E.CursorY;
	if (Key == EKeys::Escape || Key == EKeys::Q)
	{
		LeaveEditor();
		return true;
	}
	else if (Key == EKeys::F4)
	{
		E.bTextMode = !E.bTextMode;
		return true;
	}
	else if (Key == EKeys::Z)
	{
		RequestEditorLease(TEXT("board"), -1, [this]()
		{
			OpenYesNo(TEXT("Clear board? "), [this](bool bYes)
			{
				if (bYes)
				{
					SendEditorBoard(TEXT("clear"));
				}
			});
		});
		return true;
	}
	else if (Key == EKeys::N)
	{
		RequestEditorLease(TEXT("board"), -1, [this]()
		{
			OpenYesNo(TEXT("Make new world? "), [this](bool bYes)
			{
				if (bYes)
				{
					SendEditorBoard(TEXT("new"));
				}
			});
		});
		return true;
	}
	else if (Key == EKeys::H)
	{
		OpenFetchedWindow(TEXT("/api/help?file=EDITOR.HLP&title=EDITOR.HLP"), TEXT("World editor help"));
		return true;
	}
	else if (Key == EKeys::W)
	{
		E.bPresencePanel = !E.bPresencePanel;
		return true;
	}
	else if (Key == EKeys::Up || Key == EKeys::NumPadEight)
	{
		--NextY;
	}
	else if (Key == EKeys::Down || Key == EKeys::NumPadTwo)
	{
		++NextY;
	}
	else if (Key == EKeys::Left || Key == EKeys::NumPadFour)
	{
		--NextX;
	}
	else if (Key == EKeys::Right || Key == EKeys::NumPadSix)
	{
		++NextX;
	}
	else if (Key == EKeys::SpaceBar)
	{
		SendEditorEdit(TEXT("place"));
		return true;
	}
	else if (Key == EKeys::Delete || Key == EKeys::BackSpace)
	{
		SendEditorEdit(TEXT("erase"));
		return true;
	}
	else if (Key == EKeys::X)
	{
		SendEditorEdit(TEXT("fill"));
		return true;
	}
	else if (Key == EKeys::F1 || Key == EKeys::F2 || Key == EKeys::F3)
	{
		OpenEditorCategoryMenu(Key == EKeys::F1 ? TEXT("f1") : Key == EKeys::F2 ? TEXT("f2") : TEXT("f3"));
		return true;
	}
	else if (Key == EKeys::I)
	{
		RequestEditorLease(TEXT("board"), -1, [this]() { OpenEditorBoardInfo(); });
		return true;
	}
	else if (Key == EKeys::B)
	{
		OpenEditorBoardList();
		return true;
	}
	else if (Key == EKeys::T)
	{
		OpenEditorTransfer();
		return true;
	}
	else if (Key == EKeys::S)
	{
		OpenEditorWorldMenu();
		return true;
	}
	else if (Key == EKeys::Enter)
	{
		if (E.Inspect.bHasStat)
		{
			const FZztEditorInspect Inspect = E.Inspect;
			RequestEditorLease(TEXT("stat"), Inspect.StatId, [this, Inspect]() { OpenEditorStatSettings(Inspect); });
			return true;
		}
		E.Brush.Element = E.Inspect.ElementId;
		E.Brush.Character = E.Inspect.Character;
		E.Brush.Color = E.Inspect.Color;
		E.Brush.bCopied = true;
		return true;
	}
	else if (Key == EKeys::P)
	{
		// The copied slot steps to the first pattern, as an element that is
		// no pattern does (indexOf's -1).
		int32 Index = E.Brush.bCopied ? 4 : -1;
		for (int32 I = 0; I < 5 && !E.Brush.bCopied; ++I)
		{
			if (Patterns[I] == E.Brush.Element)
			{
				Index = I;
				break;
			}
		}
		const int32 Next = (Index + 1) % 5;
		E.Brush.Element = Patterns[Next];
		E.Brush.Character = PatternChars[Next];
		E.Brush.bCopied = false;
		return true;
	}
	else if (Key == EKeys::C)
	{
		const int32 Fg = E.Brush.Color & 0x0F;
		E.Brush.Color = static_cast<uint8>(Fg == 15 ? 9 : Fg + 1);
		return true;
	}
	else if (Key == EKeys::Tab)
	{
		E.bDrawing = !E.bDrawing;
		return true;
	}
	else
	{
		// Unbound keys still belong to the editor, never to the game.
		return true;
	}
	// An arrow: Shift lays the pattern at the old square before moving
	// (EDITOR.PAS:397-411), and draw mode lays it at the new one.
	if (bShift)
	{
		if (E.bReadOnly)
		{
			ShowEditorReadOnly();
			return true;
		}
		SendEditorEdit(TEXT("place"));
	}
	MoveEditorCursor(NextX, NextY);
	SendEditorInspect();
	if (E.bDrawing)
	{
		if (E.bReadOnly)
		{
			ShowEditorReadOnly();
			return true;
		}
		SendEditorEdit(TEXT("place"));
	}
	return true;
}

bool AZztGameMode::EditorChar(TCHAR Ch)
{
	if (!bEditing || !Editor.IsValid() || !bEditorConnected)
	{
		return false;
	}
	FZztEditorState& E = *Editor;
	if (E.ProgramEditor.IsSet())
	{
		E.ProgramEditor->Char(Ch);
		return true;
	}
	if (E.StatPrompt.IsSet())
	{
		return true;
	}
	if (E.SidebarMenu.IsSet())
	{
		const FString Pressed = FString::Chr(FChar::ToUpper(Ch));
		for (int32 I = 0; I < E.SidebarMenu->Items.Num(); ++I)
		{
			const FZztSidebarMenuItem& Item = E.SidebarMenu->Items[I];
			const FString Shortcut = (Item.Shortcut.IsEmpty() ? Item.Label.Left(1) : Item.Shortcut).ToUpper();
			if (Shortcut == Pressed)
			{
				E.SidebarMenu->Selected = I;
				PickEditorSidebarItem(I);
				break;
			}
		}
		return true;
	}
	if (E.CategoryMenu >= 0)
	{
		const FZztEditorMenu Menu = E.Menus.IsValidIndex(E.CategoryMenu) ? E.Menus[E.CategoryMenu] : FZztEditorMenu();
		E.CategoryMenu = -1;
		const FString Pressed = FString::Chr(FChar::ToUpper(Ch));
		for (const FZztEditorElementItem& Item : Menu.Items)
		{
			if (Item.Shortcut.ToUpper() == Pressed)
			{
				SelectEditorMenuItem(Item);
				break;
			}
		}
		return true;
	}
	if (E.bTextMode)
	{
		return EditorTextChar(Ch);
	}
	return true;
}

void AZztGameMode::EditorPointer(int32 X, int32 Y, bool bDrag)
{
	if (!bEditing || !Editor.IsValid() || !bEditorConnected || Prompt != EZztPrompt::None || Scrolls.IsOpen() || Editor->ProgramEditor.IsSet())
	{
		return;
	}
	if (X < 0 || X >= ZztEditor::BoardCols || Y < 0 || Y >= ZztEditor::Rows)
	{
		return;
	}
	FZztEditorState& E = *Editor;
	if (bDrag)
	{
		if (!E.bPointerDrawing || E.bReadOnly || (E.CursorX == X + 1 && E.CursorY == Y + 1))
		{
			return;
		}
		E.CursorX = X + 1;
		E.CursorY = Y + 1;
		SendEditorEdit(TEXT("place"));
		return;
	}
	if (E.bReadOnly)
	{
		ShowEditorReadOnly();
		return;
	}
	E.CursorX = X + 1;
	E.CursorY = Y + 1;
	E.bPointerDrawing = true;
	SendEditorEdit(TEXT("place"));
}

void AZztGameMode::EditorPointerUp()
{
	if (Editor.IsValid())
	{
		Editor->bPointerDrawing = false;
	}
}

void AZztGameMode::OpenEditorCategoryMenu(const FString& Key)
{
	for (int32 I = 0; I < Editor->Menus.Num(); ++I)
	{
		if (Editor->Menus[I].Key.Equals(Key, ESearchCase::IgnoreCase) && Editor->Menus[I].Items.Num() > 0)
		{
			Editor->CategoryMenu = I;
			Editor->bPresencePanel = false;
			return;
		}
	}
}

void AZztGameMode::SelectEditorMenuItem(const FZztEditorElementItem& Item)
{
	// The server's "element" op is EditorLoop's AddStat path; for a
	// stat-backed element the reply then opens its stat editor.
	Editor->Brush.Element = Item.ElementId;
	Editor->Brush.Character = Item.Character;
	Editor->Brush.Color = Item.Color;
	Editor->Brush.bCopied = false;
	if (Editor->bReadOnly)
	{
		ShowEditorReadOnly();
		return;
	}
	Editor->bStatEditAfterPlace = true;
	SendEditorEdit(TEXT("element"));
}

void AZztGameMode::OpenEditorSidebarMenu(FZztSidebarMenu&& Menu)
{
	Editor->CategoryMenu = -1;
	Editor->bPresencePanel = false;
	Editor->SidebarMenu = MoveTemp(Menu);
}

void AZztGameMode::CloseEditorSidebarMenu(bool bReleaseLease)
{
	if (!Editor->SidebarMenu.IsSet())
	{
		return;
	}
	const bool bRelease = bReleaseLease && Editor->SidebarMenu->bReleaseLeaseOnClose;
	Editor->SidebarMenu.Reset();
	if (bRelease)
	{
		ReleaseEditorLease();
	}
}

void AZztGameMode::PickEditorSidebarItem(int32 Index)
{
	if (!Editor->SidebarMenu.IsSet() || !Editor->SidebarMenu->Items.IsValidIndex(Index))
	{
		return;
	}
	TFunction<void()> OnPick = Editor->SidebarMenu->Items[Index].OnPick;
	// A pick that opens nothing leaves the menu to close.
	const FString Title = Editor->SidebarMenu->Title;
	if (OnPick)
	{
		OnPick();
	}
	if (Editor.IsValid() && Editor->SidebarMenu.IsSet() && Editor->SidebarMenu->Title == Title)
	{
		CloseEditorSidebarMenu();
	}
}

void AZztGameMode::OpenEditorBoardInfo()
{
	// EditorEditBoardInfo: every choice becomes one editorProperty; the
	// session validates the ranges.
	const FZztEditorProperties P = Editor->Properties;
	auto YesNo = [](bool b) { return b ? TEXT("Yes") : TEXT("No"); };
	auto Exit = [&P](int32 I) { return ZztEditor::BoardName(P, P.NeighborBoards[I]); };
	TArray<TPair<FString, FString>> Choices = {
		{TEXT("boardTitle"), FString::Printf(TEXT("Title: %s"), P.BoardName.IsEmpty() ? TEXT("Untitled") : *P.BoardName)},
		{TEXT("maxShots"), FString::Printf(TEXT("Can fire: %d shots."), P.MaxShots)},
		{TEXT("dark"), FString::Printf(TEXT("Board is dark: %s"), YesNo(P.bIsDark))},
		{TEXT("exit0"), FString::Printf(TEXT("Board %c: %s"), static_cast<TCHAR>(0x18), *Exit(0))},
		{TEXT("exit1"), FString::Printf(TEXT("Board %c: %s"), static_cast<TCHAR>(0x19), *Exit(1))},
		{TEXT("exit2"), FString::Printf(TEXT("Board %c: %s"), static_cast<TCHAR>(0x1B), *Exit(2))},
		{TEXT("exit3"), FString::Printf(TEXT("Board %c: %s"), static_cast<TCHAR>(0x1A), *Exit(3))},
		{TEXT("reenter"), FString::Printf(TEXT("Re-enter when zapped: %s"), YesNo(P.bReenterWhenZapped))},
		{TEXT("timeLimit"), FString::Printf(TEXT("Time limit, 0=None: %d sec."), P.TimeLimitSec)},
		{TEXT("worldName"), FString::Printf(TEXT("World name: %s"), P.WorldName.IsEmpty() ? TEXT("Untitled") : *P.WorldName)},
	};
	TArray<FString> Entries;
	TMap<FString, FString> Actions;
	for (const TPair<FString, FString>& Choice : Choices)
	{
		Entries.Add(Choice.Value);
		Actions.Add(Choice.Value, Choice.Key);
	}
	Entries.Add(TEXT("Quit!"));
	Scrolls.OfferSelectList(TEXT("Board Information"), Entries, [this, Actions, P](const FString& Picked)
	{
		const FString* Found = Actions.Find(Picked);
		if (!Found || !Editor.IsValid())
		{
			return;
		}
		const FString Action = *Found;
		if (Action == TEXT("boardTitle"))
		{
			OpenEntry(TEXT("New title for board:"), FString(), 20, P.BoardName, [this](const FString* Text)
			{
				if (Text)
				{
					SendEditorProperty(TEXT("boardTitle"), Text, nullptr, nullptr, nullptr);
				}
			});
		}
		else if (Action == TEXT("worldName"))
		{
			OpenEntry(TEXT("World name:"), FString(), 20, P.WorldName, [this](const FString* Text)
			{
				if (Text)
				{
					SendEditorProperty(TEXT("worldName"), Text, nullptr, nullptr, nullptr);
				}
			});
		}
		else if (Action == TEXT("maxShots"))
		{
			OpenEditorNumber(TEXT("Maximum shots?"), P.MaxShots, 255, TEXT("maxShots"));
		}
		else if (Action == TEXT("timeLimit"))
		{
			OpenEditorNumber(TEXT("Time limit?"), P.TimeLimitSec, 32767, TEXT("timeLimit"));
		}
		else if (Action == TEXT("dark"))
		{
			const bool bDark = !P.bIsDark;
			SendEditorProperty(TEXT("dark"), nullptr, nullptr, &bDark, nullptr);
		}
		else if (Action == TEXT("reenter"))
		{
			const bool bReenter = !P.bReenterWhenZapped;
			SendEditorProperty(TEXT("reenter"), nullptr, nullptr, &bReenter, nullptr);
		}
		else if (Action.StartsWith(TEXT("exit")))
		{
			OpenEditorExitPicker(FCString::Atoi(*Action.Right(1)));
		}
	});
}

void AZztGameMode::OpenEditorNumber(const FString& Label, int32 Current, int32 Maximum, const FString& Field)
{
	OpenEntry(Label, Field == TEXT("timeLimit") ? TEXT(" Sec") : FString(), FString::FromInt(Maximum).Len(), FString::FromInt(Current),
		[this, Maximum, Field](const FString* Text)
	{
		if (!Text || Text->IsEmpty() || !Text->IsNumeric() || Text->Contains(TEXT(".")) || Text->Contains(TEXT("-")))
		{
			return;
		}
		const int32 Value = FCString::Atoi(**Text);
		if (Value <= Maximum)
		{
			SendEditorProperty(Field, nullptr, &Value, nullptr, nullptr);
		}
	});
}

void AZztGameMode::OpenEditorExitPicker(int32 Exit)
{
	const TCHAR Arrows[4] = {0x18, 0x19, 0x1B, 0x1A};
	FString Title = TEXT("Select Board ");
	Title.AppendChar(Arrows[FMath::Clamp(Exit, 0, 3)]);
	Scrolls.OfferSelectList(Title, ZztEditor::BoardEntries(Editor->Properties, true), [this, Exit](const FString& Entry)
	{
		const int32 Target = EntryBoardId(Entry);
		if (Target >= 0 && Editor.IsValid())
		{
			SendEditorProperty(TEXT("exit"), nullptr, &Target, nullptr, &Exit);
		}
	});
}

void AZztGameMode::OpenEditorStatSettings(const FZztEditorInspect& Inspect)
{
	// EditorEditStatSettings: the sidebar lists every parameter, then they
	// are edited one after another in place.
	if (!Inspect.bHasStat || Inspect.StatId < 0)
	{
		return;
	}
	Editor->CategoryMenu = -1;
	Editor->SidebarMenu.Reset();
	Editor->StatPrompt = ZztEditor::BuildStatPrompt(Editor->Menus, Inspect);
	StartActiveEditorStatPrompt();
}

void AZztGameMode::StartActiveEditorStatPrompt()
{
	if (!Editor->StatPrompt.IsSet())
	{
		return;
	}
	FZztStatPrompt& P = *Editor->StatPrompt;
	if (P.Active < P.Items.Num())
	{
		const FZztStatPromptItem Item = P.Items[P.Active];
		if (Item.Kind == EZztStatItemKind::Program)
		{
			CloseEditorStatPrompt(false);
			SendEditorProgram(Item.StatId);
			return;
		}
		if (Item.Kind == EZztStatItemKind::Board)
		{
			CloseEditorStatPrompt(false);
			Scrolls.OfferSelectList(Item.Label, ZztEditor::BoardEntries(Editor->Properties, true), [this](const FString& Entry)
			{
				const int32 Value = EntryBoardId(Entry);
				if (Value >= 0 && Editor.IsValid())
				{
					SendEditorStat(TEXT("p3"), Value);
				}
			});
			return;
		}
		return;
	}
	CloseEditorStatPrompt();
}

void AZztGameMode::AdvanceEditorStatPrompt()
{
	FZztStatPrompt& P = *Editor->StatPrompt;
	if (P.Items.IsValidIndex(P.Active))
	{
		SendEditorStatPromptValue(P.Items[P.Active]);
	}
	++P.Active;
	StartActiveEditorStatPrompt();
}

void AZztGameMode::CloseEditorStatPrompt(bool bReleaseLease)
{
	Editor->StatPrompt.Reset();
	if (bReleaseLease)
	{
		ReleaseEditorLease();
	}
}

void AZztGameMode::SendEditorStatPromptValue(const FZztStatPromptItem& Item)
{
	switch (Item.Kind)
	{
	case EZztStatItemKind::Slider:
	case EZztStatItemKind::Character:
		SendEditorStat(Item.Field, Item.Value);
		break;
	case EZztStatItemKind::Choice:
		SendEditorStat(Item.Field, Item.Values.IsValidIndex(Item.Selected) ? Item.Values[Item.Selected] : 0);
		break;
	default:
		break;
	}
}

void AZztGameMode::UpdateEditorStatPromptValue(int32 Next)
{
	FZztStatPromptItem& Item = Editor->StatPrompt->Items[Editor->StatPrompt->Active];
	switch (Item.Kind)
	{
	case EZztStatItemKind::Slider:
	{
		const int32 Value = FMath::Clamp(Next, 0, 8);
		if (Value != Item.Value)
		{
			Item.Value = Value;
			SendEditorStat(Item.Field, Value);
		}
		break;
	}
	case EZztStatItemKind::Character:
	{
		const int32 Value = (Next + 0x100) % 0x100;
		if (Value != Item.Value)
		{
			Item.Value = Value;
			SendEditorStat(TEXT("p1"), Value);
		}
		break;
	}
	case EZztStatItemKind::Choice:
	{
		const int32 Selected = FMath::Clamp(Next, 0, Item.Choices.Num() - 1);
		if (Selected != Item.Selected)
		{
			Item.Selected = Selected;
			SendEditorStat(Item.Field, Item.Values.IsValidIndex(Selected) ? Item.Values[Selected] : 0);
		}
		break;
	}
	default:
		break;
	}
}

bool AZztGameMode::EditorStatPromptKey(const FKey& Key)
{
	FZztStatPrompt& P = *Editor->StatPrompt;
	if (!P.Items.IsValidIndex(P.Active))
	{
		CloseEditorStatPrompt();
		return true;
	}
	const FZztStatPromptItem& Item = P.Items[P.Active];
	if (Key == EKeys::Escape)
	{
		CloseEditorStatPrompt();
	}
	else if (Key == EKeys::Enter)
	{
		AdvanceEditorStatPrompt();
	}
	else if (Key == EKeys::Tab)
	{
		if (Item.Kind == EZztStatItemKind::Character)
		{
			UpdateEditorStatPromptValue(Item.Value + 9);
		}
	}
	else if (Key == EKeys::Left || Key == EKeys::NumPadFour)
	{
		UpdateEditorStatPromptValue(Item.Kind == EZztStatItemKind::Choice ? Item.Selected - 1 : Item.Value - 1);
	}
	else if (Key == EKeys::Right || Key == EKeys::NumPadSix)
	{
		UpdateEditorStatPromptValue(Item.Kind == EZztStatItemKind::Choice ? Item.Selected + 1 : Item.Value + 1);
	}
	else if (Item.Kind == EZztStatItemKind::Slider)
	{
		const FKey Digits[9] = {EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four, EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight, EKeys::Nine};
		for (int32 D = 0; D < 9; ++D)
		{
			if (Key == Digits[D])
			{
				UpdateEditorStatPromptValue(D);
			}
		}
	}
	return true;
}

void AZztGameMode::OpenEditorBoardList()
{
	// EditorSelectBoard on B: titleScreenIsNone is false here, so board 0
	// is listed by name, an author's way back to the first board.
	TArray<FString> Entries = ZztEditor::BoardEntries(Editor->Properties, false);
	Entries.Add(TEXT("Add new board"));
	Scrolls.OfferSelectList(TEXT("Switch boards"), Entries, [this](const FString& Entry)
	{
		if (!Editor.IsValid())
		{
			return;
		}
		if (Entry == TEXT("Add new board"))
		{
			// The window closes after this pick; the prompt opens over it.
			OpenPopupEntry(TEXT("Room's Title:"), [this](const FString* Text)
			{
				if (Text && !Text->IsEmpty() && Editor.IsValid())
				{
					SendEditorBoard(TEXT("add"), *Text);
				}
			});
			return;
		}
		const int32 BoardId = EntryBoardId(Entry);
		if (BoardId >= 0)
		{
			SendEditorBoard(TEXT("switch"), FString(), BoardId);
		}
	});
}

void AZztGameMode::OpenEditorTransfer()
{
	// EditorTransferBoard: import a .BRD into this board, or export it.
	FZztSidebarMenu Menu;
	Menu.Title = TEXT("Transfer board:");
	FZztSidebarMenuItem Import;
	Import.Label = TEXT("Import board");
	Import.Shortcut = TEXT("I");
	Import.OnPick = [this]()
	{
		CloseEditorSidebarMenu(false);
		RequestEditorLease(TEXT("board"), -1, [this]()
		{
			Editor->bRetainLeaseOnClose = true;
			PickEditorFile(TEXT("BRD"), TEXT("Import board"), [this](const FString& Base64)
			{
				if (!Editor.IsValid())
				{
					return;
				}
				if (!Base64.IsEmpty())
				{
					SendEditorBoard(TEXT("import"), FString(), -1, Base64);
				}
				ReleaseEditorLease();
			});
		});
	};
	FZztSidebarMenuItem Export;
	Export.Label = TEXT("Export board");
	Export.Shortcut = TEXT("E");
	Export.OnPick = [this]() { SendEditorBoard(TEXT("export")); };
	Menu.Items.Add(MoveTemp(Import));
	Menu.Items.Add(MoveTemp(Export));
	OpenEditorSidebarMenu(MoveTemp(Menu));
}

void AZztGameMode::OpenEditorWorldMenu()
{
	// S: test play, publish, download, upload, invite.
	TArray<FString> Entries = {TEXT("Test play together"), TEXT("Save and publish"), TEXT("Download .ZZT"), TEXT("Upload .ZZT")};
	if (!Editor->bReadOnly)
	{
		Entries.Add(TEXT("Invite collaborator"));
	}
	Scrolls.OfferSelectList(TEXT("World:"), Entries, [this](const FString& Entry)
	{
		if (!Editor.IsValid())
		{
			return;
		}
		if (Entry == TEXT("Test play together"))
		{
			EditorSend(ZztEditor::TestPlayMessage());
		}
		else if (Entry == TEXT("Save and publish"))
		{
			OpenEntry(TEXT("Save world as:"), FString(), 8, Editor->Properties.WorldName, [this](const FString* Text)
			{
				if (Text && !Text->IsEmpty() && Editor.IsValid())
				{
					SendEditorWorld(TEXT("save"), *Text);
				}
			});
		}
		else if (Entry == TEXT("Download .ZZT"))
		{
			SendEditorWorld(TEXT("download"));
		}
		else if (Entry == TEXT("Upload .ZZT"))
		{
			PickEditorFile(TEXT("ZZT"), TEXT("Upload .ZZT"), [this](const FString& Base64)
			{
				if (!Base64.IsEmpty() && Editor.IsValid())
				{
					SendEditorWorld(TEXT("upload"), FString(), Base64);
				}
			});
		}
		else if (Entry == TEXT("Invite collaborator"))
		{
			OpenEntry(TEXT("Account id:"), FString(), 30, FString(), [this](const FString* Text)
			{
				if (Text && !Text->IsEmpty() && Editor.IsValid())
				{
					SendEditorWorld(TEXT("invite"), FString(), FString(), *Text);
				}
			});
		}
	});
}

FString AZztGameMode::EditorFilesDir() const
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ZZT"));
}

void AZztGameMode::PickEditorFile(const FString& Extension, const FString& Title, TFunction<void(const FString&)> OnBase64)
{
	const FString Dir = EditorFilesDir();
	IFileManager::Get().MakeDirectory(*Dir, true);
	TArray<FString> Found;
	IFileManager::Get().FindFiles(Found, *(Dir / TEXT("*.") + Extension), true, false);
	Found.Sort();
	if (Found.Num() == 0)
	{
		TArray<FString> Lines = {FString::Printf(TEXT("No .%s files yet. Put one in"), *Extension)};
		Lines.Append(PathLines(Dir));
		ShowEditorWindow(Title, Lines);
		OnBase64(FString());
		return;
	}
	Scrolls.OfferSelectList(Title, Found, [Dir, OnBase64](const FString& File)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *(Dir / File)))
		{
			OnBase64(FString());
			return;
		}
		OnBase64(FBase64::Encode(Bytes));
	}, PathLines(TEXT("From ") + Dir));
}

void AZztGameMode::SaveEditorFile(const FString& Name, const FString& Extension, const FString& Base64)
{
	TArray<uint8> Bytes;
	if (!FBase64::Decode(Base64, Bytes))
	{
		ShowEditorWindow(TEXT("Cannot save"), {TEXT("The server sent a file this client could not read.")});
		return;
	}
	const FString Dir = EditorFilesDir();
	IFileManager::Get().MakeDirectory(*Dir, true);
	FString Safe = Name.IsEmpty() ? FString(TEXT("WORLD")) : Name;
	for (TCHAR& Ch : Safe)
	{
		if (!FChar::IsAlnum(Ch) && Ch != TEXT('-') && Ch != TEXT('_'))
		{
			Ch = TEXT('_');
		}
	}
	const FString Path = Dir / (Safe + TEXT(".") + Extension);
	if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
	{
		TArray<FString> Lines = {TEXT("Could not write")};
		Lines.Append(PathLines(Path));
		ShowEditorWindow(TEXT("Cannot save"), Lines);
		return;
	}
	TArray<FString> Lines = {FString::Printf(TEXT("Wrote %s.%s to"), *Safe, *Extension)};
	Lines.Append(PathLines(Dir));
	ShowEditorWindow(TEXT("Saved"), Lines);
}

void AZztGameMode::DrawEditor(FZztTextScreen& Screen) const
{
	if (!Editor.IsValid())
	{
		return;
	}
	const FZztEditorState& E = *Editor;
	ZztEditor::DrawBoard(Screen, E.Board, E.Blink, E.CursorX, E.CursorY, E.Presence, E.MemberId, E.Properties.BoardId);
	ZztEditor::FSidebarOverlays Overlays;
	Overlays.CategoryMenu = E.Menus.IsValidIndex(E.CategoryMenu) ? &E.Menus[E.CategoryMenu] : nullptr;
	Overlays.ActionMenu = E.SidebarMenu.IsSet() ? &E.SidebarMenu.GetValue() : nullptr;
	Overlays.StatPrompt = E.StatPrompt.IsSet() ? &E.StatPrompt.GetValue() : nullptr;
	Overlays.Properties = &E.Properties;
	Overlays.bPresence = E.bPresencePanel;
	Overlays.Presence = &E.Presence;
	Overlays.SelfId = E.MemberId;
	Overlays.BoardId = E.Properties.BoardId;
	ZztEditor::DrawSidebar(Screen, E.Inspect, E.Brush, E.bDrawing, E.bTextMode, Overlays);
	if (!EditorNotice.IsEmpty() || !bEditorConnected)
	{
		// drawConnectionNotice: the reason on the sidebar's bottom row.
		const FString Notice = EditorNotice.IsEmpty() ? FString(TEXT("Connecting...")) : EditorNotice;
		FString Text = (TEXT(" ") + Notice).Left(20);
		Text += FString::ChrN(20 - Text.Len(), TEXT(' '));
		Screen.Write(60, 24, 0x1E, Text);
	}
	if (E.ProgramEditor.IsSet())
	{
		E.ProgramEditor->Draw(Screen);
	}
}
