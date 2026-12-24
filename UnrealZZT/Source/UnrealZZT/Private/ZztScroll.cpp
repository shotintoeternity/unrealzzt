#include "ZztScroll.h"

FZztScrollLine FZztScrollLine::Parse(const FString& Raw)
{
	FZztScrollLine Line;
	Line.Text = Raw;
	if (Raw.IsEmpty())
	{
		return Line;
	}
	// TXTWIND.PAS TextWindowDrawLine: text starts after the first ';'. With
	// no ';' Pascal's Pos is 0, so the whole line shows, marker included.
	const int32 Semicolon = Raw.Find(TEXT(";"));
	switch (Raw[0])
	{
	case TEXT('!'):
		Line.bHyperlink = true;
		Line.bBold = true;
		Line.Text = Raw.Mid(Semicolon + 1);
		// TextWindowSelect: the label is everything after '!' up to the ';'.
		Line.Label = Semicolon >= 0 ? Raw.Mid(1, Semicolon - 1) : Raw.Mid(1);
		break;
	case TEXT(':'):
		Line.bBold = true;
		Line.Text = Raw.Mid(Semicolon + 1);
		break;
	case TEXT('$'):
		Line.bCentered = true;
		Line.bBold = true;
		Line.Text = Raw.Mid(1);
		break;
	default:
		break;
	}
	return Line;
}

bool FZztScrollQueue::Offer(const FZztProtocolEvent& Event, int32 MyStatId)
{
	if (Event.Type != TEXT("scroll"))
	{
		return false;
	}
	if (Event.PlayerStatId >= 0 && MyStatId >= 0 && Event.PlayerStatId != MyStatId)
	{
		return false; // somebody else's touch
	}
	FZztScroll& Scroll = Queue.AddDefaulted_GetRef();
	Scroll.StatId = Event.StatId;
	Scroll.PlayerStatId = Event.PlayerStatId;
	Scroll.Title = Event.Title.IsEmpty() ? FString(TEXT("Interaction")) : Event.Title;
	for (const FString& Raw : Event.Lines)
	{
		Scroll.Lines.Add(FZztScrollLine::Parse(Raw));
	}
	Scroll.RawLines = Event.Lines;
	return true;
}

void FZztScrollQueue::OfferWindow(const FString& Title, const TArray<FString>& Lines, bool bViewingFile)
{
	// openWindow no-ops on an empty list.
	if (Lines.Num() == 0)
	{
		return;
	}
	FZztScroll& Window = Queue.AddDefaulted_GetRef();
	Window.Title = Title;
	Window.RawLines = Lines;
	for (const FString& Raw : Lines)
	{
		Window.Lines.Add(FZztScrollLine::Parse(Raw));
	}
	Window.bViewingFile = bViewingFile;
}

void FZztScrollQueue::UpdateWindow(const FString& Title, const TArray<FString>& Lines)
{
	if (Queue.Num() > 0 && Queue[0].Title == Title && !Queue[0].OnSelect && Lines.Num() > 0)
	{
		FZztScroll& Window = Queue[0];
		Window.RawLines = Lines;
		Window.Lines.Reset();
		for (const FString& Raw : Lines)
		{
			Window.Lines.Add(FZztScrollLine::Parse(Raw));
		}
		Window.Cursor = Lines.Num() - 1;
		return;
	}
	OfferWindow(Title, Lines, true);
}

void FZztScrollQueue::RemoveWindow(const FString& Title)
{
	Queue.RemoveAll([&Title](const FZztScroll& S) { return S.Title == Title && S.StatId < 0 && !S.OnSelect; });
}

