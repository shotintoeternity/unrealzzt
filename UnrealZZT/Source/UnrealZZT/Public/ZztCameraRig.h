// How the 3D board is looked at: zztmmo's engine/web/src/view3d/camera.ts and
// zoom.ts, ported. Plain data in zztmmo's world units (x is the board column,
// z the row with south +z, y up; a tile is 1 wide and 1.75 deep), so the
// camera's behaviour can be tested without a renderer. ZztView3D maps the
// result into Unreal space.
//
// Two modes on V: the world, which arrives in first person, and classic, the
// flat text screen. In the world one orbit camera moves along one zoom axis
// from the whole board down to your shoulder, and past the closest step you
// are standing in your own square at eye height, facing the way you last
// turned. Isometric is an extra the owner asked for, beside zztmmo's set.
#pragma once

#include "CoreMinimal.h"

enum class EZztViewMode : uint8
{
	World,
	Classic,
};

struct FZztCameraPose
{
	FVector Eye = FVector::ZeroVector;  // zztmmo units
	FVector Look = FVector::ZeroVector; // zztmmo units
	float VerticalFov = 58.f;           // degrees, as three.js measures it
	// A flat view (classic, isometric): framed to OrthoWidth units across,
	// drawn through a narrow perspective lens from far away.
	bool bOrthographic = false;
	float OrthoWidth = 80.f;
};

class UNREALZZT_API FZztCameraRig
{
public:
	// zoom.ts
	static constexpr float OrbitMin = 2.5f;
	static constexpr float OrbitMax = 110.f;
	static constexpr float FirstExit = 4.f;
	static constexpr float OrbitDefault = 27.f;

	// camera.ts
	static constexpr float EyeHeight = 0.95f;
	static constexpr float TileDepth = 14.f / 8.f;
	static constexpr float BoardW = 60.f;
	static constexpr float BoardD = 25.f * TileDepth;

	EZztViewMode Mode = EZztViewMode::Classic;
	// Facing as a compass index: 0 north, 1 east, 2 south, 3 west.
	int32 Facing = 0;
	bool bGhost = false;
	FVector GhostAt = FVector(30.f, 0.f, BoardD / 2.f);
	// The isometric view, an extra beside zztmmo's views: a diorama camera
	// at the true isometric elevation that follows the player, turns in
	// quarter turns and zooms.
	bool bIsometric = false;
	// Which quarter the isometric camera looks from: 0 from the south-east,
	// where north runs up and to the right as isometric maps draw it; each
	// step a quarter turn on. It is also the compass facing the arrows are
	// read in, so Up always walks toward the top-right of the screen.
	int32 IsoQuarter = 0;
	static constexpr float IsoWidthMin = 8.f;
	static constexpr float IsoWidthMax = 90.f;
	static constexpr float IsoWidthDefault = 40.f;
	float IsoWidth = IsoWidthDefault;

	bool IsFirstPerson() const { return bFirstPerson; }
	float Distance() const { return Dist; }

	void SetMode(EZztViewMode NewMode);
	// V: a world you look into, or a screen you read. Arriving in the world
	// puts you in it, at eye level.
	EZztViewMode Cycle();
	// F: into your own square, or back out to where you were.
	void StandUp() { bFirstPerson = !bFirstPerson; }
	// How far one notch of the wheel zooms, as a Zoom delta: about an eighth of
	// the distance, which the view then glides to.
	static constexpr float WheelNotch = 30.f;
	// One wheel event; positive pulls out. Returns whether first person changed.
	bool Zoom(float Delta);
	void Turn(int32 Steps);
	// A/D swing (quarter turns at eye level), W/S tilt.
	void Look(float DYaw, float DPitch);
	void SetGhost(bool bOn, float PlayerX, float PlayerZ);
	// dx is right and dz forward, each -1..1, in the frame being looked through.
	void DriftGhost(float DX, float DZ, float DeltaSeconds);
	void Snap() { bSnapNext = true; }
	void ToggleIsometric() { bIsometric = !bIsometric; bSnapNext = true; }
	// A quarter turn of the isometric camera; +1 brings east to where north was.
	void RotateIsometric(int32 Steps) { IsoQuarter = ((IsoQuarter + Steps) % 4 + 4) % 4; }
	// The isometric camera's azimuth, eased toward its quarter (radians).
	float IsoAzimuth() const { return IsoYaw; }

	// Fog that suits the distance, in zztmmo units.
	void Fog(float& OutNear, float& OutFar) const;

	FZztCameraPose Update(float DeltaSeconds, float PlayerX, float PlayerZ);

private:
	float Dist = OrbitDefault;
	// The distance and the isometric frame as drawn, gliding to Dist and IsoWidth.
	float DrawnDist = OrbitDefault;
	float DrawnIsoWidth = IsoWidthDefault;
	bool bFirstPerson = false;
	float Yaw = 0.f;
	float Pitch = 1.12f;
	FVector Target = FVector(30.f, 0.f, 12.5f);
	float LookYaw = 0.f;
	float LookPitch = 0.f;
	float Blend = 0.f;
	bool bSnapNext = true;
	float IsoYaw = PI / 4.f;
	FVector IsoTarget = FVector(30.f, 0.f, 12.5f);
};

namespace ZztInput3D
{
	// input3d.ts facingMask: an arrow mask read in the frame of a body facing
	// Facing. Up walks the way you look, down walks backwards, left and right
	// step sideways; shift and shoot pass through.
	UNREALZZT_API uint16 FacingMask(uint16 Mask, int32 Facing);
}
