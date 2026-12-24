#include "ZztTitle.h"

#include "ZztWorldSearch.h"

#include "Dom/JsonObject.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

void UZztTitle::Init(const FString& InHttpBase)
{
	HttpBase = InHttpBase;
}

void UZztTitle::Show(const FString& InWorld)
{
	Stop();
	World = InWorld;
	FMemory::Memzero(Ch);
	FMemory::Memzero(Color);
	const int32 MyEpoch = ++Epoch;
	TWeakObjectPtr<UZztTitle> WeakThis(this);
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(HttpBase + TEXT("/api/title?world=") + FGenericPlatformHttp::UrlEncode(InWorld));
	Request->SetVerb(TEXT("GET"));
	Request->OnProcessRequestComplete().BindLambda([WeakThis, MyEpoch](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
	{
		UZztTitle* Self = WeakThis.Get();
		if (!Self || Self->Epoch != MyEpoch || !bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			return;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			return;
		}
		// showTitle adopts the filename the server answers with.
		FString Filename;
		if (Root->TryGetStringField(TEXT("filename"), Filename) && !Filename.IsEmpty())
		{
			Self->World = Filename;
		}
		const TArray<TSharedPtr<FJsonValue>>* Screen = nullptr;
		if (Root->TryGetArrayField(TEXT("screen"), Screen))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Screen)
			{
				const TSharedPtr<FJsonObject>* Cell = nullptr;
				if (!Value->TryGetObject(Cell))
				{
					continue;
				}
				const int32 X = (*Cell)->GetIntegerField(TEXT("x"));
				const int32 Y = (*Cell)->GetIntegerField(TEXT("y"));
				if (X >= 0 && X < BoardCols && Y >= 0 && Y < Rows)
				{
					Self->Ch[Y * BoardCols + X] = static_cast<uint8>((*Cell)->GetIntegerField(TEXT("ch")) & 0xFF);
					Self->Color[Y * BoardCols + X] = static_cast<uint8>((*Cell)->GetIntegerField(TEXT("color")) & 0xFF);
				}
			}
		}
		Self->OpenStream();
	});
	Request->ProcessRequest();

	// The occupancy rows read the world list, as the title does on arrival.
	FetchWorlds([WeakThis](bool bOk, const TArray<FZztWorldEntry>& Worlds)
	{
		if (UZztTitle* Self = WeakThis.Get(); Self && bOk)
		{
			Self->Occupancy = 0;
			Self->EditorOccupancy = 0;
			for (const FZztWorldEntry& Entry : Worlds)
			{
				Self->Occupancy += Entry.Players;
				Self->EditorOccupancy += Entry.Editors;
			}
		}
	});
}

void UZztTitle::OpenStream()
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(HttpBase + TEXT("/api/title/stream?world=") + FGenericPlatformHttp::UrlEncode(World));
	Request->SetVerb(TEXT("GET"));
	Request->SetHeader(TEXT("Accept"), TEXT("text/event-stream"));
	// The stream is open for as long as the title is up.
	Request->SetTimeout(0.f);
	Request->SetActivityTimeout(0.f);
	TSharedRef<FString, ESPMode::ThreadSafe> Sink = Incoming;
	FCriticalSection* SinkLock = &Lock;
	TWeakObjectPtr<UZztTitle> WeakThis(this);
	Request->SetResponseBodyReceiveStreamDelegateV2(FHttpRequestStreamDelegateV2::CreateLambda([Sink, SinkLock, WeakThis](void* Ptr, int64& Length)
	{
		if (!WeakThis.IsValid(false, true))
		{
			Length = 0;
			return;
		}
		const FUTF8ToTCHAR Text(static_cast<const ANSICHAR*>(Ptr), static_cast<int32>(Length));
		FScopeLock Guard(SinkLock);
		Sink->Append(Text.Get(), Text.Length());
	}));
	Request->ProcessRequest();
	Stream = Request;
}

void UZztTitle::Stop()
{
	++Epoch;
	if (Stream.IsValid())
	{
		Stream->OnProcessRequestComplete().Unbind();
		Stream->CancelRequest();
		Stream.Reset();
	}
	FScopeLock Guard(&Lock);
	Incoming->Reset();
	Buffer.Reset();
}

void UZztTitle::Pump()
{
	{
		FScopeLock Guard(&Lock);
		if (Incoming->IsEmpty())
		{
			return;
		}
		Buffer += *Incoming;
		Incoming->Reset();
	}
	for (const FString& Data : TakeEvents(Buffer))
	{
		ApplyCells(Data);
	}
}

