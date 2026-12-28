// The local player's eyes and hands. The eyes are zztmmo's 3D camera rig
// (ZztCameraRig); the hands are the server's keymask, with zztmmo's 3D keys:
// the arrows always walk (read in the body's frame at eye level), A/D turn,
// W/S look (or walk at eye level), V or 3 switch world and classic, F stands
// up, G ghosts, the wheel zooms (and + or - in the isometric view), I is the
// isometric preset.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "ZztCameraRig.h"
#include "ZztPawn.generated.h"

class UZztCameraComponent;
struct FKey;

UCLASS()
class UNREALZZT_API AZztPawn : public APawn
{
	GENERATED_BODY()

public:
	AZztPawn();

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PossessedBy(AController* NewController) override;

	const FZztCameraRig& GetRig() const { return Rig; }
	bool AtEyeLevel() const;

private:
	void BindMask(UInputComponent* Input, const FKey& Key, uint16 Bit);
	void BindPressed(UInputComponent* Input, const FKey& Key, TFunction<void()> Action, bool bRepeat = false);
	void BindReleased(UInputComponent* Input, const FKey& Key, TFunction<void()> Action);
	class AZztGameMode* GetMode() const;
	bool PromptHasKeys() const;

#if !UE_BUILD_SHIPPING
	void PictureTour();
	int32 TourStep = -1;
	double TourNext = 0.0;
	bool bTourMove = false;
#endif
	// Says once, in the isometric view, that the wheel zooms.
	void ShowZoomHint();
	void PressCommandKey(uint8 Key);
	void Press(uint16 Bit);
	void Release(uint16 Bit);
	void PushKeymask(bool bResend = false);

	// W and S: at eye level they walk (as the up and down arrows, read in the
	// body's frame); pulled back they tilt the camera. A and D turn.
	void PressLookKey(float DYaw, float DPitch, uint16 EyeWalkBit);
	void ReleaseLookKey(uint16 EyeWalkBit);

	// The body's position in zztmmo world units (index.ts bodyX, bodyZ).
	void BodyPosition(float& OutX, float& OutZ) const;

	UPROPERTY()
	TObjectPtr<USceneComponent> Root;

	UPROPERTY()
	TObjectPtr<UZztCameraComponent> Camera;

	FZztCameraRig Rig;

	uint16 HeldKeymask = 0;
	uint16 EyeWalkMask = 0;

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

	// main.ts's input sampler: the held keys go out again every 55 ms, twice
	// a tick, because the server forgets each tick's input once it has used it.
	static constexpr double SamplerSeconds = 0.055;
	double NextSample = 0.0;
};
