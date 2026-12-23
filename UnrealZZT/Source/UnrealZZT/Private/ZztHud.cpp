#include "ZztHud.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "ZztGameMode.h"
#include "ZztPawn.h"
#include "ZztScroll.h"
#include "ZztView3D.h"

namespace
{
	// palette.ts: the sixteen EGA colors, in DOS attribute order.
	const FColor Ega[16] = {
		FColor(0x00, 0x00, 0x00), FColor(0x00, 0x00, 0xAA), FColor(0x00, 0xAA, 0x00), FColor(0x00, 0xAA, 0xAA),
		FColor(0xAA, 0x00, 0x00), FColor(0xAA, 0x00, 0xAA), FColor(0xAA, 0x55, 0x00), FColor(0xAA, 0xAA, 0xAA),
		FColor(0x55, 0x55, 0x55), FColor(0x55, 0x55, 0xFF), FColor(0x55, 0xFF, 0x55), FColor(0x55, 0xFF, 0xFF),
		FColor(0xFF, 0x55, 0x55), FColor(0xFF, 0x55, 0xFF), FColor(0xFF, 0xFF, 0x55), FColor(0xFF, 0xFF, 0xFF),
	};
}

void AZztHud::DrawHUD()
{
	Super::DrawHUD();

	const AZztGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AZztGameMode>() : nullptr;
	const AZztPawn* Pawn = Cast<AZztPawn>(GetOwningPawn());
	AZztView3D* View = Mode ? Mode->GetView() : nullptr;
	UTexture2D* Atlas = View ? View->GetAtlas() : nullptr;
	if (!Canvas || !Mode || !Pawn || !View || !Atlas)
	{
		return;
	}

	const FZztCameraRig& Rig = Pawn->GetRig();
	const bool bInWorld = Rig.Mode == EZztViewMode::World;

	Screen.Clear();
	if (!bInWorld)
	{
		// The classic view is the text screen itself: the board as ZZT drew it.
		const FZztBoardModel& Model = View->GetModel();
		for (int32 Y = 0; Y < FZztTextScreen::Rows; ++Y)
		{
			for (int32 X = 0; X < FZztTextScreen::BoardCols; ++X)
			{
				const FZztCell& Cell = Model.CellAt(X, Y);
				Screen.Set(X, Y, Cell.Ch, Cell.Color);
			}
		}
	}
	Screen.DrawSidebar();
	if (const FZztHud* Hud = Mode->GetHud())
	{
		Screen.UpdateSidebar(*Hud);
	}
	Screen.DrawView3DRows(bInWorld, Pawn->AtEyeLevel(), Rig.Facing);
	if (const FZztScroll* Scroll = Mode->GetScrolls().Current())
	{
		Screen.DrawTextWindow(Scroll->Title, Scroll->RawLines, Scroll->Cursor + 1);
	}

	FTextureResource* AtlasResource = Atlas->GetResource();
	if (!AtlasResource)
	{
		return;
	}
	const float CellW = Canvas->ClipX / FZztTextScreen::Cols;
	const float CellH = Canvas->ClipY / FZztTextScreen::Rows;
	for (int32 Y = 0; Y < FZztTextScreen::Rows; ++Y)
	{
		const float Y0 = FMath::FloorToFloat(Y * CellH);
		const float Y1 = FMath::FloorToFloat((Y + 1) * CellH);
		for (int32 X = 0; X < FZztTextScreen::Cols; ++X)
		{
			const FZztScreenCell& Cell = Screen.At(X, Y);
			if (!Cell.bSet)
			{
				continue;
			}
			const float X0 = FMath::FloorToFloat(X * CellW);
			const float X1 = FMath::FloorToFloat((X + 1) * CellW);
			DrawRect(FLinearColor(Ega[(Cell.Color >> 4) & 0x0F]), X0, Y0, X1 - X0, Y1 - Y0);
			// The glyph's cell of the 32x8 atlas, white ink tinted to the
			// foreground.
			const FVector2D UV0((Cell.Ch % 32) / 32.f, (Cell.Ch / 32) / 8.f);
			const FVector2D UV1(UV0.X + 1.f / 32.f, UV0.Y + 1.f / 8.f);
			FCanvasTileItem Glyph(FVector2D(X0, Y0), AtlasResource, FVector2D(X1 - X0, Y1 - Y0), UV0, UV1, FLinearColor(Ega[Cell.Color & 0x0F]));
			Glyph.BlendMode = SE_BLEND_Translucent;
			Canvas->DrawItem(Glyph);
		}
	}
}