void FZztScrollQueue::OfferSelectList(const FString& Title, const TArray<FString>& Entries, TFunction<void(const FString&)> OnPick,
	const TArray<FString>& Header)
{
	if (Entries.Num() == 0)
	{
		return;
	}
	TArray<FString> Lines = Header;
	for (const FString& Entry : Entries)
	{
		Lines.Add(FString::Printf(TEXT("!%s;%s"), *Entry, *Entry));
	}
	// The picker opens in front of anything queued: it is the answer to the
	// key the player just pressed.
	FZztScroll Window;
	Window.Title = Title;
	Window.RawLines = Lines;
	for (const FString& Raw : Lines)
	{
		Window.Lines.Add(FZztScrollLine::Parse(Raw));
	}
	Window.Cursor = Header.Num();
	Window.OnSelect = MoveTemp(OnPick);
	Window.bRequireSelection = Header.Num() > 0;
	Queue.Insert(MoveTemp(Window), 0);
}

void FZztScrollQueue::OfferLines(const FString& Title, const TArray<FString>& Lines, int32 Cursor, TFunction<void(const FString&)> OnPick)
{
	FZztScroll Window;
	Window.Title = Title;
	Window.RawLines = Lines;
	for (const FString& Raw : Lines)
	{
		Window.Lines.Add(FZztScrollLine::Parse(Raw));
	}
	Window.Cursor = FMath::Clamp(Cursor, 0, FMath::Max(0, Lines.Num() - 1));
	Window.OnSelect = MoveTemp(OnPick);
	Window.bRequireSelection = true;
	Window.bLinksOnly = true;
	Queue.Insert(MoveTemp(Window), 0);
}

void FZztScrollQueue::MoveCursor(int32 Delta)
{
	if (Queue.Num() == 0)
	{
		return;
	}
	FZztScroll& Scroll = Queue[0];
	Scroll.bMoved = true;
	if (Scroll.bLinksOnly)
	{
		const int32 Step = Delta > 0 ? 1 : -1;
		for (int32 Left = FMath::Abs(Delta); Left > 0; --Left)
		{
			int32 Next = Scroll.Cursor + Step;
			while (Scroll.Lines.IsValidIndex(Next) && !Scroll.Lines[Next].bHyperlink)
			{
				Next += Step;
			}
			if (!Scroll.Lines.IsValidIndex(Next))
			{
				break;
			}
			Scroll.Cursor = Next;
		}
		return;
	}
	Scroll.Cursor = FMath::Clamp(Scroll.Cursor + Delta, 0, FMath::Max(0, Scroll.Lines.Num() - 1));
}

FZztScrollReply FZztScrollQueue::Choose()
{
	const FZztScroll* Scroll = Current();
	if (!Scroll)
	{
		return FZztScrollReply();
	}
	if (Scroll->OnSelect)
	{
		// A local picker: a link hands its label back here; anything else
		// closes, unless the picker needs an answer.
		const bool bOnLink = Scroll->Lines.IsValidIndex(Scroll->Cursor) && Scroll->Lines[Scroll->Cursor].bHyperlink;
		if (!bOnLink)
		{
			if (!Scroll->bRequireSelection)
			{
				Queue.RemoveAt(0);
			}
			return FZztScrollReply();
		}
		const FString Label = Scroll->Lines[Scroll->Cursor].Label;
		TFunction<void(const FString&)> Pick = Scroll->OnSelect;
		Queue.RemoveAt(0);
		Pick(Label);
		return FZztScrollReply();
	}
	FString Label;
	if (Scroll->Lines.IsValidIndex(Scroll->Cursor) && Scroll->Lines[Scroll->Cursor].bHyperlink)
	{
		Label = Scroll->Lines[Scroll->Cursor].Label;
		// "!-FILE;text" opens a help file in vanilla (TextWindowSelect), which
		// this client does not show yet; it closes like a plain dismiss.
		if (Label.StartsWith(TEXT("-")))
		{
			Label.Reset();
		}
	}
	return Close(Label);
}

FZztScrollReply FZztScrollQueue::Cancel()
{
	return Close(FString());
}

FZztScrollReply FZztScrollQueue::Close(const FString& Label)
{
	FZztScrollReply Reply;
	if (Queue.Num() == 0)
	{
		return Reply;
	}
	Reply.StatId = Queue[0].StatId;
	Reply.Label = Label;
	Queue.RemoveAt(0);
	return Reply;
}
