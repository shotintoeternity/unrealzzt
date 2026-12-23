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
	void PushKeymask();
	void Zoom(float Direction);

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<USpringArmComponent> Arm;

	UPROPERTY()
	TObjectPtr<UCameraComponent> Camera;

	uint32 OwnStatIdentity = 0;
	uint16 HeldKeymask = 0;
};
