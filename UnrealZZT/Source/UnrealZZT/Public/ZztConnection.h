// The WebSocket to the ZZTMMO server: joins, turns messages into frames, and
// sends the keymask when it changes.
#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "ZztProtocol.h"
#include "ZztConnection.generated.h"

class IWebSocket;

DECLARE_MULTICAST_DELEGATE_OneParam(FZztOnFrame, const FZztFrame&);
DECLARE_MULTICAST_DELEGATE_OneParam(FZztOnStatus, const FString&);

UCLASS(Config = Game)
class UNREALZZT_API UZztConnection : public UObject
{
	GENERATED_BODY()

public:
	// From Config/DefaultGame.ini; -ZztServer=<url> on the command line wins.
	UPROPERTY(Config)
	FString DefaultServerUrl;

	void Connect(const FString& PlayerName);
	void Close();

	// Sends the held keys. The server consumes each tick's input
	// (websocket_server.go takes inst.Inputs and starts a fresh map), so a
	// held key is re-sent on the sampler (bResend) and a change at once; a
	// zero is sent once, when the last key is let go.
	void SendKeymask(uint16 Keymask, bool bResend = false);

	// Sends a command key with no movement held, whatever was sent last. The
	// caller sends the keymask again after a tick, or the server goes on
	// reading the key every tick.
	void SendCommandKey(uint8 Key);

	// Answers one scroll; see FZztScrollQueue.
	void SendScrollReply(int32 StatId, const FString& Label);
	void SendQuitReply(bool bQuit);
	void SendChat(const FString& Text);
	// Raw JSON from ZztProtocol, for the requests that carry no game input.
	void SendRaw(const FString& Json);
	void SendSaveFilename(const FString& Name);

	// After the room has dropped this player (a "quit" event): join again.
	void Rejoin();

	bool IsConnected() const;
	int64 GetPlayerId() const { return PlayerId; }

	// This player's stat index on its board, which a scroll event's
	// playerStatId is compared with. It changes whenever stats renumber, so
	// it is re-read from every frame's player list.
	int32 GetMyStatId() const { return MyStatId; }

	// This player's square, 1-based as the protocol sends it; 0 until known.
	int32 GetMyX() const { return MyX; }
	int32 GetMyY() const { return MyY; }

	FZztOnFrame OnFrame;
	FZztOnStatus OnStatus;

	virtual void BeginDestroy() override;

private:
	void HandleMessage(const FString& Message);

	TSharedPtr<IWebSocket> Socket;
	FString PendingName;
	int64 PlayerId = 0;
	int32 MyStatId = -1;
	int32 MyX = 0;
	int32 MyY = 0;
	uint64 Seq = 0;
	uint16 LastKeymask = 0;
};
