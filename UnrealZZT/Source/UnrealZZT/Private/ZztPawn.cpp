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
	AutoPossessPlayer = EAutoReceiveInput::Player0;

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

	AZztGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AZztGameMode>() : nullptr;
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

	FInputKeyBinding WheelUp(FInputChord(EKeys::MouseScrollUp), IE_Pressed);
	WheelUp.KeyDelegate.GetDelegateForManualSet().BindLambda([this]() { Zoom(-1.f); });
	PlayerInputComponent->KeyBindings.Add(WheelUp);
	FInputKeyBinding WheelDown(FInputChord(EKeys::MouseScrollDown), IE_Pressed);
	WheelDown.KeyDelegate.GetDelegateForManualSet().BindLambda([this]() { Zoom(1.f); });
	PlayerInputComponent->KeyBindings.Add(WheelDown);
}

void AZztPawn::BindMask(UInputComponent* Input, const FKey& Key, uint16 Bit)
{
	FInputKeyBinding Press(FInputChord(Key), IE_Pressed);
	Press.KeyDelegate.GetDelegateForManualSet().BindLambda([this, Bit]()
	{
		HeldKeymask |= Bit;
		PushKeymask();
	});
	Input->KeyBindings.Add(Press);

	FInputKeyBinding Release(FInputChord(Key), IE_Released);
	Release.KeyDelegate.GetDelegateForManualSet().BindLambda([this, Bit]()
	{
		HeldKeymask &= ~Bit;
		PushKeymask();
	});
	Input->KeyBindings.Add(Release);
}

void AZztPawn::PushKeymask()
{
	AZztGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<AZztGameMode>() : nullptr;
	if (Mode && Mode->GetConnection())
	{
		Mode->GetConnection()->SendKeymask(HeldKeymask);
	}
}

void AZztPawn::Zoom(float Direction)
{
	Arm->TargetArmLength = FMath::Clamp(Arm->TargetArmLength + Direction * 300.f, 600.f, 9000.f);
}
