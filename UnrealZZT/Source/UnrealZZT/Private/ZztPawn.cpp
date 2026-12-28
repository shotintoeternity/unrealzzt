#include "ZztPawn.h"

#include "ZztGameViewportClient.h"
#include "ZztCameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Commands/InputChord.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "ZztConnection.h"
#include "ZztGameMode.h"
#include "ZztProtocol.h"
#include "ZztView3D.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

AZztPawn::AZztPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Camera = CreateDefaultSubobject<UZztCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Root);
	Camera->bConstrainAspectRatio = false;
	Camera->OrthoNearClipPlane = 0.f;
	Camera->OrthoFarClipPlane = 1000000.f;
}

void AZztPawn::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	// Play is all keyboard, with the wheel for zoom, so the pointer is never
	// captured: it stays visible and free to leave the game window.
	if (APlayerController* Player = Cast<APlayerController>(NewController))
	{
		Player->bShowMouseCursor = true;
		FInputModeGameAndUI InputMode;
		InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		InputMode.SetHideCursorDuringCapture(false);
		Player->SetInputMode(InputMode);
	}
}

AZztGameMode* AZztPawn::GetMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<AZztGameMode>() : nullptr;
}

bool AZztPawn::PromptHasKeys() const
{
	const AZztGameMode* Mode = GetMode();
	return Mode && (Mode->IsPromptOpen() || Mode->KeyTakenThisFrame());
}

void AZztPawn::BodyPosition(float& OutX, float& OutZ) const
{
	const AZztGameMode* Mode = GetMode();
	const UZztConnection* Connection = Mode ? Mode->GetConnection() : nullptr;
	if (Connection && Connection->GetMyX() > 0)
	{
		OutX = Connection->GetMyX() - 0.5f;
		OutZ = (Connection->GetMyY() - 0.5f) * FZztCameraRig::TileDepth;
		return;
	}
	OutX = Zzt::BoardWidth / 2.f;
	OutZ = Zzt::BoardHeight / 2.f * FZztCameraRig::TileDepth;
}

bool AZztPawn::AtEyeLevel() const
{
	return Rig.Mode == EZztViewMode::World && Rig.IsFirstPerson() && !Rig.bGhost && !Rig.bIsometric;
}

#if !UE_BUILD_SHIPPING
void AZztPawn::PictureTour()
{
	// -ZztPictures=<folder> photographs the board from each view, then quits.
	static FString Folder;
	static const bool bWanted = FParse::Value(FCommandLine::Get(), TEXT("ZztPictures="), Folder);
	const AZztGameMode* Mode = GetMode();
	if (!bWanted || !Mode || !Mode->GetConnection() || Mode->GetConnection()->GetMyX() <= 0)
	{
		return;
	}
	const TCHAR* Names[] = {TEXT("first"), TEXT("orbit"), TEXT("near"), TEXT("iso")};
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (TourStep < 0)
	{
		// The first picture waits for shaders to finish compiling.
		TourStep = 0;
		TourNext = Now + 12.0;
		Rig.SetMode(EZztViewMode::World);
	}
	if (Now < TourNext)
	{
		return;
	}
	if (TourStep == UE_ARRAY_COUNT(Names))
	{
		FPlatformMisc::RequestExit(false);
		return;
	}
	FScreenshotRequest::RequestScreenshot(FPaths::Combine(Folder, FString(Names[TourStep]) + TEXT(".png")), true, false);
	++TourStep;
	TourNext = Now + 4.0;
	bTourMove = true;
}
#endif

