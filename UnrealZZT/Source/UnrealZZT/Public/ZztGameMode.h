// Starts a session: lights the level if it has no lights, places the board,
// connects to the server, and routes each frame to the board and the pawn.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ZztProtocol.h"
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

private:
	void EnsureLighting();
	void HandleFrame(const FZztFrame& Frame);
	void HandleStatus(const FString& Status);

	UPROPERTY()
	TObjectPtr<AZztBoard> Board;

	UPROPERTY()
	TObjectPtr<UZztConnection> Connection;
};
