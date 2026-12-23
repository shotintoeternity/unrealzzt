// Typed characters for the chat window. Key bindings carry key codes, not the
// character a key makes (case, shift, punctuation, keyboard layout), so while
// the chat window is open this Slate input preprocessor hands each typed
// character to the game mode, as the browser reads event.key.
#pragma once

#include "CoreMinimal.h"
#include "Framework/Application/IInputProcessor.h"

class AZztGameMode;

class FZztCharInput : public IInputProcessor
{
public:
	explicit FZztCharInput(AZztGameMode* InMode) : Mode(InMode) {}

	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyCharEvent(FSlateApplication& SlateApp, const FCharacterEvent& InCharacterEvent) override;
	virtual const TCHAR* GetDebugName() const override { return TEXT("ZztCharInput"); }

private:
	TWeakObjectPtr<AZztGameMode> Mode;
};