void AZztPawn::Tick(float DeltaSeconds)
{
#if !UE_BUILD_SHIPPING
	// The view moves on the frame after its picture was asked for.
	if (bTourMove && !FScreenshotRequest::IsScreenshotRequested())
	{
		bTourMove = false;
		if (TourStep == 1)
		{
			Rig.StandUp();
		}
		else if (TourStep == 2)
		{
			Rig.Zoom(-100.f);
		}
		else if (TourStep == 3)
		{
			Rig.ToggleIsometric();
		}
	}
	PictureTour();
#endif
	if (AZztGameMode* TextMode = GetMode())
	{
		if (AZztView3D* TextView = TextMode->GetView())
		{
			TextView->SetFlatText(Rig.bIsometric && Rig.Mode == EZztViewMode::World);
		}
	}
	Super::Tick(DeltaSeconds);

	const double Now = GetWorld() ? GetWorld()->GetRealTimeSeconds() : 0.0;
	bool bReleased = false;
	if (CommandUntil > 0.0 && Now >= CommandUntil)
	{
		CommandUntil = 0.0;
		bReleased = true; // the keymask goes out again, clearing the key
	}
	for (int32 Index = 0; Index < MaskBits; ++Index)
	{
		if (ReleaseAt[Index] > 0.0 && Now >= ReleaseAt[Index])
		{
			ReleaseAt[Index] = 0.0;
			HeldKeymask &= ~static_cast<uint16>(1 << Index);
			bReleased = true;
		}
	}
	AZztGameMode* Mode = GetMode();
	if (Mode && Mode->IsScrollOpen() && (HeldKeymask | EyeWalkMask) != 0)
	{
		// A scroll freezes this player. Keys held when it opened are dropped,
		// so closing it does not walk straight back into the object.
		HeldKeymask = 0;
		EyeWalkMask = 0;
		FMemory::Memzero(ReleaseAt, sizeof(ReleaseAt));
		bReleased = true;
	}
	if (bReleased)
	{
		PushKeymask();
	}
	else if (Now >= NextSample)
	{
		NextSample = Now + SamplerSeconds;
		PushKeymask(true);
	}

	// A ghost flies itself on the arrows, in the frame it is looking through.
	float BodyX = 0.f;
	float BodyZ = 0.f;
	BodyPosition(BodyX, BodyZ);
	if (Rig.bGhost)
	{
		const float DX = ((HeldKeymask & Zzt::MaskRight) ? 1.f : 0.f) - ((HeldKeymask & Zzt::MaskLeft) ? 1.f : 0.f);
		const float DZ = ((HeldKeymask & Zzt::MaskUp) ? 1.f : 0.f) - ((HeldKeymask & Zzt::MaskDown) ? 1.f : 0.f);
		Rig.DriftGhost(DX, DZ, FMath::Min(DeltaSeconds, 0.1f));
	}

	const FZztCameraPose Pose = Rig.Update(FMath::Min(DeltaSeconds, 0.1f), BodyX, BodyZ);
	const FVector Eye = AZztView3D::ToUnreal(Pose.Eye);
	const FVector Look = AZztView3D::ToUnreal(Pose.Look);
	Camera->SetWorldLocationAndRotation(Eye, (Look - Eye).Rotation());
	Camera->SetProjectionMode(ECameraProjectionMode::Perspective);
	// In the world the scene shows through the board's 60 columns only, the
	// sidebar covering the rest, so its centre is the board's: 37.5% across.
	Camera->OffCenterX = Rig.Mode == EZztViewMode::World ? 0.25f : 0.f;
	if (Pose.bOrthographic)
	{
		// As good as flat: the horizontal angle that frames OrthoWidth from
		// the camera's distance to what it looks at.
		const float Distance = FVector::Dist(Pose.Eye, Pose.Look);
		Camera->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(Pose.OrthoWidth * 0.5f / FMath::Max(Distance, 1.f))));
	}
	else
	{
		// three.js measures the vertical angle; Unreal's camera the horizontal.
		FVector2D ViewSize(640.f, 350.f);
		if (GEngine && GEngine->GameViewport)
		{
			// The screen's own shape, not the window's (see ScreenRect).
			FVector2D Window;
			GEngine->GameViewport->GetViewportSize(Window);
			const FIntRect Screen = UZztGameViewportClient::ScreenRect(FIntPoint(Window.X, Window.Y));
			if (Screen.Width() > 0 && Screen.Height() > 0)
			{
				ViewSize = FVector2D(Screen.Width(), Screen.Height());
			}
		}
		const float Aspect = ViewSize.Y > 0.f ? ViewSize.X / ViewSize.Y : 16.f / 9.f;
		const float Half = FMath::DegreesToRadians(Pose.VerticalFov) * 0.5f;
		Camera->SetFieldOfView(FMath::RadiansToDegrees(2.f * FMath::Atan(FMath::Tan(Half) * Aspect)));
	}

	if (Mode && Mode->GetView())
	{
		float FogNear = 0.f;
		float FogFar = 0.f;
		Rig.Fog(FogNear, FogFar);
		Mode->GetView()->SetFog(FogNear, FogFar);
		Mode->SetFarCamera(Rig.bIsometric && Rig.Mode == EZztViewMode::World);
		// Your own card is only in the way when you are behind your own eyes.
		const UZztConnection* Connection = Mode->GetConnection();
		if (AtEyeLevel() && Connection && Connection->GetMyX() > 0)
		{
			Mode->GetView()->SetHiddenCell(Connection->GetMyX() - 1, Connection->GetMyY() - 1);
		}
		else
		{
			Mode->GetView()->SetHiddenCell(-1, -1);
		}
	}
}

void AZztPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	// A sidebar prompt, when open, takes every key first.
	FInputKeyBinding AnyKey(FInputChord(EKeys::AnyKey), IE_Pressed);
	AnyKey.bConsumeInput = false;
	AnyKey.KeyDelegate.GetDelegateWithKeyForManualSet().BindLambda([this](FKey Key)
	{
		if (AZztGameMode* M = GetMode())
		{
			if (!M->PromptKey(Key))
			{
				M->TitleKey(Key);
			}
		}
	});
	PlayerInputComponent->KeyBindings.Add(AnyKey);

	// The arrows always walk.
	BindMask(PlayerInputComponent, EKeys::Up, Zzt::MaskUp);
	BindMask(PlayerInputComponent, EKeys::Down, Zzt::MaskDown);
	BindMask(PlayerInputComponent, EKeys::Left, Zzt::MaskLeft);
	BindMask(PlayerInputComponent, EKeys::Right, Zzt::MaskRight);
	BindMask(PlayerInputComponent, EKeys::LeftShift, Zzt::MaskShift);
	BindMask(PlayerInputComponent, EKeys::RightShift, Zzt::MaskShift);
	BindMask(PlayerInputComponent, EKeys::SpaceBar, Zzt::MaskShoot);

	// A held arrow repeats in an open scroll, as a browser's key repeat does.
	// Walking needs no repeat: the held keymask keeps the player moving.
	auto ScrollRepeat = [this](int32 Delta)
	{
		AZztGameMode* M = GetMode();
		if (M && M->IsScrollOpen() && !PromptHasKeys())
		{
			M->ScrollMove(Delta);
		}
	};
	for (const TPair<FKey, int32>& Repeat : { TPair<FKey, int32>(EKeys::Up, -1), TPair<FKey, int32>(EKeys::Down, 1) })
	{
		FInputKeyBinding Binding(FInputChord(Repeat.Key), IE_Repeat);
		const int32 Delta = Repeat.Value;
		Binding.KeyDelegate.GetDelegateForManualSet().BindLambda([ScrollRepeat, Delta]() { ScrollRepeat(Delta); });
		PlayerInputComponent->KeyBindings.Add(Binding);
	}

	// input3d.ts: A and D turn, W and S look, or walk at eye level.
	BindPressed(PlayerInputComponent, EKeys::W, [this]() { PressLookKey(0.f, 1.f, Zzt::MaskUp); }, true);
	BindPressed(PlayerInputComponent, EKeys::S, [this]() { PressLookKey(0.f, -1.f, Zzt::MaskDown); }, true);
	BindPressed(PlayerInputComponent, EKeys::A, [this]() { PressLookKey(-1.f, 0.f, 0); }, true);
	BindPressed(PlayerInputComponent, EKeys::D, [this]() { PressLookKey(1.f, 0.f, 0); }, true);
	BindReleased(PlayerInputComponent, EKeys::W, [this]() { ReleaseLookKey(Zzt::MaskUp); });
	BindReleased(PlayerInputComponent, EKeys::S, [this]() { ReleaseLookKey(Zzt::MaskDown); });

	// V or 3: the text screen, the world, then the isometric view.
	auto Cycle = [this]()
	{
		float X = 0.f;
		float Z = 0.f;
		BodyPosition(X, Z);
		Rig.SetGhost(false, X, Z);
		Rig.Cycle();
		ShowZoomHint();
		PushKeymask();
	};
	BindPressed(PlayerInputComponent, EKeys::V, Cycle);
	BindPressed(PlayerInputComponent, EKeys::Three, Cycle);
	BindPressed(PlayerInputComponent, EKeys::NumPadThree, Cycle);

	// F stands up into your own square or steps back out; G leaves your body.
	BindPressed(PlayerInputComponent, EKeys::F, [this]()
	{
		if (Rig.Mode == EZztViewMode::World)
		{
			Rig.StandUp();
			PushKeymask();
		}
	});
	BindPressed(PlayerInputComponent, EKeys::G, [this]()
	{
		if (Rig.Mode == EZztViewMode::World)
		{
			float X = 0.f;
			float Z = 0.f;
			BodyPosition(X, Z);
			Rig.SetGhost(!Rig.bGhost, X, Z);
			PushKeymask();
		}
	});

	// I: the orthographic isometric preset, an extra beside zztmmo's views.
	// M: the photoreal DOS look, or zztmmo's flat one.
	BindPressed(PlayerInputComponent, EKeys::M, [this]()
	{
		AZztGameMode* M = GetMode();
		if (M && !PromptHasKeys())
		{
			M->CycleLook();
		}
	});
	// I goes straight to the isometric view, or back to first person.
	BindPressed(PlayerInputComponent, EKeys::I, [this]()
	{
		if (Rig.Mode != EZztViewMode::World)
		{
			Rig.Cycle();
		}
		Rig.ToggleIsometric();
		ShowZoomHint();
		PushKeymask();
	});
	// The isometric view turns in quarter turns.
	auto TurnIso = [this](int32 Steps)
	{
		if (Rig.bIsometric && Rig.Mode == EZztViewMode::World && !PromptHasKeys())
		{
			Rig.RotateIsometric(Steps);
			PushKeymask();
		}
	};
	BindPressed(PlayerInputComponent, EKeys::LeftBracket, [TurnIso]() { TurnIso(-1); });
	BindPressed(PlayerInputComponent, EKeys::RightBracket, [TurnIso]() { TurnIso(1); });
	BindPressed(PlayerInputComponent, EKeys::Comma, [TurnIso]() { TurnIso(-1); });
	BindPressed(PlayerInputComponent, EKeys::Period, [TurnIso]() { TurnIso(1); });
	// And zooms from the keyboard as the wheel does: + or = in, - out.
	auto ZoomIso = [this](float Delta)
	{
		if (Rig.bIsometric && Rig.Mode == EZztViewMode::World && !PromptHasKeys())
		{
			Rig.Zoom(Delta);
			PushKeymask();
		}
	};
	for (const FKey& Key : {EKeys::Equals, EKeys::Add})
	{
		BindPressed(PlayerInputComponent, Key, [ZoomIso]() { ZoomIso(-FZztCameraRig::WheelNotch); }, true);
	}
	for (const FKey& Key : {EKeys::Hyphen, EKeys::Subtract})
	{
		BindPressed(PlayerInputComponent, Key, [ZoomIso]() { ZoomIso(FZztCameraRig::WheelNotch); }, true);
	}

	// The command keys (zztmmo keys.ts COMMAND_ACTIONS): T torch, P pause,
	// B sound, H help, Q quit. The server answers each.
	BindPressed(PlayerInputComponent, EKeys::T, [this]() { PressCommandKey('T'); });
	BindPressed(PlayerInputComponent, EKeys::P, [this]() { PressCommandKey('P'); });
	BindPressed(PlayerInputComponent, EKeys::B, [this]() { PressCommandKey('B'); });
	BindPressed(PlayerInputComponent, EKeys::H, [this]() { PressCommandKey('H'); });
	BindPressed(PlayerInputComponent, EKeys::Q, [this]() { PressCommandKey('Q'); });
	// '?' (Shift and / on a US keyboard) opens the cheat prompt.
	BindPressed(PlayerInputComponent, EKeys::Slash, [this]()
	{
		const APlayerController* Player = Cast<APlayerController>(GetController());
		if (Player && (Player->IsInputKeyDown(EKeys::LeftShift) || Player->IsInputKeyDown(EKeys::RightShift)))
		{
			PressCommandKey('?');
		}
	});

	// L opens the Players window (client-side, like C).
	BindPressed(PlayerInputComponent, EKeys::L, [this]()
	{
		AZztGameMode* M = GetMode();
		if (M && !PromptHasKeys())
		{
			M->OpenPlayers();
		}
	});

	// C opens Global Chat (client-side; it never reaches the engine).
	BindPressed(PlayerInputComponent, EKeys::C, [this]()
	{
		AZztGameMode* M = GetMode();
		if (M && !PromptHasKeys())
		{
			M->OpenChat();
		}
	});

	// Text window keys: Enter selects a hyperlink or closes, as in the vanilla
	// text window; Escape and Backspace close. With nothing open, Escape is the
	// quit prompt (rawKey: GamePromptEndPlay).
	BindPressed(PlayerInputComponent, EKeys::Enter, [this]()
	{
		AZztGameMode* M = GetMode();
		if (M && !PromptHasKeys())
		{
			M->ScrollChoose();
		}
	});
	BindPressed(PlayerInputComponent, EKeys::Escape, [this]()
	{
		AZztGameMode* M = GetMode();
		if (!M || PromptHasKeys())
		{
			return;
		}
		if (M->IsScrollOpen())
		{
			M->ScrollCancel();
		}
		else
		{
			PressCommandKey(ZztProtocol::KeyEscape);
		}
	});
	BindPressed(PlayerInputComponent, EKeys::BackSpace, [this]()
	{
		AZztGameMode* M = GetMode();
		if (M && !PromptHasKeys())
		{
			M->ScrollCancel();
		}
	});

	// The wheel moves along zoom.ts's one axis, and down pulls out. A notch in
	// a browser is a delta of about 100, which jumps too far here.
	BindPressed(PlayerInputComponent, EKeys::MouseScrollUp, [this]() { if (Rig.Zoom(-FZztCameraRig::WheelNotch)) { PushKeymask(); } });
	BindPressed(PlayerInputComponent, EKeys::MouseScrollDown, [this]() { if (Rig.Zoom(FZztCameraRig::WheelNotch)) { PushKeymask(); } });
}

