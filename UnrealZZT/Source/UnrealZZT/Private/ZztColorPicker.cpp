#include "ZztColorPicker.h"

const FZztColorPicker::FPick FZztColorPicker::DosPicks[16] = {
	{TEXT("Black"), TEXT("#000000")},
	{TEXT("Dark Blue"), TEXT("#0000aa")},
	{TEXT("Dark Green"), TEXT("#00aa00")},
	{TEXT("Dark Cyan"), TEXT("#00aaaa")},
	{TEXT("Dark Red"), TEXT("#aa0000")},
	{TEXT("Dark Purple"), TEXT("#aa00aa")},
	{TEXT("Brown"), TEXT("#aa5500")},
	{TEXT("Grey"), TEXT("#aaaaaa")},
	{TEXT("Dark Grey"), TEXT("#555555")},
	{TEXT("Blue"), TEXT("#5555ff")},
	{TEXT("Green"), TEXT("#55ff55")},
	{TEXT("Cyan"), TEXT("#55ffff")},
	{TEXT("Red"), TEXT("#ff5555")},
	{TEXT("Purple"), TEXT("#ff55ff")},
	{TEXT("Yellow"), TEXT("#ffff55")},
	{TEXT("White"), TEXT("#ffffff")},
};

bool FZztColorPicker::IsHexColor(const FString& Text)
{
	if (Text.Len() != 7 || Text[0] != TEXT('#'))
	{
		return false;
	}
	for (int32 I = 1; I < 7; ++I)
	{
		if (!FChar::IsHexDigit(Text[I]))
		{
			return false;
		}
	}
	return true;
}

FZztColorPicker FZztColorPicker::Open(const FString& Current)
{
	FZztColorPicker P;
	const FString Normalized = IsHexColor(Current) ? Current.ToLower() : FString();
	for (int32 I = 0; I < 16; ++I)
	{
		if (Normalized == DosPicks[I].Hex)
		{
			P.Selected = I;
			return P;
		}
	}
	if (!Normalized.IsEmpty())
	{
		P.Selected = CustomIndex;
		P.Custom = Normalized.Mid(1);
	}
	return P;
}

bool FZztColorPicker::Value(FString& Out) const
{
	if (Selected == VanillaIndex)
	{
		Out.Reset();
		return true;
	}
	if (Selected == CustomIndex)
	{
		if (Custom.Len() != HexDigits)
		{
			return false;
		}
		Out = TEXT("#") + Custom.ToLower();
		return true;
	}
	Out = DosPicks[Selected].Hex;
	return true;
}

// Rows top to bottom: the vanilla default, the grid, the hex field.
void FZztColorPicker::Up()
{
	if (Selected == VanillaIndex)
	{
		return;
	}
	if (Selected == CustomIndex)
	{
		Selected = GridRows - 1;
		return;
	}
	Selected = Selected % GridRows == 0 ? VanillaIndex : Selected - 1;
}

void FZztColorPicker::Down()
{
	if (Selected == VanillaIndex)
	{
		Selected = 0;
		return;
	}
	if (Selected == CustomIndex)
	{
		return;
	}
	Selected = Selected % GridRows == GridRows - 1 ? CustomIndex : Selected + 1;
}

void FZztColorPicker::Left()
{
	if (Selected < CustomIndex && Selected >= GridRows)
	{
		Selected -= GridRows;
	}
}

void FZztColorPicker::Right()
{
	if (Selected < GridRows)
	{
		Selected += GridRows;
	}
}

bool FZztColorPicker::Backspace()
{
	if (Custom.IsEmpty())
	{
		return false;
	}
	Custom.LeftChopInline(1);
	Selected = CustomIndex;
	return true;
}

bool FZztColorPicker::Type(TCHAR Ch)
{
	if (Ch == TEXT('#'))
	{
		Custom.Reset();
		Selected = CustomIndex;
		return true;
	}
	if (!FChar::IsHexDigit(Ch))
	{
		return false;
	}
	Selected = CustomIndex;
	// A seventh digit restarts: someone correcting a typo is retyping.
	if (Custom.Len() >= HexDigits)
	{
		Custom.Reset();
	}
	Custom.AppendChar(FChar::ToLower(Ch));
	return true;
}