TArray<FString> UZztTitle::TakeEvents(FString& InOut)
{
	TArray<FString> Events;
	InOut.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
	int32 End;
	while ((End = InOut.Find(TEXT("\n\n"))) != INDEX_NONE)
	{
		const FString Block = InOut.Left(End);
		InOut.RightChopInline(End + 2);
		FString Data;
		TArray<FString> Lines;
		Block.ParseIntoArray(Lines, TEXT("\n"), false);
		for (const FString& Line : Lines)
		{
			if (Line.StartsWith(TEXT("data:")))
			{
				if (!Data.IsEmpty())
				{
					Data += TEXT("\n");
				}
				Data += Line.Mid(5).TrimStart();
			}
		}
		if (!Data.IsEmpty())
		{
			Events.Add(Data);
		}
	}
	return Events;
}

void UZztTitle::ApplyCells(const FString& JsonArray)
{
	TArray<TSharedPtr<FJsonValue>> Cells;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonArray);
	if (!FJsonSerializer::Deserialize(Reader, Cells))
	{
		return;
	}
	for (const TSharedPtr<FJsonValue>& Value : Cells)
	{
		const TSharedPtr<FJsonObject>* Cell = nullptr;
		if (!Value->TryGetObject(Cell))
		{
			continue;
		}
		const int32 X = (*Cell)->GetIntegerField(TEXT("x"));
		const int32 Y = (*Cell)->GetIntegerField(TEXT("y"));
		if (X >= 0 && X < BoardCols && Y >= 0 && Y < Rows)
		{
			Ch[Y * BoardCols + X] = static_cast<uint8>((*Cell)->GetIntegerField(TEXT("ch")) & 0xFF);
			Color[Y * BoardCols + X] = static_cast<uint8>((*Cell)->GetIntegerField(TEXT("color")) & 0xFF);
		}
	}
}

TArray<FZztWorldEntry> UZztTitle::ParseWorlds(const FString& Json)
{
	TArray<FZztWorldEntry> Out;
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return Out;
	}
	const TArray<TSharedPtr<FJsonValue>>* Worlds = nullptr;
	if (!Root->TryGetArrayField(TEXT("worlds"), Worlds))
	{
		return Out;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Worlds)
	{
		FZztWorldEntry Entry;
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (Value->TryGetObject(Object))
		{
			// world_list.ts normalizeWorldEntries.
			(*Object)->TryGetStringField(TEXT("world"), Entry.World);
			if (!(*Object)->TryGetStringField(TEXT("id"), Entry.Id) || Entry.Id.IsEmpty())
			{
				Entry.Id = Entry.World;
			}
			(*Object)->TryGetStringField(TEXT("kind"), Entry.Kind);
			if (!(*Object)->TryGetStringField(TEXT("title"), Entry.Title) || Entry.Title.IsEmpty())
			{
				Entry.Title = Entry.World;
			}
			if (!(*Object)->TryGetStringField(TEXT("author"), Entry.Author) || Entry.Author.IsEmpty())
			{
				Entry.Author = TEXT("Unknown");
			}
			(*Object)->TryGetStringField(TEXT("created"), Entry.Created);
			(*Object)->TryGetNumberField(TEXT("players"), Entry.Players);
			(*Object)->TryGetNumberField(TEXT("editors"), Entry.Editors);
			(*Object)->TryGetNumberField(TEXT("playCount"), Entry.PlayCount);
		}
		else
		{
			// An older server's bare "NAME (n players)" strings.
			FString Name = Value->AsString();
			int32 Paren = Name.Find(TEXT(" ("));
			if (Paren != INDEX_NONE)
			{
				Name.LeftInline(Paren);
			}
			Entry.World = Name;
			Entry.Id = Name;
			Entry.Title = Name;
			Entry.Author = TEXT("Unknown");
		}
		if (!Entry.World.IsEmpty())
		{
			Out.Add(Entry);
		}
	}
	return Out;
}

void UZztTitle::FetchWorlds(TFunction<void(bool, const TArray<FZztWorldEntry>&)> OnDone)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(HttpBase + TEXT("/api/worlds"));
	Request->SetVerb(TEXT("GET"));
	TWeakObjectPtr<UZztTitle> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda([WeakThis, OnDone](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
	{
		if (!WeakThis.IsValid())
		{
			return;
		}
		// fetchWorldList: a reply that is not OK is a failure, not an empty list.
		if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			OnDone(false, TArray<FZztWorldEntry>());
			return;
		}
		OnDone(true, ParseWorlds(Response->GetContentAsString()));
	});
	Request->ProcessRequest();
}