void AZztPawn::BindMask(UInputComponent* Input, const FKey& Key, uint16 Bit)
{
	BindPressed(Input, Key, [this, Bit]() { this->Press(Bit); });
	BindReleased(Input, Key, [this, Bit]() { this->Release(Bit); });
}

void AZztPawn::BindPressed(UInputComponent* Input, const FKey& Key, TFunction<void()> Action, bool bRepeat)
{
	// On the title screen only the window keys act here (the arrows, Shift
	// and Space drive a text window too); the menu keys go through TitleKey.
	const bool bWindowKey = Key == EKeys::Enter || Key == EKeys::Escape || Key == EKeys::BackSpace
		|| Key == EKeys::Up || Key == EKeys::Down || Key == EKeys::Left || Key == EKeys::Right
		|| Key == EKeys::LeftShift || Key == EKeys::RightShift || Key == EKeys::SpaceBar;
	TFunction<void()> Guarded = [this, Action, bWindowKey]()
	{
		const AZztGameMode* M = GetMode();
		if (M && M->IsOnTitle() && !bWindowKey)
		{
			return;
		}
		Action();
	};
	FInputKeyBinding Binding(FInputChord(Key), IE_Pressed);
	Binding.KeyDelegate.GetDelegateForManualSet().BindLambda([Guarded]() { Guarded(); });
	Input->KeyBindings.Add(Binding);
	if (bRepeat)
	{
		// Held keys repeat, so leaning on W walks the gaze up.
		FInputKeyBinding Repeat(FInputChord(Key), IE_Repeat);
		Repeat.KeyDelegate.GetDelegateForManualSet().BindLambda([Guarded]() { Guarded(); });
		Input->KeyBindings.Add(Repeat);
	}
}

