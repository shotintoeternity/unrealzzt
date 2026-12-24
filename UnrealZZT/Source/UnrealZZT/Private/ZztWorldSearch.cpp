#include "ZztWorldSearch.h"

FString FZztWorldSearch::Fit(const FString& Text, int32 Width)
{
	if (Text.Len() <= Width)
	{
		return Text;
	}
	if (Width <= 1)
	{
		return Text.Left(Width);
	}
	FString Cut = Text.Left(Width - 1);
	Cut.AppendChar(static_cast<TCHAR>(0x1A));
	return Cut;
}

TArray<FZztWorldSection> FZztWorldSearch::Sections() const
{
	TArray<FString> Terms;
	Query.ToLower().TrimStartAndEnd().ParseIntoArrayWS(Terms);
	TArray<FZztWorldSection> Out;
	if (Terms.Num() == 0)
	{
		if (Shelves.Num() > 0)
		{
			for (const FZztWorldShelf& Shelf : Shelves)
			{
				FZztWorldSection Section;
				Section.Title = Shelf.Title;
				for (const FString& World : Shelf.Worlds)
				{
					const FZztWorldEntry* Entry = Entries.FindByPredicate([&World](const FZztWorldEntry& E) { return E.World.Equals(World, ESearchCase::IgnoreCase); });
					if (Entry)
					{
						Section.Entries.Add(Entry);
					}
				}
				if (Section.Entries.Num() > 0)
				{
					Out.Add(MoveTemp(Section));
				}
			}
			return Out;
		}
		// The first screen is curated: uncatalogued local worlds are found by
		// typing. Classics first, dreams after, each in the server's order.
		FZztWorldSection Section;
		for (const FZztWorldEntry& E : Entries)
		{
			if (E.Kind != TEXT("local") && E.Kind != TEXT("dreamed"))
			{
				Section.Entries.Add(&E);
			}
		}
		for (const FZztWorldEntry& E : Entries)
		{
			if (E.Kind == TEXT("dreamed"))
			{
				Section.Entries.Add(&E);
			}
		}
		Out.Add(MoveTemp(Section));
		return Out;
	}
	FZztWorldSection Section;
	for (const FZztWorldEntry& E : Entries)
	{
		const FString Haystack = FString::Join(TArray<FString>{E.World, E.Id, E.Title, E.Author, E.Created}, TEXT(" ")).ToLower();
		bool bAll = true;
		for (const FString& Term : Terms)
		{
			if (!Haystack.Contains(Term))
			{
				bAll = false;
				break;
			}
		}
		if (bAll && Section.Entries.Num() < Limit)
		{
			Section.Entries.Add(&E);
		}
	}
	Out.Add(MoveTemp(Section));
	return Out;
}

TArray<const FZztWorldEntry*> FZztWorldSearch::Matches() const
{
	TArray<const FZztWorldEntry*> All;
	for (const FZztWorldSection& Section : Sections())
	{
		All.Append(Section.Entries);
	}
	return All;
}

namespace
{
	FString PlayerText(const FZztWorldEntry& E)
	{
		TArray<FString> Parts;
		if (E.Players > 0)
		{
			Parts.Add(FString::Printf(TEXT("%d %s currently online"), E.Players, E.Players == 1 ? TEXT("player") : TEXT("players")));
		}
		if (E.Editors > 0)
		{
			Parts.Add(FString::Printf(TEXT("%d %s"), E.Editors, E.Editors == 1 ? TEXT("editor") : TEXT("editors")));
		}
		return Parts.Num() > 0 ? TEXT(" (") + FString::Join(Parts, TEXT(", ")) + TEXT(")") : FString();
	}
}

TArray<FString> FZztWorldSearch::Lines() const
{
	const TArray<FZztWorldSection> All = Sections();
	TArray<FString> Out = {TEXT("$Type to search all/Museum; shelves"), FString()};
	int32 Count = 0;
	for (const FZztWorldSection& S : All)
	{
		Count += S.Entries.Num();
	}
	if (Count == 0)
	{
		Out.Add(TEXT("  No matching worlds."));
		Out.Add(TEXT("  Try a title, author, year, or id."));
		return Out;
	}
	int32 Index = 0;
	for (const FZztWorldSection& S : All)
	{
		if (!S.Title.IsEmpty())
		{
			Out.Add(Fit(TEXT("$") + S.Title, DetailWidth));
		}
		for (const FZztWorldEntry* E : S.Entries)
		{
			const FString File = E->World.IsEmpty() ? FString() : FString::Printf(TEXT(" (%s.ZZT)"), *E->World);
			const FString Favorite = TEXT("  ");
			const int32 Room = FMath::Max(MinTitleRoom, TitleWidth - Favorite.Len() - File.Len());
			const FString Title = Fit(E->Title.IsEmpty() ? E->World : E->Title, Room);
			Out.Add(FString::Printf(TEXT("!%d;%s"), Index, *Fit(Favorite + Title + File, TitleWidth)));
			const FString Played = E->PlayCount > 0 ? FString::Printf(TEXT("  %d plays"), E->PlayCount) : FString();
			Out.Add(Fit(FString::Printf(TEXT("  by %s  %s%s"), E->Author.IsEmpty() ? TEXT("Unknown") : *E->Author,
				E->Created.IsEmpty() ? TEXT("????") : *E->Created, *Played), DetailWidth));
			const FString Players = PlayerText(*E);
			if (!Players.IsEmpty())
			{
				Out.Add(Fit(TEXT("  ") + Players, DetailWidth));
			}
			++Index;
		}
	}
	return Out;
}

int32 FZztWorldSearch::LinePos() const
{
	const TArray<FZztWorldSection> All = Sections();
	const TArray<const FZztWorldEntry*> M = Matches();
	if (M.Num() == 0)
	{
		return 6;
	}
	const int32 Clamped = FMath::Clamp(Selected, 0, M.Num() - 1);
	int32 Pos = 3;
	int32 Index = 0;
	for (const FZztWorldSection& S : All)
	{
		if (!S.Title.IsEmpty())
		{
			++Pos;
		}
		for (const FZztWorldEntry* E : S.Entries)
		{
			if (Index == Clamped)
			{
				return Pos;
			}
			Pos += 2 + (E->Players > 0 || E->Editors > 0 ? 1 : 0);
			++Index;
		}
	}
	return Pos;
}

void FZztWorldSearch::Move(int32 Delta)
{
	const int32 Count = Matches().Num();
	Selected = FMath::Clamp(Selected + Delta, 0, FMath::Max(0, Count - 1));
}

bool FZztWorldSearch::Type(TCHAR Ch)
{
	if (Ch < TEXT(' ') || Ch >= 0x80 || Query.Len() >= MaxQuery)
	{
		return false;
	}
	Query.AppendChar(Ch);
	Selected = 0;
	return true;
}

bool FZztWorldSearch::Backspace()
{
	if (Query.IsEmpty())
	{
		return false;
	}
	Query.LeftChopInline(1);
	Selected = 0;
	return true;
}

const FZztWorldEntry* FZztWorldSearch::Current() const
{
	const TArray<const FZztWorldEntry*> M = Matches();
	return M.Num() > 0 ? M[FMath::Clamp(Selected, 0, M.Num() - 1)] : nullptr;
}
