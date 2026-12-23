#include "ZztClassify.h"

namespace
{
	// The Line element's draw table in the engine's own order (game.go
	// LineChars, indexed by ElementLineDraw's v-1); the index is the shape.
	const uint8 LineChars[16] = {
		0xF9, 0xD0, 0xD2, 0xBA, 0xB5, 0xBC, 0xBB, 0xB9, 0xC6, 0xC8, 0xC9, 0xCC, 0xCD, 0xCA, 0xCB, 0xCE,
	};

	constexpr uint8 ChSolid = 0xDB;
	constexpr uint8 ChNormal = 0xB2;
	constexpr uint8 ChBreakable = 0xB1;
	constexpr uint8 ChShade = 0xB0;
	constexpr uint8 ChBoulder = 0xFE;
	constexpr uint8 ChSliderNS = 0x12;
	constexpr uint8 ChSliderEW = 0x1D;
	constexpr uint8 ChStarOrRicochet = 0x2A; // '*': ricochet, and slime
	constexpr uint8 ChPassage = 0xF0;
	constexpr uint8 ChDoor = 0x0A;

	// ZZT's four block characters are a graded dither and the only glyphs a
	// face may repeat; everything else is a symbol that means one thing once.
	bool IsTiling(uint8 Ch)
	{
		return Ch == 0xB0 || Ch == 0xB1 || Ch == 0xB2 || Ch == 0xDB;
	}
}

int32 ZztClassify::LineShape(uint8 Ch)
{
	for (int32 Index = 0; Index < 16; ++Index)
	{
		if (LineChars[Index] == Ch)
		{
			return Index;
		}
	}
	return -1;
}

FZztCellShape ZztClassify::Classify(uint8 Ch, uint8 Color, uint8 Element)
{
	const uint8 Fg = Color & 0x0F;
	const uint8 Bg = (Color >> 4) & 0x0F;
	auto Make = [&](EZztCellKind Kind, float Height, bool bOpaqueBg)
	{
		FZztCellShape S;
		S.Kind = Kind;
		S.Height = Height;
		S.Glyph = Ch;
		S.Fg = Fg;
		S.Bg = Bg;
		S.bOpaqueBg = bOpaqueBg;
		S.bTiles = IsTiling(Ch);
		return S;
	};

	// Asked before the glyph is read, because the glyph would lie: a fake keeps
	// the exact pattern it was drawn with and simply lies down.
	if (Element == ElementFake)
	{
		return Make(EZztCellKind::Fake, 0.f, Bg != 0);
	}

	if (Ch == 0x20 || Ch == 0x00 || Ch == 0xFF)
	{
		return Bg != 0 ? Make(EZztCellKind::Floor, 0.f, true) : Make(EZztCellKind::Empty, 0.f, false);
	}
	if (Ch == ChShade)
	{
		if (Color == FogColor)
		{
			return Make(EZztCellKind::Fog, 0.f, false);
		}
		if (Bg == 0x02)
		{
			// Forest is black on green (attribute 0x20).
			return Make(EZztCellKind::Forest, ForestHeight, true);
		}
		if (Fg == 0x09)
		{
			// Water is light blue on a blinking white (0xF9).
			return Make(EZztCellKind::Water, 0.f, true);
		}
		// A revealed invisible wall, or shading used as a wall.
		return Make(EZztCellKind::Wall, WallHeight, Bg != 0);
	}
	const int32 Runs = LineShape(Ch);
	if (Runs >= 0)
	{
		FZztCellShape S = Make(EZztCellKind::Line, WallHeight, Bg != 0);
		S.Lines = Runs;
		return S;
	}
	if (Ch == ChSolid || Ch == ChNormal || Ch == ChBreakable)
	{
		return Make(EZztCellKind::Wall, WallHeight, Bg != 0);
	}
	if (Ch == ChBoulder || Ch == ChSliderNS || Ch == ChSliderEW || Ch == ChStarOrRicochet)
	{
		return Make(EZztCellKind::Low, LowHeight, Bg != 0);
	}
	if (Ch == ChPassage || Ch == ChDoor)
	{
		return Make(EZztCellKind::Gate, WallHeight, true);
	}
	return Make(EZztCellKind::Sprite, 0.f, Bg != 0);
}
