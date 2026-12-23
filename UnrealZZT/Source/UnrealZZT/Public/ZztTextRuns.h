// The words on a board, found in the cells: zztmmo's
// engine/web/src/view3d/text_runs.ts, ported. Signs (white letters on a
// coloured background, read across or downwards) and the board message (the
// bright-on-black run the engine writes over the bottom row) are lifted out
// of the 3D world and drawn as text, because a row of letters standing in the
// world is edge-on and unreadable.
#pragma once

#include "CoreMinimal.h"

class FZztBoardModel;

struct FZztTextRun
{
	int32 X = 0; // 0-based board column of the first cell
	int32 Y = 0; // 0-based row
	uint8 Color = 0;
	FString Text;
	TArray<int32> Cells; // indices y * 60 + x
};

struct FZztSignGroup
{
	uint8 Color = 0;
	TArray<FString> Lines;
	TArray<int32> Cells;
};

struct FZztBoardText
{
	TArray<FZztTextRun> Signs;
	bool bHasMessage = false;
	FZztTextRun Message;
};

namespace ZztTextRuns
{
	constexpr int32 Cols = 60;

	UNREALZZT_API FZztBoardText BoardText(const FZztBoardModel& Model);
	UNREALZZT_API TArray<FZztSignGroup> GroupSigns(const TArray<FZztTextRun>& Signs);
	// The nearest sign within Range of (X, Y), rows counting double, or null.
	UNREALZZT_API const FZztSignGroup* SignInRange(const TArray<FZztSignGroup>& Groups, int32 X, int32 Y, int32 Range);
}
