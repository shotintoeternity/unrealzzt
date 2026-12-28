// Starts a session: sets the picture up as zztmmo's 3D view draws it (unlit,
// exact colors), places the board, connects to the server, and routes each
// frame to the board and the scroll queue.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZztProtocol.h"
#include "ZztScroll.h"
#include "InputCoreTypes.h"
#include "ZztGameMode.generated.h"

class AZztView3D;

// A sidebar prompt waiting on the player (modal.ts yesno and entry).
enum class EZztPrompt : uint8
{
	None,
	YesNo,       // SidebarPromptYesNo: "End this game? ", "Block bob? "
	SaveName,    // SidebarPromptString("Save game:", ".SAV", 8, alphanumeric)
	Chat,        // the Global Chat window (zztmmo's C)
	PopupEntry,  // PopupPromptString: a question over a red box ("PM bob:")
	WorldSearch, // the title's "Choose a World" window, with its search row
	ColorPicker, // the title's "Your Player Color" window
	Dream,       // the title's "Dream a world" premise
	Entry,       // SidebarPromptString with a label, a width and a suffix
};
class UZztConnection;

UCLASS()
class UNREALZZT_API AZztGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AZztGameMode();

	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	AZztView3D* GetView() const { return View; }

	// The title screen (title.ts), shown until P joins the chosen world and
	// again whenever the room lets this player go.
	bool IsOnTitle() const { return bOnTitle; }
	class UZztTitle* GetTitle() const { return Title; }
	// GameTitleLoop's menu keys. Returns whether the key was the title's.
	bool TitleKey(const FKey& Key);
	void ShowTitle(const FString& World);
	void PlayWorld();
	void LeaveToTitle();
	// Shows one of the first-time hints, if it has not been seen.
	void TryShowHint(const FString& Key);
	void ShowWorlds();
	const struct FZztWorldSearch& GetWorldSearch() const { return *WorldSearch; }
	void WorldSearchChar(TCHAR Ch);
	const struct FZztColorPicker& GetColorPicker() const { return *ColorPicker; }
	void ColorPickerChar(TCHAR Ch);
	void DreamChar(TCHAR Ch);
	// The stored player colour, "#rrggbb" or empty.
	const FString& GetPlayerColor() const { return PlayerColor; }
	// Once a frame, from the HUD: the title's stream and the timers.
	void FrameTick();

	// The photoreal DOS look (M): the board lit by a sun and sky, with
	// shadows, bloom and filmic tone, instead of zztmmo's flat EGA faces.
	// Remembered between runs.
	// M: the flat DOS look, the diorama (lit glyphs), then true photoreal
	// (real surfaces and things), and round again.
	void CycleLook();
	// The isometric camera stands far off, past where shadows usually stop.
	void SetFarCamera(bool bFar);
	bool IsPhotoreal() const { return bPhotoreal; }
	bool IsReal() const { return bReal; }

	// The player's latest sidebar numbers, once a frame has carried them.
	const FZztHud* GetHud() const { return bHaveHud ? &LastHud : nullptr; }

	// The room's players, from the latest frame that listed them.
	const TArray<FZztPlayer>& GetRoster() const { return Roster; }
	UZztConnection* GetConnection() const { return Connection; }

	// The scroll on screen, if any, and the keys that answer it. Each close
	// sends that scroll's reply.
	const FZztScrollQueue& GetScrolls() const { return Scrolls; }
	bool IsScrollOpen() const { return Scrolls.IsOpen(); }
	void ScrollMove(int32 Delta) { Scrolls.MoveCursor(Delta); }
	void ScrollChoose();
	void ScrollCancel();

	EZztPrompt GetPrompt() const { return Prompt; }
	bool IsPromptOpen() const { return Prompt != EZztPrompt::None; }
	const FString& GetPromptBuffer() const { return PromptBuffer; }
	// The question a yes/no or popup prompt asks.
	const FString& GetPromptMessage() const { return PromptMessage; }
	const FString& GetEntryLabel() const { return EntryLabel; }
	void OpenYesNo(const FString& Message, TFunction<void(bool)> OnAnswer);
	// OnSubmit gets the text, or null when the player pressed Escape.
	void OpenPopupEntry(const FString& Question, TFunction<void(const FString*)> OnSubmit);
	// A character typed into a popup entry (any printable, PopupPromptString).
	void PopupChar(TCHAR Ch);

	// SidebarPromptString (main.ts openEntry): Label over a Width-wide field
	// that starts holding Initial; OnSubmit gets the text, or null on Escape.
	void OpenEntry(const FString& Label, const FString& Suffix, int32 Width, const FString& Initial, TFunction<void(const FString*)> OnSubmit);
	void EntryChar(TCHAR Ch);
	const FString& GetEntrySuffix() const { return EntrySuffix; }
	int32 GetEntryWidth() const { return EntryWidth; }

	// The board editor (E): its own socket to the world's editor session.
	bool IsEditing() const { return bEditing; }
	void StartEditor();
	// A key while the editor is up and no window or prompt is open. Returns
	// whether the editor took it; a character comes again in EditorChar.
	bool EditorKey(const FKey& Key, bool bRepeat, bool bShift, bool bCtrl);
	bool EditorChar(TCHAR Ch);
	// The mouse on board cell X, Y (0-based): a press plots, a drag draws.
	void EditorPointer(int32 X, int32 Y, bool bDrag);
	void EditorPointerUp();
	// A fingerprint of what is open (prompt, window, editor menus), so the
	// viewport can tell which key opened what.
	uint32 WindowState() const;
	// Whether the editor's own windows (the program editor) are up.
	bool IsEditorWindowOpen() const;
	void DrawEditor(class FZztTextScreen& Screen) const;

	// L: the Players window (main.ts openBlockWindow).
	void OpenPlayers();
	// A key typed while a prompt is open; returns whether the prompt took it.
	bool PromptKey(const FKey& Key);
	// Whether a prompt took a key this frame, so the key's own binding (which
	// may run after) does not act on it as well.
	bool KeyTakenThisFrame() const { return TakenFrame == GFrameCounter; }

	// transition.ts: what a board cell of the text screen shows during a
	// board change. Returns false when no transition is running or the cell
	// already shows the new board; otherwise OutCh and OutColor are the old
	// board's cell or the purple fill.
	bool TransitionCell(int32 X, int32 Y, uint8& OutCh, uint8& OutColor) const;

	// This player's pause (per player, as in zztmmo).
	bool IsPaused() const { return bPaused; }

	// Global chat (main.ts): the last 50 lines as "<from> text", the newest
	// shown on the bottom row for five seconds, and the C window's input.
	void OpenChat();
	void ChatChar(TCHAR Ch);
	const TArray<FString>& GetChatHistory() const { return ChatHistory; }
	// The line to show on the bottom row, or empty: a first-time hint for six
	// seconds, else the newest chat line for five.
	FString GetChatLine() const;
	// The server's announcement while it is to be shown, on every screen.
	FString GetAnnouncement() const;