TArray<FZztWorldShelf> UZztTitle::ParseShelves(const FString& Json)
{
	// world_list.ts normalizeWorldShelves: a shelf needs an id, a title and a world.
	TArray<FZztWorldShelf> Out;
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	const TArray<TSharedPtr<FJsonValue>>* Shelves = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->TryGetArrayField(TEXT("shelves"), Shelves))
	{
		return Out;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Shelves)
	{
		const TSharedPtr<FJsonObject>* Object = nullptr;
		if (!Value->TryGetObject(Object))
		{
			continue;
		}
		FZztWorldShelf Shelf;
		(*Object)->TryGetStringField(TEXT("id"), Shelf.Id);
		(*Object)->TryGetStringField(TEXT("title"), Shelf.Title);
		const TArray<TSharedPtr<FJsonValue>>* Worlds = nullptr;
		if ((*Object)->TryGetArrayField(TEXT("worlds"), Worlds))
		{
			for (const TSharedPtr<FJsonValue>& W : *Worlds)
			{
				FString Name;
				if (W->TryGetString(Name))
				{
					Shelf.Worlds.Add(Name);
				}
			}
		}
		if (!Shelf.Id.IsEmpty() && !Shelf.Title.IsEmpty() && Shelf.Worlds.Num() > 0)
		{
			Out.Add(MoveTemp(Shelf));
		}
	}
	return Out;
}

void UZztTitle::FetchWorldList(TFunction<void(bool, const TArray<FZztWorldEntry>&, const TArray<FZztWorldShelf>&)> OnDone)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(HttpBase + TEXT("/api/worlds"));
	Request->SetVerb(TEXT("GET"));
	TWeakObjectPtr<UZztTitle> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda([WeakThis, OnDone](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
	{
		if (!WeakThis.IsValid())
		{
			return;
		}
		if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			OnDone(false, TArray<FZztWorldEntry>(), TArray<FZztWorldShelf>());
			return;
		}
		const FString Body = Response->GetContentAsString();
		OnDone(true, ParseWorlds(Body), ParseShelves(Body));
	});
	Request->ProcessRequest();
}

void UZztTitle::FetchLines(const FString& Path, TFunction<void(bool, const FString&, const TArray<FString>&)> OnDone)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(HttpBase + Path);
	Request->SetVerb(TEXT("GET"));
	TWeakObjectPtr<UZztTitle> WeakThis(this);
	Request->OnProcessRequestComplete().BindLambda([WeakThis, OnDone](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
	{
		if (!WeakThis.IsValid())
		{
			return;
		}
		TArray<FString> Lines;
		FString Title;
		if (!bOk || !Response.IsValid() || Response->GetResponseCode() != 200)
		{
			OnDone(false, Title, Lines);
			return;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Response->GetContentAsString());
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			OnDone(false, Title, Lines);
			return;
		}
		Root->TryGetStringField(TEXT("title"), Title);
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Root->TryGetArrayField(TEXT("lines"), Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				Lines.Add(Value->AsString());
			}
		}
		OnDone(true, Title, Lines);
	});
	Request->ProcessRequest();
}

void UZztTitle::Request(const FString& Verb, const FString& Path, const FString& JsonBody, TFunction<void(int32, const FString&)> OnDone)
{
	TSharedRef<IHttpRequest, ESPMode::ThreadSafe> Http = FHttpModule::Get().CreateRequest();
	Http->SetURL(HttpBase + Path);
	Http->SetVerb(Verb);
	if (!JsonBody.IsEmpty())
	{
		Http->SetHeader(TEXT("Content-Type"), TEXT("application/json"));
		Http->SetContentAsString(JsonBody);
	}
	TWeakObjectPtr<UZztTitle> WeakThis(this);
	Http->OnProcessRequestComplete().BindLambda([WeakThis, OnDone](FHttpRequestPtr, FHttpResponsePtr Response, bool bOk)
	{
		if (!WeakThis.IsValid())
		{
			return;
		}
		if (!bOk || !Response.IsValid())
		{
			OnDone(0, FString());
			return;
		}
		OnDone(Response->GetResponseCode(), Response->GetContentAsString());
	});
	Http->ProcessRequest();
}

void UZztTitle::BeginDestroy()
{
	Stop();
	Super::BeginDestroy();
}
