// Draws the open scroll over the game, in the text window's own colors:
// yellow on blue, white for headings and hyperlinks, the arrows marking the
// line Enter acts on. Gray-box quality; the real text UI comes later.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "ZztHud.generated.h"

UCLASS()
class UNREALZZT_API AZztHud : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;
};
