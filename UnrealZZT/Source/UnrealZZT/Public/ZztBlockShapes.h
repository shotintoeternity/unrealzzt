// How a text cell stands up as a gray-box block: its height, width and which
// of the 16 DOS colors it takes. Pure rules with no actors, so what the board
// draws for a fogged square, a fake wall or an invisible wall can be tested.
#pragma once

#include "CoreMinimal.h"
#include "ZztProtocol.h"

// Height and Width are fractions of a board square. A cell that a stat stands
// on is drawn by the stat, not here.
struct FZztBlockShape
{
	bool bDraw = false;
	float Height = 0.f;
	float Width = 1.f;
	bool bBackgroundColor = false;
};

namespace ZztBlockShapes
{
	UNREALZZT_API FZztBlockShape ShapeFor(const FZztCell& Cell);

	// Index into the 16 DOS colors: the cell's foreground, or its background
	// for shapes that take it; fog is always black (0).
	UNREALZZT_API int32 LayerFor(const FZztCell& Cell, const FZztBlockShape& Shape);

	// Whether the cell's glyph is what its element draws. A board message is
	// written over the bottom row in plain text while the cell keeps the
	// element of the tile underneath, so a wall under "Torch - used for
	// lighting" arrives as element 22 with the letter 'T'. Such a cell shows
	// the text, not the tile, and is not drawn as the tile.
	UNREALZZT_API bool ShowsTile(const FZztCell& Cell);

	// Photoreal DOS mode: how far a cell's glyph is extruded, as a fraction
	// of a board square. Walls stand tallest, terrain and items lower, text,
	// water and fog nearly flat. Text written over a tile (a board message)
	// is drawn as the text it shows, at text height.
	UNREALZZT_API float DosHeight(const FZztCell& Cell);

	// The thin slab a cell with a background color stands on.
	constexpr float DosSlabHeight = 0.02f;

	// An unlit square of a dark room, as disclosedElement draws it.
	inline bool IsFog(const FZztCell& Cell)
	{
		return Cell.Element == Zzt::Empty && Cell.Ch == 0xB0 && Cell.Color == 0x07;
	}
}
