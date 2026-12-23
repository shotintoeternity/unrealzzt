#include "ZztCharInput.h"

#include "Input/Events.h"
#include "ZztGameMode.h"

bool FZztCharInput::HandleKeyCharEvent(FSlateApplication& SlateApp, const FCharacterEvent& InCharacterEvent)
{
	AZztGameMode* Game = Mode.Get();
	if (!Game || Game->GetPrompt() != EZztPrompt::Chat)
	{
		return false;
	}
	Game->ChatChar(InCharacterEvent.GetCharacter());
	return true;
}
