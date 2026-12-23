// Starts a session: lights the level if it has no lights, places the board,
// connects to the server, and routes each frame to the board and the pawn.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZztProtocol.h"
#include "ZztScroll.h"
#include "ZztGameMode.generated.h"

class AZztBoard;
class UZztConnection;

UCLASS()
class UNREALZZT_API AZztGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AZztGameMode();

	virtual void StartPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	AZztBoard* GetBoard() const { return Board; }
	UZztConnection* GetConnection() const { return Connection; }

	// The scroll on screen, if any, and the keys that answer it. Each close
	// sends that scroll's reply.
	const FZztScrollQueue& GetScrolls() const { return Scrolls; }
	bool IsScrollOpen() const { return Scrolls.IsOpen(); }
	void ScrollMove(int32 Delta) { Scrolls.MoveCursor(Delta); }
	void ScrollChoose();
	void ScrollCancel();

private:
	void EnsureLighting();
	void HandleFrame(const FZztFrame& Frame);
	void HandleStatus(const FString& Status);

	UPROPERTY()
	TObjectPtr<AZztBoard> Board;

	void SendReply(const FZztScrollReply& Reply);

	UPROPERTY()
	TObjectPtr<UZztConnection> Connection;

	FZztScrollQueue Scrolls;
	int32 LastBoardId = -1;
};
