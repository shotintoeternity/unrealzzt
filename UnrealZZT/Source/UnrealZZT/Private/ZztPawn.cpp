#include "ZztPawn.h"

#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Framework/Commands/InputChord.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "ZztBoard.h"
#include "ZztConnection.h"
#include "ZztGameMode.h"
#include "ZztProtocol.h"

AZztPawn::AZztPawn()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Root);
	Arm->TargetArmLength = 2400.f;
	Arm->SetRelativeRotation(FRotator(-55.f, 0.f, 0.f));
	Arm->bDoCollisionTest = false;
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 8.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);
	Camera->SetFieldOfView(60.f);
}

void AZztPawn::Tick(float DeltaSeconds)
{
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
	if (bReleased)
	{
		PushKeymask();
	}

	AZztGameMode* Mode = GetMode();
	if (Mode && Mode->IsScrollOpen() && HeldKeymask != 0)
	{
		// A scroll freezes this player. Keys held when it opened are dropped,
		// so closing it does not walk straight back into the object and open
		// the scroll again; walking resumes on the next press.
		HeldKeymask = 0;
		FMemory::Memzero(ReleaseAt, sizeof(ReleaseAt));
		PushKeymask();
	}
	if (!Mode || !Mode->GetBoard() || OwnStatIdentity == 0)
	{
		return;
	}
	FVector Target;
	if (Mode->GetBoard()->GetStatLocation(OwnStatIdentity, Target))
	{
		SetActorLocation(Target);
	}
}

void AZztPawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	BindMask(PlayerInputComponent, EKeys::Up, Zzt::MaskUp);
	BindMask(PlayerInputComponent, EKeys::Down, Zzt::MaskDown);
	BindMask(PlayerInputComponent, EKeys::Left, Zzt::MaskLeft);
	BindMask(PlayerInputComponent, EKeys::Right, Zzt::MaskRight);
	BindMask(PlayerInputComponent, EKeys::W, Zzt::MaskUp);
	BindMask(PlayerInputComponent, EKeys::S, Zzt::MaskDown);
	BindMask(PlayerInputComponent, EKeys::A, Zzt::MaskLeft);
	BindMask(PlayerInputComponent, EKeys::D, Zzt::MaskRight);
	BindMask(PlayerInputComponent, EKeys::LeftShift, Zzt::MaskShift);
	BindMask(PlayerInputComponent, EKeys::RightShift, Zzt::MaskShift);
	BindMask(PlayerInputComponent, EKeys::SpaceBar, Zzt::MaskShoot);

	// Scroll keys: Enter selects a hyperlink or closes, as in the vanilla
	// text window. Escape closes there too, but in the editor it also ends
	// Play In Editor, so Backspace is offered alongside it.
	// M switches between the gray box and the photoreal DOS look.
	BindPressed(PlayerInputComponent, EKeys::M, [this]()
	{
		AZztGameMode* M = GetMode();
		if (M && M->GetBoard())
		{
			M->GetBoard()->ToggleRenderMode();
		}
	});

	// T lights a torch (ELEMENTS.PAS ElementPlayerTick, the 'T' key).
	BindPressed(PlayerInputComponent, EKeys::T, [this]() { PressCommandKey('T'); });

	BindPressed(PlayerInputComponent, EKeys::Enter, [this]() { if (AZztGameMode* M = GetMode()) { M->ScrollChoose(); } });
	BindPressed(PlayerInputComponent, EKeys::Escape, [this]() { if (AZztGameMode* M = GetMode()) { M->ScrollCancel(); } });
	BindPressed(PlayerInputComponent, EKeys::BackSpace, [this]() { if (AZztGameMode* M = GetMode()) { M->ScrollCancel(); } });

	FInputKeyBinding WheelUp(FInputChord(EKeys::MouseScrollUp), IE_Pressed);
	WheelUp.KeyDelegate.GetDelegateForManualSet().BindLambda([this]() { Zoom(-1.f); });
	PlayerInputComponent->KeyBindings.Add(WheelUp);
	FInputKeyBinding WheelDown(FInputChord(EKeys::MouseScrollDown), IE_Pressed);
	WheelDown.KeyDelegate.GetDelegateForManualSet().BindLambda([this]() { Zoom(1.f); });
	PlayerInputComponent->KeyBindings.Add(WheelDown);
}

void AZztPawn::BindMask(UInputComponent* Input, const FKey& Key, uint16 Bit)
{
	FInputKeyBinding PressBinding(FInputChord(Key), IE_Pressed);
	PressBinding.KeyDelegate.GetDelegateForManualSet().BindLambda([this, Bit]() { this->Press(Bit); });
	Input->KeyBindings.Add(PressBinding);

	FInputKeyBinding ReleaseBinding(FInputChord(Key), IE_Released);
	ReleaseBinding.KeyDelegate.GetDelegateForManualSet().BindLambda([this, Bit]() { this->Release(Bit); });
	Input->KeyBindings.Add(ReleaseBinding);
}

void AZztPawn::BindPressed(UInputComponent* Input, const FKey& Key, TFunction<void()> Action)
{
	FInputKeyBinding Binding(FInputChord(Key), IE_Pressed);
	Binding.KeyDelegate.GetDelegateForManualSet().BindLambda([Action]() { Action(); });
	Input->KeyBindings.Add(Binding);
}

AZztGameMode* AZztPawn::GetMode() const
{
	return GetWorld() ? GetWorld()->GetAuthGameMode<AZztGameMode>() : nullptr;
}

void AZztPawn::PressCommandKey(uint8 Key)
{
	AZztGameMode* Mode = GetMode();
	if (!Mode || !Mode->GetConnection() || Mode->IsScrollOpen())
	{
		return;
	}
	Mode->GetConnection()->SendCommandKey(Key);
	CommandUntil = GetWorld()->GetRealTimeSeconds() + MinHoldSeconds;
}

void AZztPawn::Press(uint16 Bit)
{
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

void AZztPawn::PushKeymask()
{
	if (CommandUntil > 0.0)
	{
		return; // Tick sends it once the command key has had its tick
	}
	AZztGameMode* Mode = GetMode();
	if (Mode && Mode->GetConnection())
	{
		Mode->GetConnection()->SendKeymask(HeldKeymask);
	}
}

void AZztPawn::Zoom(float Direction)
{
	Arm->TargetArmLength = FMath::Clamp(Arm->TargetArmLength + Direction * 300.f, 600.f, 9000.f);
}
