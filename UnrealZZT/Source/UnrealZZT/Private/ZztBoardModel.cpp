#include "ZztBoardModel.h"

FZztBoardModel::FZztBoardModel()
{
	Screen.SetNum(Zzt::BoardWidth * Zzt::BoardHeight);
}

const FZztCell& FZztBoardModel::CellAt(int32 ScreenX, int32 ScreenY) const
{
	static const FZztCell Outside;
	if (ScreenX < 0 || ScreenX >= Zzt::BoardWidth || ScreenY < 0 || ScreenY >= Zzt::BoardHeight)
	{
		return Outside;
	}
	return Screen[ScreenY * Zzt::BoardWidth + ScreenX];
}

void FZztBoardModel::Remove(uint32 Id, FZztBoardChanges& Changes)
{
	if (Stats.Remove(Id) > 0)
	{
		Changes.Removed.Add(Id);
	}
}

FZztBoardChanges FZztBoardModel::Apply(const FZztFrame& Frame)
{
	FZztBoardChanges Changes;

	if (Frame.bSnapshot)
	{
		for (FZztCell& Cell : Screen)
		{
			Cell = FZztCell();
		}
		Changes.bCellsChanged = true;
		if (Frame.BoardId != BoardId)
		{
			// Identities are only unique within one board's room, so a stat of
			// the board we left must never be matched to one on the new board.
			Changes.bBoardChanged = true;
			TArray<uint32> Old;
			Stats.GetKeys(Old);
			for (uint32 Id : Old)
			{
				Remove(Id, Changes);
			}
		}
		BoardId = Frame.BoardId;
	}

	for (const FZztCell& Cell : Frame.Cells)
	{
		if (Cell.X >= 0 && Cell.X < Zzt::BoardWidth && Cell.Y >= 0 && Cell.Y < Zzt::BoardHeight)
		{
			Screen[Cell.Y * Zzt::BoardWidth + Cell.X] = Cell;
			Changes.bCellsChanged = true;
		}
	}

	if (Frame.bStatsFull)
	{
		TSet<uint32> Present;
		for (const FZztStatView& View : Frame.Stats)
		{
			Present.Add(View.Id);
		}
		TArray<uint32> Old;
		Stats.GetKeys(Old);
		for (uint32 Id : Old)
		{
			if (!Present.Contains(Id))
			{
				Remove(Id, Changes);
			}
		}
	}

	for (const FZztStatView& View : Frame.Stats)
	{
		FZztStatView* Existing = Stats.Find(View.Id);
		if (!Existing)
		{
			Stats.Add(View.Id, View);
			Changes.Added.Add(View.Id);
			continue;
		}
		if (Existing->X != View.X || Existing->Y != View.Y)
		{
			Changes.Moved.Add(View.Id);
		}
		if (Existing->Element != View.Element)
		{
			Changes.Restyled.Add(View.Id);
		}
		*Existing = View;
	}

	for (uint32 Id : Frame.StatsGone)
	{
		Remove(Id, Changes);
	}

	return Changes;
}
