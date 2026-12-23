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

	// Sends the held keys. Only a change is sent: the server keeps applying
	// the last input every tick until it hears otherwise.
	void SendKeymask(uint16 Keymask);

	bool IsConnected() const;
	int64 GetPlayerId() const { return PlayerId; }

	FZztOnFrame OnFrame;
	FZztOnStatus OnStatus;

	virtual void BeginDestroy() override;

private:
	void HandleMessage(const FString& Message);

	TSharedPtr<IWebSocket> Socket;
	FString PendingName;
	int64 PlayerId = 0;
	uint64 Seq = 0;
	uint16 LastKeymask = 0;
};
