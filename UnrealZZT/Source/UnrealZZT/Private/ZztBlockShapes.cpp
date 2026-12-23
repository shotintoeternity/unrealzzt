#include "ZztBlockShapes.h"

bool ZztBlockShapes::ShowsTile(const FZztCell& Cell)
{
	using namespace Zzt;
	// Glyphs from ELEMENTS.PAS InitElementDefs (ElementDefs[].Character).
	switch (Cell.Element)
	{
	case Ammo: return Cell.Ch == 132;
	case Torch: return Cell.Ch == 157;
	case Gem: return Cell.Ch == 4;
	case Key: return Cell.Ch == 12;
	case Door: return Cell.Ch == 10;
	case Energizer: return Cell.Ch == 127;
	case Water: return Cell.Ch == 176;
	case Forest: return Cell.Ch == 176;
	case Solid: return Cell.Ch == 219;
	case Normal: return Cell.Ch == 178;
	case Breakable: return Cell.Ch == 177;
	case Boulder: return Cell.Ch == 254;
	case SliderNS: return Cell.Ch == 18;
	case SliderEW: return Cell.Ch == 29;
	case Fake: return Cell.Ch == 178;
	case Ricochet: return Cell.Ch == '*';
	// These draw their own glyph (HasDrawProc), always a box-drawing
	// character; message text is plain ASCII.
	case BlinkWall:
	case Line:
		return Cell.Ch >= 0x80;
	default:
		return true;
	}
}

FZztBlockShape ZztBlockShapes::ShapeFor(const FZztCell& Cell)
{
	using namespace Zzt;
	FZztBlockShape S;
	if (!ShowsTile(Cell))
	{
		return S;
	}
	switch (Cell.Element)
	{
	case Solid:
	case Normal:
	case Breakable:
	case BlinkWall:
	case Line:
	// A fake wall draws exactly like a normal wall: the player finds out
	// by walking through it.
	case Fake:
		S.bDraw = true;
		S.Height = 1.f;
		return S;
	case Boulder:
	case SliderNS:
	case SliderEW:
	case Ricochet:
		S.bDraw = true;
		S.Height = 0.55f;
		S.Width = 0.8f;
		return S;
	case Forest:
		S.bDraw = true;
		S.Height = 0.35f;
		return S;
	case Water:
		S.bDraw = true;
		S.Height = 0.04f;
		S.bBackgroundColor = true;
		return S;
	case Ammo:
	case Torch:
	case Gem:
	case Key:
	case Energizer:
		S.bDraw = true;
		S.Height = 0.25f;
		S.Width = 0.3f;
		return S;
	case Door:
		S.bDraw = true;
		S.Height = 1.f;
		S.Width = 0.9f;
		S.bBackgroundColor = true;
		return S;
	default:
		break;
	}
	if (Cell.Element >= TextBlue && Cell.Element <= TextWhite)
	{
		S.bDraw = true;
		S.Height = 0.06f;
		S.bBackgroundColor = true;
		return S;
	}
	if (IsFog(Cell))
	{
		// An unlit square of a dark room: fog, and nothing else is known.
		S.bDraw = true;
		S.Height = 0.02f;
		return S;
	}
	return S;
}

int32 ZztBlockShapes::LayerFor(const FZztCell& Cell, const FZztBlockShape& Shape)
{
	if (IsFog(Cell))
	{
		return 0; // fog is black
	}
	return Shape.bBackgroundColor ? ((Cell.Color >> 4) & 0x07) : (Cell.Color & 0x0F);
}

float ZztBlockShapes::DosHeight(const FZztCell& Cell)
{
	using namespace Zzt;
	if (!ShowsTile(Cell))
	{
		return 0.06f;
	}
	switch (Cell.Element)
	{
	case Solid:
	case Normal:
	case Breakable:
	case Fake:
	case BlinkWall:
	case Line:
		return 0.5f;
	case Boulder:
	case SliderNS:
	case SliderEW:
	case Ricochet:
	case Door:
		return 0.35f;
	case Player:
	case Object:
	case Lion:
	case Tiger:
	case Bear:
	case Ruffian:
	case Slime:
	case Shark:
	case CentipedeHead:
	case CentipedeSegment:
	case SpinningGun:
	case Pusher:
	case Duplicator:
	case Passage:
	case Transporter:
		return 0.3f;
	case Forest:
		return 0.25f;
	case Ammo:
	case Torch:
	case Gem:
	case Key:
	case Energizer:
	case Scroll:
	case Bomb:
		return 0.2f;
	case Bullet:
	case Star:
		return 0.15f;
	case Water:
		return 0.04f;
	default:
		break;
	}
	if (Cell.Element >= TextBlue && Cell.Element <= TextWhite)
	{
		return 0.06f;
	}
	if (IsFog(Cell))
	{
		return 0.03f;
	}
	return 0.1f;
}
