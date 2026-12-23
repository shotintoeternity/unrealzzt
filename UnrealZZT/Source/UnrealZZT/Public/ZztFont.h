// The 8x14 EGA font ZZT draws with, as glyph bitmaps, and each glyph's lit
// pixels merged into rectangles so the photoreal DOS mode can extrude a glyph
// as a handful of blocks rather than one per pixel.
#pragma once

#include "CoreMinimal.h"

// A run of lit pixels: columns X to X+W-1, rows Y to Y+H-1, top-left origin.
struct FZztGlyphRect
{
	uint8 X = 0;
	uint8 Y = 0;
	uint8 W = 0;
	uint8 H = 0;
};

namespace ZztFont
{
	constexpr int32 GlyphWidth = 8;
	constexpr int32 GlyphHeight = 14;

	// Whether pixel (X, Y) of glyph Code is lit; (0, 0) is the top left.
	UNREALZZT_API bool IsLit(uint8 Code, int32 X, int32 Y);

	// The glyph's lit pixels as non-overlapping rectangles covering exactly
	// those pixels: widest run along each row first, then grown downward
	// while the rows below match. Computed once per glyph.
	UNREALZZT_API const TArray<FZztGlyphRect>& Rects(uint8 Code);
}
