#include "ZztFont.h"

namespace
{
	const uint8 GlyphRows[256 * ZztFont::GlyphHeight] = {
#include "ZztFontData.inl"
	};

	TArray<FZztGlyphRect> MergeGlyph(uint8 Code)
	{
		using namespace ZztFont;
		bool Taken[GlyphHeight][GlyphWidth] = {};
		TArray<FZztGlyphRect> Out;
		for (int32 Y = 0; Y < GlyphHeight; ++Y)
		{
			for (int32 X = 0; X < GlyphWidth; ++X)
			{
				if (!IsLit(Code, X, Y) || Taken[Y][X])
				{
					continue;
				}
				// The run along this row.
				int32 W = 1;
				while (X + W < GlyphWidth && IsLit(Code, X + W, Y) && !Taken[Y][X + W])
				{
					++W;
				}
				// Grow down while the next row has the same run free and lit.
				int32 H = 1;
				for (;;)
				{
					const int32 Row = Y + H;
					if (Row >= GlyphHeight)
					{
						break;
					}
					bool bFull = true;
					for (int32 I = 0; I < W && bFull; ++I)
					{
						bFull = IsLit(Code, X + I, Row) && !Taken[Row][X + I];
					}
					if (!bFull)
					{
						break;
					}
					++H;
				}
				for (int32 DY = 0; DY < H; ++DY)
				{
					for (int32 DX = 0; DX < W; ++DX)
					{
						Taken[Y + DY][X + DX] = true;
					}
				}
				FZztGlyphRect& Rect = Out.AddDefaulted_GetRef();
				Rect.X = static_cast<uint8>(X);
				Rect.Y = static_cast<uint8>(Y);
				Rect.W = static_cast<uint8>(W);
				Rect.H = static_cast<uint8>(H);
			}
		}
		return Out;
	}
}

bool ZztFont::IsLit(uint8 Code, int32 X, int32 Y)
{
	if (X < 0 || X >= GlyphWidth || Y < 0 || Y >= GlyphHeight)
	{
		return false;
	}
	return (GlyphRows[Code * GlyphHeight + Y] & (0x80 >> X)) != 0;
}

const TArray<FZztGlyphRect>& ZztFont::Rects(uint8 Code)
{
	static TArray<FZztGlyphRect> Cache[256];
	static bool bBuilt[256] = {};
	if (!bBuilt[Code])
	{
		Cache[Code] = MergeGlyph(Code);
		bBuilt[Code] = true;
	}
	return Cache[Code];
}
