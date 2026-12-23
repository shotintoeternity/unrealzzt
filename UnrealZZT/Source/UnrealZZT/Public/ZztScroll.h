// Scrolls: the text windows objects open. The server freezes a player who
// touched an object until the client answers that scroll with a scrollReply,
// so every scroll shown is answered exactly once, in the order shown. Plain
// data, tested on its own; ZztHud draws the open one.
#pragma once

#include "CoreMinimal.h"
#include "ZztProtocol.h"

// One line of a text window, as TXTWIND.PAS TextWindowDrawLine reads it.
struct FZztScrollLine
{
	FString Text;
	FString Label;          // a hyperlink's label: what selecting it sends
	bool bHyperlink = false; // "!label;text", drawn with an arrow in front
	bool bCentered = false;  // "$text"
	bool bBold = false;      // "!", ":" and "$" lines draw in white

	static FZztScrollLine Parse(const FString& Raw);
};

struct FZztScroll
{
	int32 StatId = -1;       // the object that showed it
	int32 PlayerStatId = -1; // who touched it; -1 is the whole board
	FString Title;
	TArray<FZztScrollLine> Lines;
	TArray<FString> RawLines; // as sent, markup included, for the text window
	int32 Cursor = 0;        // 0-based line the arrows point at
};

// The answer the server is owed for one scroll. An empty label is a plain
// dismiss, which unfreezes the reader.
struct FZztScrollReply
{
	int32 StatId = -1;
	FString Label;
};

class UNREALZZT_API FZztScrollQueue
{
public:
	// Queues a scroll event if it is this player's: their own touch, or one
	// an object shows the whole board. Returns whether it was queued.
	bool Offer(const FZztProtocolEvent& Event, int32 MyStatId);

	bool IsOpen() const { return Queue.Num() > 0; }
	const FZztScroll* Current() const { return Queue.Num() > 0 ? &Queue[0] : nullptr; }

	void MoveCursor(int32 Delta);

	// Enter or Shift (TXTWIND.PAS TextWindowSelect): on a hyperlink, its
	// label; anywhere else, a dismiss. Closes the scroll.
	FZztScrollReply Choose();

	// Escape: a dismiss. Closes the scroll.
	FZztScrollReply Cancel();

	// A board change: the server drops every open scroll with the board, and
	// none of them can be answered on the new one.
	void Clear() { Queue.Reset(); }

private:
	FZztScrollReply Close(const FString& Label);

	TArray<FZztScroll> Queue;
};
