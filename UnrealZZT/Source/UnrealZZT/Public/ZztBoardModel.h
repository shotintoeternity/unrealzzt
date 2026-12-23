// The board as the client knows it: the text screen and the visible stats,
// kept up to date frame by frame. Plain data with no actors, so the rules for
// merging snapshots and diffs can be tested on their own.
#pragma once

#include "CoreMinimal.h"
#include "ZztProtocol.h"

// What one frame changed, for the renderer to act on.
struct FZztBoardChanges
{
	// The frame was a snapshot of a different board. Every stat of the old
	// board is in Removed; identities start over on the new board.
	bool bBoardChanged = false;
	bool bCellsChanged = false;
	TArray<uint32> Added;
	TArray<uint32> Moved;
	TArray<uint32> Restyled; // same identity, different element
	TArray<uint32> Removed;
};

class UNREALZZT_API FZztBoardModel
{
public:
	FZztBoardModel();

	FZztBoardChanges Apply(const FZztFrame& Frame);

	int32 GetBoardId() const { return BoardId; }

	// Screen cell at 0-based screen coordinates; an empty cell off the board.
	const FZztCell& CellAt(int32 ScreenX, int32 ScreenY) const;

	// Screen cell under 1-based board square (BoardX, BoardY).
	const FZztCell& CellUnder(int32 BoardX, int32 BoardY) const { return CellAt(BoardX - 1, BoardY - 1); }

	const TMap<uint32, FZztStatView>& GetStats() const { return Stats; }
	const FZztStatView* FindStat(uint32 Id) const { return Stats.Find(Id); }

private:
	void Remove(uint32 Id, FZztBoardChanges& Changes);

	TArray<FZztCell> Screen; // BoardWidth * BoardHeight, row-major
	TMap<uint32, FZztStatView> Stats;
	int32 BoardId = -1;
};
