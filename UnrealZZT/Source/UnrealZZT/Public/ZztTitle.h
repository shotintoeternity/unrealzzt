// The title screen's server side, as zztmmo's main.ts reaches it before any
// WebSocket exists: /api/title for board 0's first frame, /api/title/stream
// (Server-Sent Events) for its animation, /api/worlds for the picker, and
// the plain text windows (/api/help, /api/highscores).
#pragma once

#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"
#include "UObject/Object.h"
#include "ZztTitle.generated.h"

struct FZztWorldEntry
{
	FString World;
	FString Id;
	FString Kind; // classic, local or dreamed; empty from an older server
	FString Title;
	FString Author;
	FString Created;
	int32 Players = 0;
	int32 Editors = 0;
	int32 PlayCount = 0;
};

UCLASS()
class UNREALZZT_API UZztTitle : public UObject
{
	GENERATED_BODY()

public:
	static constexpr int32 BoardCols = 60;
	static constexpr int32 Rows = 25;

	void Init(const FString& InHttpBase);

	// Fetches World's title board and starts its animation stream.
	void Show(const FString& World);
	// Stops the stream; the title screen has been left.
	void Stop();

	// Applies cells the stream has delivered. Called every frame.
	void Pump();

	void FetchWorlds(TFunction<void(bool bOk, const TArray<FZztWorldEntry>& Worlds)> OnDone);
	// The list with the server's shelves (world_list.ts fetchWorldList).
	void FetchWorldList(TFunction<void(bool bOk, const TArray<FZztWorldEntry>& Worlds, const TArray<struct FZztWorldShelf>& Shelves)> OnDone);
	static TArray<struct FZztWorldShelf> ParseShelves(const FString& Json);
	// GETs a {title, lines} document, as main.ts fetchLines does.
	void FetchLines(const FString& Path, TFunction<void(bool bOk, const FString& Title, const TArray<FString>& Lines)> OnDone);

	// The world the title shows: its file name, as /api/title answers it.
	const FString& GetWorldName() const { return World; }
	uint8 ChAt(int32 X, int32 Y) const { return Ch[Y * BoardCols + X]; }
	uint8 ColorAt(int32 X, int32 Y) const { return Color[Y * BoardCols + X]; }

	int32 Occupancy = 0;
	int32 EditorOccupancy = 0;

	// A plain request: OnDone gets the status (0 when the server did not
	// answer) and the body.
	void Request(const FString& Verb, const FString& Path, const FString& JsonBody, TFunction<void(int32 Status, const FString& Body)> OnDone);

	static TArray<FZztWorldEntry> ParseWorlds(const FString& Json);
	// Splits complete "data: ..." events off Buffer, leaving any partial one.
	static TArray<FString> TakeEvents(FString& Buffer);

	virtual void BeginDestroy() override;

private:
	void ApplyCells(const FString& JsonArray);
	void OpenStream();

	FString HttpBase;
	FString World;
	uint8 Ch[BoardCols * Rows] = {};
	uint8 Color[BoardCols * Rows] = {};

	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Stream;
	int32 Epoch = 0;

	// The stream delegate runs on the HTTP thread; Pump reads on the game thread.
	FCriticalSection Lock;
	TSharedRef<FString, ESPMode::ThreadSafe> Incoming = MakeShared<FString, ESPMode::ThreadSafe>();
	FString Buffer;
};
