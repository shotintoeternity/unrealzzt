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
	// The board editor takes every key while it is up, the repeats too, so
	// none of them reaches the play bindings.
	virtual bool InputKey(const FInputKeyEventArgs& EventArgs) override;
	// While the left button is held in the editor, the cell under the mouse
	// is drawn on as it moves.
	virtual void Tick(float DeltaTime) override;
	// The game is shown as the DOS screen is: 640x350 at a whole multiple,
	// centred, with black round it, so every glyph pixel is the same number
	// of screen pixels and the dither characters keep their exact pattern.
	virtual void Draw(FViewport* InViewport, FCanvas* SceneCanvas) override;

	// Where the screen sits in a viewport of this size.
	static FIntRect ScreenRect(FIntPoint ViewportSize);

private:
	// What was open when the last key went down. A key that opened a
	// prompt or menu also arrives as a character, which is not the new
	// window's to read.
	uint32 WindowsBeforeKey = 0;
	bool bEditorMouseDown = false;
	// The text-screen cell under the mouse, or false when it is off screen.
	bool MouseCell(FViewport* Port, int32& OutX, int32& OutY) const;
};
