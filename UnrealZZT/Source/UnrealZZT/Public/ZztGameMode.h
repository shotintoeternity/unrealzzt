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
	QuitYesNo, // GamePromptEndPlay: "End this game? "
	SaveName,  // SidebarPromptString("Save game:", ".SAV", 8, alphanumeric)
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
	// A key typed while a prompt is open; returns whether the prompt took it.
	bool PromptKey(const FKey& Key);
	// Whether a prompt took a key this frame, so the key's own binding (which
	// may run after) does not act on it as well.
	bool KeyTakenThisFrame() const { return TakenFrame == GFrameCounter; }

	// This player's pause (per player, as in zztmmo).
	bool IsPaused() const { return bPaused; }

private:
	void SetUpPicture();
	void HandleFrame(const FZztFrame& Frame);
	void HandleStatus(const FString& Status);

	UPROPERTY()
	TObjectPtr<AZztView3D> View;

	void SendReply(const FZztScrollReply& Reply);

	UPROPERTY()
	TObjectPtr<UZztConnection> Connection;

	FZztScrollQueue Scrolls;
	FZztHud LastHud;
	TArray<FZztPlayer> Roster;
	bool bHaveHud = false;
	EZztPrompt Prompt = EZztPrompt::None;
	FString PromptBuffer;
	bool bPaused = false;
	uint64 TakenFrame = 0;

	bool IsMine(const FZztProtocolEvent& Event) const;
	void HandleEvent(const FZztProtocolEvent& Event);
	int32 LastBoardId = -1;
};
