#include "ZztHud.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "ZztGameMode.h"
#include "ZztScroll.h"

namespace
{
	// DOS colors of TXTWIND.PAS: $1E body, $1F headings, $1D hyperlink
	// arrow, $1C the cursor arrows, all on blue.
	const FLinearColor WindowBlue(FColor(0x00, 0x00, 0xAA));
	const FLinearColor BodyYellow(FColor(0xFF, 0xFF, 0x55));
	const FLinearColor HeadingWhite(FColor(0xFF, 0xFF, 0xFF));
	const FLinearColor LinkMagenta(FColor(0xFF, 0x55, 0xFF));
	const FLinearColor CursorRed(FColor(0xFF, 0x55, 0x55));
}

void AZztHud::DrawHUD()
{
	Super::DrawHUD();

	const AZztGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AZztGameMode>() : nullptr;
	const FZztScroll* Scroll = Mode ? Mode->GetScrolls().Current() : nullptr;
	if (!Scroll || !Canvas || !GEngine)
	{
		return;
	}

	UFont* Font = GEngine->GetMediumFont();
	const float Scale = FMath::Max(1.f, Canvas->ClipY / 1080.f);
	float CharW = 0.f;
	float LineH = 0.f;
	GetTextSize(TEXT("M"), CharW, LineH, Font, Scale);
	LineH *= 1.15f;

	// About the vanilla window's shape: 50 columns of text, centered.
	const float W = FMath::Min(Canvas->ClipX * 0.9f, CharW * 56.f);
	const float H = Canvas->ClipY * 0.7f;
	const float X = (Canvas->ClipX - W) * 0.5f;
	const float Y = (Canvas->ClipY - H) * 0.5f;
	DrawRect(WindowBlue, X, Y, W, H);

	float TitleW = 0.f;
	float TitleH = 0.f;
	GetTextSize(Scroll->Title, TitleW, TitleH, Font, Scale);
	DrawText(Scroll->Title, HeadingWhite, X + (W - TitleW) * 0.5f, Y + LineH * 0.4f, Font, Scale);

	const float BodyTop = Y + LineH * 2.f;
	const float BodyBottom = Y + H - LineH * 2.f;
	const int32 Visible = FMath::Max(1, FMath::FloorToInt((BodyBottom - BodyTop) / LineH));
	// The cursor line sits mid-window, as in TextWindowDraw.
	const int32 First = Scroll->Cursor - Visible / 2;
	for (int32 Row = 0; Row < Visible; ++Row)
	{
		const int32 Index = First + Row;
		const float LineY = BodyTop + Row * LineH;
		if (Index == Scroll->Cursor)
		{
			DrawText(TEXT(">>"), CursorRed, X + CharW, LineY, Font, Scale);
			DrawText(TEXT("<<"), CursorRed, X + W - CharW * 3.f, LineY, Font, Scale);
		}
		if (!Scroll->Lines.IsValidIndex(Index))
		{
			continue;
		}
		const FZztScrollLine& Line = Scroll->Lines[Index];
		float TextX = X + CharW * 4.f;
		if (Line.bHyperlink)
		{
			DrawText(TEXT(">"), LinkMagenta, TextX + CharW * 2.f, LineY, Font, Scale);
			TextX += CharW * 5.f;
		}
		else if (Line.bCentered)
		{
			float LineW = 0.f;
			float Unused = 0.f;
			GetTextSize(Line.Text, LineW, Unused, Font, Scale);
			TextX = X + (W - LineW) * 0.5f;
		}
		DrawText(Line.Text, Line.bBold ? HeadingWhite : BodyYellow, TextX, LineY, Font, Scale);
	}

	const FString Hint = TEXT("Up/Down move   Enter select or close   Backspace close");
	float HintW = 0.f;
	float HintH = 0.f;
	GetTextSize(Hint, HintW, HintH, Font, Scale * 0.8f);
	DrawText(Hint, BodyYellow, X + (W - HintW) * 0.5f, Y + H - LineH * 1.3f, Font, Scale * 0.8f);
}
