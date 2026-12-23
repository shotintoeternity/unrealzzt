// Typed characters for the chat window and popup prompts. Key bindings carry
// key codes, not the character a key makes (case, shift, punctuation, the
// keyboard's layout), so the viewport's character input is handed to the game
// mode while one of those is open, as the browser reads event.key. Set as the
// engine's GameViewportClientClassName in Config/DefaultEngine.ini.
#pragma once

#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "ZztGameViewportClient.generated.h"

UCLASS()
class UNREALZZT_API UZztGameViewportClient : public UGameViewportClient
{
	GENERATED_BODY()

public:
	virtual bool InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character) override;
};
