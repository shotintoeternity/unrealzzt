// "Dream a world": the generation job's wire shapes and its progress copy,
// ported from zztmmo's dream.ts. The server plans and paints the world; the
// client only starts the job, polls it, and says what it is doing.
#pragma once

#include "CoreMinimal.h"

struct FZztGenerationProgress
{
	FString Stage;
	FString Board;
	int32 Index = 0;
	int32 Total = 0;
	int32 Attempt = 0;
	int32 MaxAttempts = 0;
	FString Detail;
};

struct FZztGenerationJob
{
	FString Status; // running, complete or failed
	FString World;
	FString Error;
	bool bRetryable = false;
	FString FailedBoard;
	TArray<FString> StubbedBoards;
	TArray<FZztGenerationProgress> Progress;
};

namespace ZztDream
{
	// The text window's inner span less the margins (TEXT_WINDOW_WIDTH - 8).
	constexpr int32 ProgressLineWidth = 42;
	constexpr int32 MaxPremise = 480;

	UNREALZZT_API bool ParseJob(const FString& Json, FZztGenerationJob& Out);
	// generationLines: the last ten steps, twins collapsed, clamped to the window.
	UNREALZZT_API TArray<FString> GenerationLines(const TArray<FZztGenerationProgress>& Progress);
	// salvagedBoards: the rooms a completed dream lost, or empty.
	UNREALZZT_API FString SalvagedBoards(const FZztGenerationJob& Job);
}
