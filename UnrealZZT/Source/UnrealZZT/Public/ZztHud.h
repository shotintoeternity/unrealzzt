// Paints the 80x25 text screen over the game, as zztmmo's browser client
// paints its canvas over the 3D view: in classic the whole screen, board
// included; in the world the board columns are left clear so the scene shows
// through, and the sidebar and any text window are drawn on top. Every cell is
// its background color with the glyph from the 8x14 EGA atlas in its
// foreground color, stretched to the window as the browser scales 640x350.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ZztTextScreen.h"
#include "ZztHud.generated.h"

UCLASS()
class UNREALZZT_API AZztHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	FZztTextScreen Screen;
};
