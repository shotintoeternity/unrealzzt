// The title's "Your Player Color" window, ported from zztmmo's color_picker.ts:
// the vanilla default, the sixteen DOS colours in two columns of eight, and a
// typed hex field. Plain data, tested on its own; ZztTextScreen draws it.
#pragma once

#include "CoreMinimal.h"

struct UNREALZZT_API FZztColorPicker
{
	struct FPick
	{
		const TCHAR* Name;
		const TCHAR* Hex;
	};
	static const FPick DosPicks[16];
	static constexpr int32 CustomIndex = 16;
	static constexpr int32 VanillaIndex = 17;
	static constexpr int32 GridRows = 8;
	static constexpr int32 HexDigits = 6;

	int32 Selected = VanillaIndex;
	FString Custom; // hex digits, without the '#'

	// Opens on the current pick: a quick pick, the custom row, or vanilla.
	static FZztColorPicker Open(const FString& Current);

	// The selected row's colour: "#rrggbb", "" for vanilla, or null (false)
	// while a half-typed hex is not yet a colour.
	bool Value(FString& Out) const;

	void Up();
	void Down();
	void Left();
	void Right();
	bool Backspace();
	// A typed character: a hex digit lands in the custom field, '#' restarts it.
	bool Type(TCHAR Ch);

	static bool IsHexColor(const FString& Text);
};
