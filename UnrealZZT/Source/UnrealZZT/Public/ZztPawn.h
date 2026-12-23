// The local player's view and hands: a chase camera that follows the player's
// own stat, and the arrow keys and space bar turned into the server's keymask.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "ZztPawn.generated.h"

class UCameraComponent;
class USpringArmComponent;
struct FKey;

UCLASS()
class UNREALZZT_API AZztPawn : public APawn
{
	GENERATED_BODY()

public:
	AZztPawn();

	// The identity of the stat this player controls, from the server's "you".
	void SetOwnStatIdentity(uint32 Identity) { OwnStatIdentity = Identity; }

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	void BindMask(UInputComponent* Input, const FKey& Key, uint16 Bit);
	void BindPressed(UInputComponent* Input, const FKey& Key, TFunction<void()> Action);
	class AZztGameMode* GetMode() const;
	void PushKeymask();
	void Zoom(float Direction);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<USpringArmComponent> Arm;

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;

	void PressCommandKey(uint8 Key);
	void Press(uint16 Bit);
	void Release(uint16 Bit);

	uint32 OwnStatIdentity = 0;
	uint16 HeldKeymask = 0;

	// The server reads the latest keymask once per tick, so a key pressed and
	// released between two ticks would never be seen. A release that comes
	// sooner than MinHoldSeconds after its press waits until then.
	static constexpr float MinHoldSeconds = 0.13f;
	static constexpr int32 MaskBits = 6;
	double PressedAt[MaskBits] = {};
	double ReleaseAt[MaskBits] = {};

	// A command key in flight: until this time the keymask is held back so
	// it does not replace the key before the server has read it.
	double CommandUntil = 0.0;
};
