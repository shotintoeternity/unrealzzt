#include "ZztGameViewportClient.h"

#include "Engine/World.h"
#include "ZztGameMode.h"

bool UZztGameViewportClient::InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character)
{
	UWorld* World = GetWorld();
	AZztGameMode* Mode = World ? World->GetAuthGameMode<AZztGameMode>() : nullptr;
	if (Mode)
	{
		if (Mode->GetPrompt() == EZztPrompt::Chat)
		{
			Mode->ChatChar(Character);
			return true;
		}
		if (Mode->GetPrompt() == EZztPrompt::Dream)
		{
			Mode->DreamChar(Character);
			return true;
		}
		if (Mode->GetPrompt() == EZztPrompt::ColorPicker)
		{
			Mode->ColorPickerChar(Character);
			return true;
		}
		if (Mode->GetPrompt() == EZztPrompt::WorldSearch)
		{
			Mode->WorldSearchChar(Character);
			return true;
		}
		if (Mode->GetPrompt() == EZztPrompt::PopupEntry)
		{
			Mode->PopupChar(Character);
			return true;
		}
	}
	return Super::InputChar(InViewport, ControllerId, Character);
}