private:
	void SetUpPicture();

	// The editor (ZztGameModeEditor.cpp).
	bool bEditing = false;
	bool bLeavingEditor = false;
	TSharedPtr<struct FZztEditorState> Editor;
	// Membership tokens by world, kept for this run (zztmmo keeps them in
	// sessionStorage).
	TMap<FString, FString> EditorTokens;
	FString EditorWorld;
	int32 EditorReconnectAttempt = 0;
	double EditorReconnectAt = 0.0;
	bool bEditorConnected = false;
	void EditorMouse();
	void ReleaseEditorMouse();
	FString EditorNotice;
	void EditorTick(double Now);
	void HandleEditorMessage(const FString& Json);
	void HandleEditorClosed();
	void ConnectEditor();
	void LeaveEditor();
	void CloseEditor();
	void EditorSend(const FString& Json);
	void SendEditorInspect();
	void SendEditorEdit(const FString& Op, int32 Char = 0);
	void SendEditorStat(const FString& Field, int32 Value);
	void SendEditorProgram(int32 StatId);
	void SendEditorProperty(const FString& Field, const FString* Text, const int32* Value, const bool* Bool, const int32* Exit);
	void SendEditorBoard(const FString& Op, const FString& Name = FString(), int32 BoardId = -1, const FString& Data = FString());
	void SendEditorWorld(const FString& Op, const FString& Name = FString(), const FString& Data = FString(), const FString& AccountId = FString());
	void RequestEditorLease(const FString& Kind, int32 StatId, TFunction<void()> OnGranted);
	void ReleaseEditorLease();
	void ShowEditorReadOnly();
	void ShowEditorWindow(const FString& Title, const TArray<FString>& Lines);
	bool EditorTextKey(const FKey& Key);
	bool EditorTextChar(TCHAR Ch);
	void SetEditorBoardCell(const FZztCell& Cell);
	void MoveEditorCursor(int32 X, int32 Y);
	void OpenEditorCategoryMenu(const FString& Key);
	void SelectEditorMenuItem(const struct FZztEditorElementItem& Item);
	void OpenEditorSidebarMenu(struct FZztSidebarMenu&& Menu);
	void CloseEditorSidebarMenu(bool bReleaseLease = true);
	void PickEditorSidebarItem(int32 Index);
	void OpenEditorBoardInfo();
	void OpenEditorNumber(const FString& Label, int32 Current, int32 Maximum, const FString& Field);
	void OpenEditorExitPicker(int32 Exit);
	void OpenEditorStatSettings(const struct FZztEditorInspect& Inspect);
	void StartActiveEditorStatPrompt();
	void AdvanceEditorStatPrompt();
	void CloseEditorStatPrompt(bool bReleaseLease = true);
	void UpdateEditorStatPromptValue(int32 Next);
	void SendEditorStatPromptValue(const struct FZztStatPromptItem& Item);
	bool EditorStatPromptKey(const FKey& Key);
	void OpenEditorBoardList();
	void OpenEditorTransfer();
	void OpenEditorWorldMenu();
	// .BRD and .ZZT files travel through one folder this client reads and
	// writes, in place of the browser's file picker and downloads.
	FString EditorFilesDir() const;
	void PickEditorFile(const FString& Extension, const FString& Title, TFunction<void(const FString&)> OnBase64);
	void SaveEditorFile(const FString& Name, const FString& Extension, const FString& Base64);
	void HandleFrame(const FZztFrame& Frame);
	void HandleStatus(const FString& Status);

	UPROPERTY()
	TObjectPtr<AZztView3D> View;

	void SendReply(const FZztScrollReply& Reply);

	UPROPERTY()
	TObjectPtr<UZztConnection> Connection;

	UPROPERTY()
	TObjectPtr<class UZztTitle> Title;

	UPROPERTY()
	TObjectPtr<class APostProcessVolume> Picture;
	UPROPERTY()
	TObjectPtr<class ADirectionalLight> Sun;
	UPROPERTY()
	TObjectPtr<class ASkyLight> Sky;
	UPROPERTY()
	TObjectPtr<class ASkyAtmosphere> Atmosphere;
	UPROPERTY()
	TObjectPtr<class AExponentialHeightFog> HeightFog;

	UPROPERTY()
	TObjectPtr<class AVolumetricCloud> Clouds;
	// The light the player carries in a dark room: a glimmer without a
	// torch, the torch's warm circle while one burns.
	UPROPERTY()
	TObjectPtr<class APointLight> Lantern;
	void UpdateDarkness();
	// Lit by the sun and sky: the diorama and true photoreal looks.
	bool bPhotoreal = false;
	// True photoreal: real surfaces and things instead of glyphs.
	bool bReal = false;
	// The renderer's own shadow bias, once it has been read.
	float NearShadowBias = -1.f;
	void ApplyPhotoreal(bool bOn);
	void ApplyLook(int32 Look);
	bool bOnTitle = false;
	TSharedPtr<struct FZztWorldSearch> WorldSearch;
	TSharedPtr<struct FZztColorPicker> ColorPicker;
	// The C that opened the picker also arrives as a typed character.
	double ColorOpenedAt = -1.0;
	double DreamOpenedAt = -1.0;
	// The generation job being polled, every half second while it runs.
	FString DreamJob;
	double NextDreamPoll = 0.0;
	bool bDreamPollInFlight = false;
	void StartDream(const FString& Premise);
	void RetryDream(const FString& JobId);
	void PollDream();
	void DreamFailed(const FString& Message, const FString& JobId, bool bRetryable, const FString& FailedBoard);
	// Kept in GameUserSettings.ini, this machine's equivalent of the
	// browser's localStorage for a guest.
	FString PlayerColor;
	void SavePlayerColor(const FString& Color);
	// Runs once the last open window closes: the high-score chain opens its
	// next step, or a finished game returns to the title.
	TFunction<void()> AfterWindows;
	void RunAfterWindows();
	void OpenHighScoreName();
	double HighScoreGiveUpAt = 0.0;
	void OpenFetchedWindow(const FString& Path, const FString& FallbackTitle);
	// GameWorldLoad(".SAV"): the Saved Games window, then the restore.
	void ShowSavedGames();
	void RestoreSavedGame(const FString& Name);

	UPROPERTY()
	TObjectPtr<class UZztSoundWave> SpeakerWave;

	UPROPERTY()
	TObjectPtr<class UAudioComponent> SpeakerAudio;

	TSharedPtr<class FZztSpeaker, ESPMode::ThreadSafe> Speaker;

	FZztScrollQueue Scrolls;
	FZztHud LastHud;
	TArray<FZztPlayer> Roster;
	bool bHaveHud = false;
	EZztPrompt Prompt = EZztPrompt::None;
	FString PromptBuffer;
	bool bPaused = false;
	uint64 TakenFrame = 0;
	TArray<FString> ChatHistory;
	struct FChatEntry
	{
		FString From;
		int64 PlayerId = 0;
	};
	TArray<FChatEntry> ChatEntries;
	TSet<int64> BlockedIds;
	// first_time_hints.ts: shown once each; a guest's record lives for the
	// session only (zztmmo keeps it in sessionStorage).
	TSet<FString> SeenHints;
	FString HintLine;
	double HintLineUntil = 0.0;
	FString PromptMessage;
	// The outgoing board's cells, the shuffled fill/reveal order (each cell's
	// position in it), and when the transition started; Start < 0 for none.
	TArray<FZztCell> TransitionOld;
	TArray<int32> TransitionPos;
	double TransitionStart = -1.0;
	TFunction<void(bool)> YesNoAnswer;
	TFunction<void(const FString*)> EntrySubmit;
	FString EntryLabel;
	FString EntrySuffix;
	int32 EntryWidth = 8;
	void AddChatLine(const FString& Line, const FString& From, int64 PlayerId);
	FString Announcement;
	double AnnouncementUntil = 0.0;
	FString ChatLine;
	double ChatLineUntil = 0.0;
	// The C that opened the window also arrives as a typed character.
	double ChatOpenedAt = -1.0;

	bool IsMine(const FZztProtocolEvent& Event) const;
	void HandleEvent(const FZztProtocolEvent& Event);
	int32 LastBoardId = -1;
};