void AZztPawn::BindReleased(UInputComponent* Input, const FKey& Key, TFunction<void()> Action)
{
	FInputKeyBinding Binding(FInputChord(Key), IE_Released);
	Binding.KeyDelegate.GetDelegateForManualSet().BindLambda([Action]() { Action(); });
	Input->KeyBindings.Add(Binding);
}

void AZztPawn::PressLookKey(float DYaw, float DPitch, uint16 EyeWalkBit)
{
	AZztGameMode* Mode = GetMode();
	if (PromptHasKeys() || (Mode && Mode->IsScrollOpen()))
	{
		return;
	}
	if (Rig.Mode == EZztViewMode::Classic)
	{
		// On the text screen W, A and D are inert and S saves, as in zztmmo.
		if (EyeWalkBit == Zzt::MaskDown)
		{
			PressCommandKey('S');
		}
		return;
	}
	if (EyeWalkBit != 0 && AtEyeLevel())
	{
		// At eye level W and S walk, exactly as the up and down arrows do.
		if (!(EyeWalkMask & EyeWalkBit))
		{
			EyeWalkMask |= EyeWalkBit;
			PushKeymask();
		}
		return;
	}
	Rig.Look(DYaw, DPitch);
	if (AtEyeLevel())
	{
		// A turn changes which way a held arrow walks.
		PushKeymask();
	}
}

