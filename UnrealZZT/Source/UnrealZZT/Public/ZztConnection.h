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
DECLARE_MULTICAST_DELEGATE_OneParam(FZztOnEditorMessage, const FString&);
DECLARE_MULTICAST_DELEGATE_TwoParams(FZztOnRefused, const FString&, const TArray<FString>&);

UCLASS(Config = Game)
class UNREALZZT_API UZztConnection : public UObject
{
	GENERATED_BODY()

public:
	// From Config/DefaultGame.ini; -ZztServer=<url> on the command line wins.
	UPROPERTY(Config)
	FString DefaultServerUrl;

	// The picked player colour, read again at every join so a pick made on
	// the title reaches the next room.
	FString PlayerColor;

	// Joins World's room (the URL's ?world=), or the URL's own world if empty.
	void Connect(const FString& PlayerName, const FString& World = FString());
	void Close();

	// Opens the editor's kind of socket (main.ts connectEditor): the first
	// message is editorEnter instead of join, and every message the session
	// sends goes to OnEditorMessage as it came. Token, when not empty,
	// re-enters a membership this client already held.
	void ConnectEditor(const FString& World, const FString& Token);
	bool IsEditorSocket() const { return bEditorSocket; }

	// The server address: -ZztServer=<url> or DefaultServerUrl, always ws://.
	FString ServerUrl() const;
	// The same server over HTTP (http://host:port), for /api/ requests.
	FString HttpBase() const;
	// The world named by the server address's ?world=, or TOWN.
	FString UrlWorld() const;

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
	void SendDebugCommand(const FString& Text);
	// Returns false when there is no room to send it to.
	bool SendHighScoreName(const FString& Name);

	// Joins the same world again with a fresh player.
	void Rejoin();
	// Forgets the player, as a socket that has closed for good does, and stops
	// trying to get back in.
	void Reset();
	// Leaving on purpose ends the run: the next join is a new player.
	void ForgetRun();

	// Why there is no connection while one is being tried for again ("" when
	// nothing is wrong), for the sidebar's bottom row.
	const FString& GetNotice() const { return Notice; }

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
	// The server would not let this player in, with its reason as a scroll.
	FZztOnRefused OnRefused;
	FZztOnEditorMessage OnEditorMessage;
	// The editor socket closed or never opened; the session outlives it.
	FSimpleMulticastDelegate OnEditorClosed;

	virtual void BeginDestroy() override;

private:
	void HandleMessage(const FString& Message);
	// The play socket dropped or never opened: say so and try again after
	// resume.ts's backoff, with the token that takes the run up again.
	void Lost(const FString& Reason);
	FString Notice;
	int32 ReconnectAttempt = 0;
	// Goes up whenever a socket is closed or replaced, so a retry that was
	// waiting for an earlier one does nothing.
	int32 SocketGeneration = 0;
	// This socket has had its first snapshot.
	bool bJoined = false;
	// Resume tokens by world, for as long as the game runs.
	TMap<FString, FString> ResumeTokens;

	TSharedPtr<IWebSocket> Socket;
	// The engine ticks its sockets by walking a list of them, and runs their
	// callbacks during that walk; a socket made or freed inside a callback
	// changes the list under it and the new socket is never serviced. So a
	// connect asked for from a callback runs on the next tick, and a closed
	// socket is kept until then.
	int32 DispatchDepth = 0;
	TArray<TSharedPtr<IWebSocket>> Retired;
	void RetireLater();
	FString PendingName;
	FString PendingWorld;
	FString PendingToken;
	bool bEditorSocket = false;
	bool bVersionChecked = false; // this connection's server version has been compared
	int64 PlayerId = 0;
	int32 MyStatId = -1;
	int32 MyX = 0;
	int32 MyY = 0;
	uint64 Seq = 0;
	uint16 LastKeymask = 0;
};
