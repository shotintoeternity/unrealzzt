// What the ZZTMMO server sends and accepts, as PROTOCOL.md describes it.
#pragma once

#include "CoreMinimal.h"

namespace Zzt
{
	// The protocol version this client was written for (zztmmo protocol.go
	// ProtocolVersion).
	constexpr int32 ProtocolVersion = 1;

	// The board area of the text screen.
	constexpr int32 BoardWidth = 60;
	constexpr int32 BoardHeight = 25;

	// Seconds per simulation tick (zztmmo ServerTickDuration, 110 ms).
	constexpr float TickSeconds = 0.11f;

	// Element ids, as zztmmo engine/gamevars.go numbers them.
	enum EElement : uint8
	{
		Empty = 0,
		BoardEdge = 1,
		MessageTimer = 2,
		Monitor = 3,
		Player = 4,
		Ammo = 5,
		Torch = 6,
		Gem = 7,
		Key = 8,
		Door = 9,
		Scroll = 10,
		Passage = 11,
		Duplicator = 12,
		Bomb = 13,
		Energizer = 14,
		Star = 15,
		ConveyorCW = 16,
		ConveyorCCW = 17,
		Bullet = 18,
		Water = 19,
		Forest = 20,
		Solid = 21,
		Normal = 22,
		Breakable = 23,
		Boulder = 24,
		SliderNS = 25,
		SliderEW = 26,
		Fake = 27,
		Invisible = 28,
		BlinkWall = 29,
		Transporter = 30,
		Line = 31,
		Ricochet = 32,
		BlinkRayEW = 33,
		Bear = 34,
		Ruffian = 35,
		Object = 36,
		Slime = 37,
		Shark = 38,
		SpinningGun = 39,
		Pusher = 40,
		Lion = 41,
		Tiger = 42,
		BlinkRayNS = 43,
		CentipedeHead = 44,
		CentipedeSegment = 45,
		TextBlue = 47,
		TextWhite = 53,
	};

	// Input keymask bits (zztmmo protocol.go InputMask*).
	enum EKeymask : uint16
	{
		MaskUp = 1 << 0,
		MaskDown = 1 << 1,
		MaskLeft = 1 << 2,
		MaskRight = 1 << 3,
		MaskShift = 1 << 4,
		MaskShoot = 1 << 5,
	};
}

// One text-screen cell. X and Y are screen coordinates, 0-based.
struct FZztCell
{
	int32 X = 0;
	int32 Y = 0;
	uint8 Ch = 0;
	uint8 Color = 0;
	uint8 Element = 0; // 0 where the board hides what is there
};

// One visible stat. X and Y are board coordinates, 1-based.
struct FZztStatView
{
	uint32 Id = 0;
	uint8 Element = 0;
	int32 X = 0;
	int32 Y = 0;
};

// One thing that happened on the board this tick. Board coordinates.
struct FZztWorldEvent
{
	FString Type;
	uint32 Id = 0;
	uint8 Element = 0;
	int32 FromX = 0;
	int32 FromY = 0;
	int32 X = 0;
	int32 Y = 0;
};

// The sidebar's numbers (HUDSnapshot): the player's own state, which the
// client draws in the sidebar itself because the server's sidebar belongs to
// nobody in a shared room.
struct FZztHud
{
	int32 Health = 0;
	int32 Ammo = 0;
	int32 Gems = 0;
	int32 Torches = 0;
	int32 TorchTicks = 0;
	int32 EnergizerTicks = 0;
	int32 Score = 0;
	bool Keys[7] = {};
	int32 BoardTimeSec = 0;
	int32 TimeLimitSec = 0;
	bool bSoundEnabled = true;
};

// A UI event (ProtocolEvent): scroll, sound, walkClick, transfer and others.
// Only the fields this client reads are kept.
struct FZztProtocolEvent
{
	FString Type;
	int32 StatId = 0;
	int32 PlayerStatId = -1; // a scroll's reader; -1 is the whole board
	FString Title;
	TArray<FString> Lines;
	FString Filename; // help events name their file
	FString Error;    // saveResult: empty when the save worked
	bool bPaused = false; // pause events
	// sound: ZZT's note stream as (note, duration) bytes, and its priority;
	// walkClick: the footstep's frequency.
	TArray<uint8> Notes;
	int32 Priority = 0;
	float FreqHz = 0.f;
};

struct FZztPlayer
{
	int64 Id = 0;
	int32 StatId = -1;
	uint32 StatIdentity = 0;
	int32 X = 0;
	int32 Y = 0;
	int32 Health = 0;
	FString Name;
	FString Color;
	FString Handle;
	bool bHasProfile = false;
};