void AZztPawn::ReleaseLookKey(uint16 EyeWalkBit)
{
	if (EyeWalkMask & EyeWalkBit)
	{
		EyeWalkMask &= ~EyeWalkBit;
		PushKeymask();
	}
}

void AZztPawn::ShowZoomHint()
{
	AZztGameMode* Mode = GetMode();
	if (Mode && !Mode->IsOnTitle() && Rig.Mode == EZztViewMode::World && Rig.bIsometric)
	{
		Mode->TryShowHint(TEXT("zoomIso"));
	}
}

void AZztPawn::PressCommandKey(uint8 Key)
{
	AZztGameMode* Mode = GetMode();
	if (!Mode || !Mode->GetConnection() || Mode->IsScrollOpen() || PromptHasKeys())
	{
		return;
	}
	if (!Mode->GetConnection()->GetNotice().IsEmpty() && (Key == 'Q' || Key == ZztProtocol::KeyEscape))
	{
		// Quitting is the server's question, and there is no server to ask it.
		Mode->LeaveToTitle();
		return;
	}
	Mode->GetConnection()->SendCommandKey(Key);
	CommandUntil = GetWorld()->GetRealTimeSeconds() + MinHoldSeconds;
}

void AZztPawn::Press(uint16 Bit)
{
	if (PromptHasKeys())
	{
		return;
	}
	// While a scroll is open the movement keys drive it instead: up and down
	// move its cursor, and Shift or Space selects, as in TextWindowSelect.
	if (AZztGameMode* Mode = GetMode())
	{
		if (Mode->IsScrollOpen())
		{
			if (Bit == Zzt::MaskUp)
			{
				Mode->ScrollMove(-1);
			}
			else if (Bit == Zzt::MaskDown)
			{
				Mode->ScrollMove(1);
			}
			else if (Bit == Zzt::MaskShift || Bit == Zzt::MaskShoot)
			{
				Mode->ScrollChoose();
			}
			return;
		}
	}

	const int32 Index = FMath::FloorLog2(Bit);
	PressedAt[Index] = GetWorld()->GetRealTimeSeconds();
	ReleaseAt[Index] = 0.0;
	HeldKeymask |= Bit;
	PushKeymask();
}

void AZztPawn::Release(uint16 Bit)
{
	const int32 Index = FMath::FloorLog2(Bit);
	const double Due = PressedAt[Index] + MinHoldSeconds;
	if (GetWorld()->GetRealTimeSeconds() < Due)
	{
		ReleaseAt[Index] = Due; // Tick lets go once the server has had a tick to see it
		return;
	}
	HeldKeymask &= ~Bit;
	PushKeymask();
}

void AZztPawn::PushKeymask(bool bResend)
{
	if (CommandUntil > 0.0)
	{
		return; // Tick sends it once the command key has had its tick
	}
	AZztGameMode* Mode = GetMode();
	if (!Mode || !Mode->GetConnection())
	{
		return;
	}
	// A ghost is a way of looking, never of reaching: it sends nothing.
	uint16 Mask = 0;
	if (!Rig.bGhost)
	{
		Mask = HeldKeymask | EyeWalkMask;
		if (AtEyeLevel())
		{
			Mask = ZztInput3D::FacingMask(Mask, Rig.Facing);
		}
		else if (Rig.bIsometric && Rig.Mode == EZztViewMode::World)
		{
			Mask = ZztInput3D::FacingMask(Mask, Rig.IsoQuarter);
		}
	}
	Mode->GetConnection()->SendKeymask(Mask, bResend);
}
