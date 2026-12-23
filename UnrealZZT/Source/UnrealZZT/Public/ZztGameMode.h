// Starts a session: sets the picture up as zztmmo's 3D view draws it (unlit,
// exact colors), places the board, connects to the server, and routes each
// frame to the board and the scroll queue.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZztProtocol.h"
#include "ZztScroll.h"
#include "ZztGameMode.generated.h"

class AZztView3D;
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
	UZztConnection* GetConnection() const { return Connection; }

	// The scroll on screen, if any, and the keys that answer it. Each close
	// sends that scroll's reply.
	const FZztScrollQueue& GetScrolls() const { return Scrolls; }
	bool IsScrollOpen() const { return Scrolls.IsOpen(); }
	void ScrollMove(int32 Delta) { Scrolls.MoveCursor(Delta); }
	void ScrollChoose();
	void ScrollCancel();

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
	bool bHaveHud = false;
	int32 LastBoardId = -1;
};
