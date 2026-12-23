// What a screen cell becomes in three dimensions: zztmmo's
// engine/web/src/view3d/classify.ts, ported rule for rule. The shape of a cell
// is read from its glyph and color, as a player's eye reads the text screen;
// only the fake wall is told apart by element, because its glyph would lie.
#pragma once

#include "CoreMinimal.h"

enum class EZztCellKind : uint8
{
	Empty,  // black floor
	Floor,  // a flat tile in a color (a blank with a background)
	Wall,   // full-height block textured with its glyph
	Line,   // a fence: beams running the ways its glyph says it connects
	Low,    // a short block: boulders, sliders, ricochets
	Forest, // knee-high green
	Water,  // a recessed blue plane
	Fog,    // a dark room's unseen square
	Gate,   // door or passage: full height, glyph on a colored face
	Fake,   // a wall's pattern lying down: floor you walk through
	Sprite, // a standing card
};

struct FZztCellShape
{
	EZztCellKind Kind = EZztCellKind::Empty;
	// Block height in tile units; 0 for flat kinds.
	float Height = 0.f;
	// The glyph textured onto the shape.
	uint8 Glyph = 0;
	// For a line wall, which ways it runs: bit 0 north, 1 south, 2 west,
	// 3 east. -1 for everything else.
	int32 Lines = -1;
	// DOS foreground and background nibbles.
	uint8 Fg = 0;
	uint8 Bg = 0;
	// Whether the background color is painted behind the glyph.
	bool bOpaqueBg = false;
	// Whether the glyph is a pattern that a deep face may repeat, rather than
	// a symbol drawn once, centred.
	bool bTiles = false;
};

namespace ZztClassify
{
	constexpr float WallHeight = 1.f;
	constexpr float LowHeight = 0.6f;
	constexpr float ForestHeight = 0.45f;

	// E_FAKE, from the engine's gamevars.go.
	constexpr uint8 ElementFake = 27;

	// The attribute and glyph of a dark room's unseen square.
	constexpr uint8 FogColor = 0x07;
	constexpr uint8 FogGlyph = 0xB0;

	UNREALZZT_API FZztCellShape Classify(uint8 Ch, uint8 Color, uint8 Element);

	// Which way a line wall runs, as the direction bits, or -1 if the glyph is
	// not one the Line element draws.
	UNREALZZT_API int32 LineShape(uint8 Ch);

	// True for the kinds that stand as a block and hide the faces of a
	// neighbour at or below their height. A line is tall but a fence with
	// gaps, so it is not.
	inline bool IsBlock(const FZztCellShape& Shape)
	{
		return Shape.Height > 0.f && Shape.Kind != EZztCellKind::Line;
	}
}
