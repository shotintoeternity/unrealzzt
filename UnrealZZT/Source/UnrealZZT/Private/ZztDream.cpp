#include "ZztDream.h"

#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

bool ZztDream::ParseJob(const FString& Json, FZztGenerationJob& Out)
{
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		return false;
	}
	Root->TryGetStringField(TEXT("status"), Out.Status);
	Root->TryGetStringField(TEXT("world"), Out.World);
	Root->TryGetStringField(TEXT("error"), Out.Error);
	Root->TryGetBoolField(TEXT("retryable"), Out.bRetryable);
	Root->TryGetStringField(TEXT("failedBoard"), Out.FailedBoard);
	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
	if (Root->TryGetArrayField(TEXT("stubbedBoards"), Values))
	{
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			Out.StubbedBoards.Add(V->AsString());
		}
	}
	if (Root->TryGetArrayField(TEXT("progress"), Values))
	{
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			if (!V->TryGetObject(Obj))
			{
				continue;
			}
			FZztGenerationProgress P;
			(*Obj)->TryGetStringField(TEXT("stage"), P.Stage);
			(*Obj)->TryGetStringField(TEXT("board"), P.Board);
			(*Obj)->TryGetNumberField(TEXT("index"), P.Index);
			(*Obj)->TryGetNumberField(TEXT("total"), P.Total);
			(*Obj)->TryGetNumberField(TEXT("attempt"), P.Attempt);
			(*Obj)->TryGetNumberField(TEXT("maxAttempts"), P.MaxAttempts);
			(*Obj)->TryGetStringField(TEXT("detail"), P.Detail);
			Out.Progress.Add(MoveTemp(P));
		}
	}
	return true;
}

namespace
{
	// One logical step can arrive as two wire events (generation.go announces
	// painting and planning twice); collapse consecutive events with the same
	// stage, board and attempt, keeping whichever carries "N of M".
	TArray<FZztGenerationProgress> Dedupe(const TArray<FZztGenerationProgress>& Progress)
	{
		TArray<FZztGenerationProgress> Out;
		for (const FZztGenerationProgress& Event : Progress)
		{
			if (Out.Num() > 0)
			{
				FZztGenerationProgress& Prev = Out.Last();
				if (Prev.Stage == Event.Stage && Prev.Board == Event.Board && Prev.Attempt == Event.Attempt)
				{
					if (Prev.Index == 0 && Event.Index != 0)
					{
						Prev.Index = Event.Index;
						Prev.Total = Event.Total;
					}
					continue;
				}
			}
			Out.Add(Event);
		}
		return Out;
	}

	FString Clamp(const FString& Line)
	{
		// Three periods: CP437 has no ellipsis glyph.
		if (Line.Len() <= ZztDream::ProgressLineWidth)
		{
			return Line;
		}
		return Line.Left(ZztDream::ProgressLineWidth - 3) + TEXT("...");
	}
}

TArray<FString> ZztDream::GenerationLines(const TArray<FZztGenerationProgress>& Progress)
{
	if (Progress.Num() == 0)
	{
		return {FString(), TEXT("$Imagining the world..."), FString()};
	}
	TMap<FString, TPair<int32, int32>> Locations;
	TArray<FString> Lines;
	for (const FZztGenerationProgress& E : Dedupe(Progress))
	{
		const int32 Max = E.MaxAttempts != 0 ? E.MaxAttempts : 3;
		FString Line;
		if (E.Stage == TEXT("painting") && !E.Board.IsEmpty() && E.Index != 0 && E.Total != 0)
		{
			Locations.Add(E.Board, TPair<int32, int32>(E.Index, E.Total));
		}
		if (E.Stage == TEXT("painting"))
		{
			const TPair<int32, int32>* Place = E.Board.IsEmpty() ? nullptr : Locations.Find(E.Board);
			const FString Name = E.Board.IsEmpty() ? FString(TEXT("board")) : E.Board;
			const FString Prefix = Place ? FString::Printf(TEXT("Painting board %d of %d: %s"), Place->Key, Place->Value, *Name)
				: FString::Printf(TEXT("Painting board: %s"), *Name);
			Line = E.Attempt > 1 ? FString::Printf(TEXT("%s (attempt %d of %d)"), *Prefix, E.Attempt, Max) : Prefix;
		}
		else if (E.Stage == TEXT("repairing"))
		{
			Line = FString::Printf(TEXT("Repairing %s: attempt %d of %d"), E.Board.IsEmpty() ? TEXT("board") : *E.Board, E.Attempt != 0 ? E.Attempt : 1, Max);
		}
		else if (E.Stage == TEXT("repairing-plan"))
		{
			Line = FString::Printf(TEXT("Repairing the plan: attempt %d of %d"), E.Attempt != 0 ? E.Attempt : 1, Max);
		}
		else if (E.Stage == TEXT("salvaging"))
		{
			Line = E.Board.IsEmpty() ? FString(TEXT("Some rooms would not form...")) : TEXT("Lost board: ") + E.Board;
		}
		else if (E.Stage == TEXT("naming"))
		{
			Line = E.Detail.IsEmpty() ? FString(TEXT("Naming the world...")) : TEXT("Your world is called ") + E.Detail;
		}
		else if (E.Stage == TEXT("planning"))
		{
			Line = TEXT("Imagining the world...");
		}
		else if (E.Stage == TEXT("validating"))
		{
			Line = TEXT("Checking every board...");
		}
		else if (E.Stage == TEXT("persisting"))
		{
			Line = TEXT("Saving the new world...");
		}
		else
		{
			Line = E.Detail.IsEmpty() ? E.Stage : E.Detail;
		}
		Lines.Add(Line);
	}
	TArray<FString> Out;
	for (int32 I = FMath::Max(0, Lines.Num() - 10); I < Lines.Num(); ++I)
	{
		Out.Add(Clamp(Lines[I]));
	}
	return Out;
}

FString ZztDream::SalvagedBoards(const FZztGenerationJob& Job)
{
	if (!Job.bRetryable || Job.StubbedBoards.Num() == 0)
	{
		return FString();
	}
	return Job.FailedBoard.IsEmpty() ? FString::Join(Job.StubbedBoards, TEXT(", ")) : Job.FailedBoard;
}
