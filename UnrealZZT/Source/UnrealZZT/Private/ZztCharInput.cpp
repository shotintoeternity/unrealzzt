#include "ZztCharInput.h"

#include "Input/Events.h"
#include "ZztGameMode.h"

bool FZztCharInput::HandleKeyCharEvent(FSlateApplication& SlateApp, const FCharacterEvent& InCharacterEvent)
{
	AZztGameMode* Game = Mode.Get();
	if (!Game)
	{
		return false;
	}
	if (Game->GetPrompt() == EZztPrompt::Chat)
	{
		Game->ChatChar(InCharacterEvent.GetCharacter());
		return true;
	}
	if (Game->GetPrompt() == EZztPrompt::PopupEntry)
	{
		Game->PopupChar(InCharacterEvent.GetCharacter());
		return true;
	}
	return false;
}