// The board state one message carries. A snapshot (or board change) is the
// whole state; a diff is what changed since the last message.
struct FZztFrame
{
	// False for a lone "event" message, which carries Events and nothing of
	// the board.
	bool bBoardState = true;
	bool bSnapshot = false;
	// A "boardChange" message: the player went to another board, which the
	// text screen covers with ZZT's purple fill-and-reveal.
	bool bBoardChange = false;
	// The board's own darkness, which a snapshot carries for a client that
	// asked for the semantic fields. Diffs leave it as it was.
	bool bDark = false;
	// The server's protocol version, on a snapshot. 0 from a server too old
	// to say.
	int32 Protocol = 0;
	int32 BoardId = 0;
	int32 Tick = 0;

	bool bHasYou = false;
	FZztPlayer You;
	TArray<FZztPlayer> Players;

	TArray<FZztCell> Cells;

	// With bStatsFull, Stats is the whole list and replaces the old one;
	// otherwise Stats are upserts by Id and StatsGone the ids to drop.
	TArray<FZztStatView> Stats;
	TArray<uint32> StatsGone;
	bool bStatsFull = false;

	TArray<FZztWorldEvent> World;
	TArray<FZztProtocolEvent> Events;

	bool bHasHud = false;
	FZztHud Hud;

	// A "chat" message: one line of the room's global chat. A private message
	// arrives the same way with bChatPrivate (and bChatOutgoing for the copy
	// of one this player sent, addressed to ChatTo).
	bool bHasChat = false;
	FString ChatFrom;
	FString ChatText;
	int64 ChatPlayerId = 0;
	bool bChatPrivate = false;
	bool bChatOutgoing = false;
	FString ChatTo;

	// A line for every player that must not be missed: the warning before a
	// restart ("announce"), or a moderator's action on this player
	// ("moderationNotice"). bSessionEnded says this player is out.
	bool bHasAnnounce = false;
	FString AnnounceText;
	int32 AnnounceSeconds = 0;
	bool bSessionEnded = false;

	// On an arrival snapshot: the world joined, and the token that takes this
	// run up again after a dropped connection.
	FString WorldName;
	FString ResumeToken;

	// A one-line answer from the server to a request (blockResult,
	// privateMessageResult): shown in a window when Show is set.
	FString ResultType;
	FString ResultText;
	bool bResultShow = false;
	int64 ResultPlayerId = 0;
	bool bResultFlag = false; // blockResult: blocked
};

namespace ZztProtocol
{
	// Parses one server message. OutType is its "type". Returns true when the
	// message is one this client reads: board state (snapshot, boardChange,
	// diff), or a lone UI event ("event", with bBoardState false).
	bool ParseFrame(const FString& Json, FZztFrame& Out, FString& OutType);

	// What to tell the player about the server's protocol version, or empty
	// when it is the one this client was written for.
	FString VersionWarning(int32 ServerVersion);

	// The first message on the socket. Asks for the semantic fields.
	// Color is "#rrggbb" or empty for the vanilla player (omitted, as
	// resume.ts buildJoinMessage omits it). ResumeToken takes up a dropped run
	// and is omitted when empty; the server treats one it does not know as a
	// fresh join.
	FString JoinMessage(const FString& Name, const FString& Color = FString(), const FString& ResumeToken = FString());

	// resume.ts reconnectDelay, in seconds: half a second, doubling to eight.
	// Attempt counts from 0.
	float ReconnectDelay(int32 Attempt);

	// join_refusal.ts joinRefusalFrom: a refused join is answered with one
	// scroll that belongs to nobody, before any snapshot. After a snapshot the
	// same scroll is an object talking to the whole board.
	bool IsJoinRefusal(const FZztFrame& Frame, bool bJoined);

	// Key is a command byte (such as 'T' to light a torch). The server reads
	// it only when Keymask is 0 (inputMessageToPlayerInput).
	FString InputMessage(int64 PlayerId, uint64 Seq, uint16 Keymask, uint8 Key = 0);

	// The answer to one scroll: the object's stat id and the hyperlink label
	// chosen, or an empty label for a plain dismiss.
	FString ScrollReplyMessage(int64 PlayerId, int32 StatId, const FString& Label);

	// A line of global chat.
	FString ChatMessage(const FString& Text);
	FString PrivateMessage(int64 ToPlayerId, const FString& Text);
	FString BlockMessage(int64 TargetPlayerId, bool bBlocked);

	// The answer to a quitPrompt ("End this game?").
	FString QuitReplyMessage(int64 PlayerId, bool bQuit);

	// The answer to a savePrompt: the file name, without .SAV.
	FString SaveFilenameMessage(int64 PlayerId, const FString& Name);
	FString HighScoreNameMessage(int64 PlayerId, const FString& Name);
	// The answer to a debugPrompt (the '?' cheat prompt): the text typed,
	// empty when it was cancelled.
	FString DebugCommandMessage(int64 PlayerId, const FString& Text);

	// The command bytes that are not letters (zztmmo keys.ts).
	constexpr uint8 KeyEnter = 13;
	constexpr uint8 KeyEscape = 27;
}
