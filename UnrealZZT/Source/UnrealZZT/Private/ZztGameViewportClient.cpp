#include "ZztGameViewportClient.h"

#include "Engine/World.h"
#include "UnrealClient.h"
#include "ZztGameMode.h"
#include "ZztTextScreen.h"

namespace
{
	// The keys a text window reads (TXTWIND.PAS TextWindowSelect and the
	// scroll keys); the play bindings drive the window.
	bool IsScrollKey(const FKey& Key)
	{
		return Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::PageUp || Key == EKeys::PageDown
			|| Key == EKeys::Enter || Key == EKeys::Escape || Key == EKeys::LeftShift || Key == EKeys::RightShift
			|| Key == EKeys::SpaceBar || Key == EKeys::Home || Key == EKeys::End;
	}
}

bool UZztGameViewportClient::InputKey(const FInputKeyEventArgs& EventArgs)
{
	UWorld* World = GetWorld();
	AZztGameMode* Mode = World ? World->GetAuthGameMode<AZztGameMode>() : nullptr;
	if (Mode && EventArgs.Event == IE_Pressed && !EventArgs.Key.IsMouseButton())
	{
		WindowsBeforeKey = Mode->WindowState();
	}
	if (Mode && Mode->IsEditing() && EventArgs.Key == EKeys::LeftMouseButton)
	{
		// main.ts handlePointerDown: a press plots at the cell under it.
		if (EventArgs.Event == IE_Pressed)
		{
			int32 X = 0;
			int32 Y = 0;
			bEditorMouseDown = true;
			if (MouseCell(EventArgs.Viewport, X, Y))
			{
				Mode->EditorPointer(X, Y, false);
			}
		}
		else if (EventArgs.Event == IE_Released)
		{
			bEditorMouseDown = false;
			Mode->EditorPointerUp();
		}
		return true;
	}
	if (!Mode || !Mode->IsEditing() || EventArgs.Key.IsMouseButton() || EventArgs.Key.IsAxis1D() || EventArgs.Key.IsAxis2D())
	{
		return Super::InputKey(EventArgs);
	}
	const bool bDown = EventArgs.Event == IE_Pressed || EventArgs.Event == IE_Repeat;
	FViewport* Port = EventArgs.Viewport;
	const bool bShift = Port && (Port->KeyState(EKeys::LeftShift) || Port->KeyState(EKeys::RightShift));
	const bool bCtrl = Port && (Port->KeyState(EKeys::LeftControl) || Port->KeyState(EKeys::RightControl));
	if (Mode->IsEditorWindowOpen())
	{
		if (bDown)
		{
			Mode->EditorKey(EventArgs.Key, EventArgs.Event == IE_Repeat, bShift, bCtrl);
		}
		return true;
	}
	if (Mode->IsPromptOpen())
	{
		if (EventArgs.Event == IE_Pressed)
		{
			Mode->PromptKey(EventArgs.Key);
		}
		return true;
	}
	if (Mode->IsScrollOpen())
	{
		return IsScrollKey(EventArgs.Key) ? Super::InputKey(EventArgs) : true;
	}
	if (bDown)
	{
		Mode->EditorKey(EventArgs.Key, EventArgs.Event == IE_Repeat, bShift, bCtrl);
	}
	return true;
}

bool UZztGameViewportClient::MouseCell(FViewport* Port, int32& OutX, int32& OutY) const
{
	if (!Port)
	{
		return false;
	}
	const FIntPoint Size = Port->GetSizeXY();
	const int32 MouseX = Port->GetMouseX();
	const int32 MouseY = Port->GetMouseY();
	if (Size.X <= 0 || Size.Y <= 0 || MouseX < 0 || MouseY < 0 || MouseX >= Size.X || MouseY >= Size.Y)
	{
		return false;
	}
	OutX = MouseX * FZztTextScreen::Cols / Size.X;
	OutY = MouseY * FZztTextScreen::Rows / Size.Y;
	return true;
}

void UZztGameViewportClient::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bEditorMouseDown)
	{
		return;
	}
	UWorld* World = GetWorld();
	AZztGameMode* Mode = World ? World->GetAuthGameMode<AZztGameMode>() : nullptr;
	if (!Mode || !Mode->IsEditing())
	{
		bEditorMouseDown = false;
		return;
	}
	// main.ts handlePointerMove: each new cell under a held button is drawn.
	int32 X = 0;
	int32 Y = 0;
	if (MouseCell(Viewport, X, Y))
	{
		Mode->EditorPointer(X, Y, true);
	}
}

bool UZztGameViewportClient::InputChar(FViewport* InViewport, int32 ControllerId, TCHAR Character)
{
	UWorld* World = GetWorld();
	AZztGameMode* Mode = World ? World->GetAuthGameMode<AZztGameMode>() : nullptr;
	if (Mode)
	{
		if (Mode->WindowState() != WindowsBeforeKey)
		{
			// The key that made this character opened what is up now.
			WindowsBeforeKey = Mode->WindowState();
			return true;
		}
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
		if (Mode->GetPrompt() == EZztPrompt::Entry)
		{
			Mode->EntryChar(Character);
			return true;
		}
		if (Mode->IsEditing() && !Mode->IsPromptOpen() && (!Mode->IsScrollOpen() || Mode->IsEditorWindowOpen()))
		{
			Mode->EditorChar(Character);
			return true;
		}
	}
	return Super::InputChar(InViewport, ControllerId, Character);
}
