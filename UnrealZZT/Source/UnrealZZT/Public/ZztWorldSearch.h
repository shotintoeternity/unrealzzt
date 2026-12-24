// The title screen's "Choose a World" window, ported from zztmmo's modal.ts
// (worldSearchSections, worldSearchLines, worldSearchLinePosForModal,
// worldSearchKey): the server's shelves on an empty query, a typed search over
// every hosted world otherwise, and the selection moving entry by entry.
// Plain data, tested on its own; ZztHud draws it.
#pragma once

#include "CoreMinimal.h"
#include "ZztTitle.h"

struct FZztWorldShelf
{
	FString Id;
	FString Title;
	TArray<FString> Worlds;
};

struct FZztWorldSection
{
	FString Title;
	TArray<const FZztWorldEntry*> Entries;
};

struct UNREALZZT_API FZztWorldSearch
{
	static constexpr int32 Limit = 50;       // WORLD_SEARCH_LIMIT
	static constexpr int32 TitleWidth = 38;  // WORLD_TITLE_WIDTH
	static constexpr int32 MinTitleRoom = 14;
	static constexpr int32 DetailWidth = 42; // WORLD_DETAIL_WIDTH
	static constexpr int32 MaxQuery = 30;

	TArray<FZztWorldEntry> Entries;
	TArray<FZztWorldShelf> Shelves;
	FString Query;
	int32 Selected = 0;

	TArray<FZztWorldSection> Sections() const;
	TArray<const FZztWorldEntry*> Matches() const;
	TArray<FString> Lines() const;
	// The 1-based window line the selection sits on.
	int32 LinePos() const;

	void Move(int32 Delta);
	// A typed character; false when the search does not take it.
	bool Type(TCHAR Ch);
	bool Backspace();
	// The selected entry, or null on an empty list.
	const FZztWorldEntry* Current() const;

	static FString Fit(const FString& Text, int32 Width);
};
