// The 8x14 EGA glyphs the photoreal DOS mode extrudes, and the rectangles
// each glyph is merged into.
#include "Misc/AutomationTest.h"
#include "ZztFont.h"

#if WITH_DEV_AUTOMATION_TESTS

#define ZZT_TEST_FLAGS (EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

namespace
{
	// Row Y of glyph Code as '#' and '.', leftmost pixel first.
	FString GlyphRow(uint8 Code, int32 Y)
	{
		FString Row;
		for (int32 X = 0; X < ZztFont::GlyphWidth; ++X)
		{
			Row.AppendChar(ZztFont::IsLit(Code, X, Y) ? TEXT('#') : TEXT('.'));
		}
		return Row;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztFontGlyphs, "UnrealZZT.Font.KnownGlyphs", ZZT_TEST_FLAGS)
bool FZztFontGlyphs::RunTest(const FString& Parameters)
{
	// The player's filled smiley, glyph 2.
	const TCHAR* Smiley[] = {
		TEXT("........"), TEXT("........"), TEXT(".######."), TEXT("########"), TEXT("##.##.##"),
		TEXT("########"), TEXT("########"), TEXT("##....##"), TEXT("###..###"), TEXT("########"),
		TEXT(".######."), TEXT("........"), TEXT("........"), TEXT("........")};
	for (int32 Y = 0; Y < ZztFont::GlyphHeight; ++Y)
	{
		TestEqual(FString::Printf(TEXT("smiley row %d"), Y), GlyphRow(2, Y), FString(Smiley[Y]));
	}
	// The solid wall, glyph 219, is lit everywhere; a space nowhere.
	int32 Solid = 0;
	int32 Space = 0;
	for (int32 Y = 0; Y < ZztFont::GlyphHeight; ++Y)
	{
		for (int32 X = 0; X < ZztFont::GlyphWidth; ++X)
		{
			Solid += ZztFont::IsLit(219, X, Y) ? 1 : 0;
			Space += ZztFont::IsLit(' ', X, Y) ? 1 : 0;
		}
	}
	TestEqual(TEXT("solid wall lit everywhere"), Solid, ZztFont::GlyphWidth * ZztFont::GlyphHeight);
	TestEqual(TEXT("space lit nowhere"), Space, 0);
	TestEqual(TEXT("solid wall is one block"), ZztFont::Rects(219).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FZztFontRects, "UnrealZZT.Font.RectsCoverExactlyTheLitPixels", ZZT_TEST_FLAGS)
bool FZztFontRects::RunTest(const FString& Parameters)
{
	for (int32 Code = 0; Code < 256; ++Code)
	{
		int32 Covered[ZztFont::GlyphHeight][ZztFont::GlyphWidth] = {};
		for (const FZztGlyphRect& Rect : ZztFont::Rects(static_cast<uint8>(Code)))
		{
			for (int32 Y = Rect.Y; Y < Rect.Y + Rect.H; ++Y)
			{
				for (int32 X = Rect.X; X < Rect.X + Rect.W; ++X)
				{
					if (X < ZztFont::GlyphWidth && Y < ZztFont::GlyphHeight)
					{
						++Covered[Y][X];
					}
				}
			}
		}
		for (int32 Y = 0; Y < ZztFont::GlyphHeight; ++Y)
		{
			for (int32 X = 0; X < ZztFont::GlyphWidth; ++X)
			{
				const int32 Want = ZztFont::IsLit(static_cast<uint8>(Code), X, Y) ? 1 : 0;
				if (Covered[Y][X] != Want)
				{
					AddError(FString::Printf(TEXT("glyph %d pixel (%d, %d) covered %d times, lit %d"), Code, X, Y, Covered[Y][X], Want));
					return false;
				}
			}
		}
	}
	return true;
}

#undef ZZT_TEST_FLAGS

#endif
