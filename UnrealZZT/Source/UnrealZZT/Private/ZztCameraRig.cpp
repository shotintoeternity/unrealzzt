#include "ZztCameraRig.h"

#include "ZztProtocol.h"

namespace
{
	// camera.ts
	constexpr float FovOrbit = 58.f;
	constexpr float FovFirst = 66.f;
	constexpr float BlendSeconds = 0.35f;
	constexpr float GhostSpeed = 14.f;
	constexpr float LookPitchStep = 0.16f;
	constexpr float LookPitchMax = 0.75f;
	constexpr float OrbitYawStep = 0.22f;
	constexpr float OrbitPitchStep = 0.12f;
	// zoom.ts
	constexpr float ZoomRate = 0.004f;
	// Classic and isometric look from this far off through a lens narrow
	// enough to frame OrthoWidth, which is as good as flat and avoids the
	// engine's orthographic camera placing the view off centre.
	constexpr float FlatDistance = 2000.f;

	// clampTarget: a following camera stops scrolling at the board's edge,
	// with margins that grow with distance until they meet in the middle.
	void ClampTarget(FVector& Goal, float Dist)
	{
		const float MX = FMath::Min(Dist * 0.5f, FZztCameraRig::BoardW / 2.f);
		const float MZ = FMath::Min(Dist * 0.36f, FZztCameraRig::BoardD / 2.f);
		Goal.X = FMath::Clamp(Goal.X, MX, FZztCameraRig::BoardW - MX);
		Goal.Z = FMath::Clamp(Goal.Z, MZ, FZztCameraRig::BoardD - MZ);
	}

	float LerpAngle(float A, float B, float T)
	{
		float D = FMath::Fmod(B - A, 2.f * PI);
		if (D > PI)
		{
			D -= 2.f * PI;
		}
		if (D < -PI)
		{
			D += 2.f * PI;
		}
		return A + D * T;
	}

	float Ease(float T)
	{
		return T * T * (3.f - 2.f * T);
	}
}

void FZztCameraRig::SetMode(EZztViewMode NewMode)
{
	Mode = NewMode;
	bSnapNext = true;
}

EZztViewMode FZztCameraRig::Cycle()
{
	// The text screen, then the world in first person, then the isometric
	// view, then back to the text screen.
	if (Mode == EZztViewMode::Classic)
	{
		bIsometric = false;
		bFirstPerson = true;
		SetMode(EZztViewMode::World);
	}
	else if (!bIsometric)
	{
		bIsometric = true;
		bSnapNext = true;
	}
	else
	{
		bIsometric = false;
		SetMode(EZztViewMode::Classic);
	}
	return Mode;
}

bool FZztCameraRig::Zoom(float Delta)
{
	if (bIsometric && Mode == EZztViewMode::World)
	{
		// The isometric view zooms its frame, never into first person.
		IsoWidth = FMath::Clamp(IsoWidth * FMath::Clamp(1.f + Delta * ZoomRate, 0.5f, 2.f), IsoWidthMin, IsoWidthMax);
		return false;
	}
	const bool bBefore = bFirstPerson;
	if (bFirstPerson)
	{
		// Pushing further in from inside your own square has nowhere to go.
		if (Delta > 0.f)
		{
			Dist = FMath::Max(Dist, FirstExit);
			bFirstPerson = false;
		}
	}
	else
	{
		const float Next = Dist * FMath::Clamp(1.f + Delta * ZoomRate, 0.5f, 2.f);
		if (Next < OrbitMin)
		{
			Dist = OrbitMin;
			bFirstPerson = true;
		}
		else
		{
			Dist = FMath::Min(Next, OrbitMax);
		}
	}
	return bFirstPerson != bBefore;
}

void FZztCameraRig::Turn(int32 Steps)
{
	Facing = (((Facing + Steps) % 4) + 4) % 4;
}

void FZztCameraRig::Look(float DYaw, float DPitch)
{
	if (Mode != EZztViewMode::World)
	{
		return;
	}
	if (DYaw != 0.f)
	{
		// At eye level a turn is a quarter of the compass; pulled back the
		// orbit swings by a smaller step.
		if (bFirstPerson)
		{
			Turn(DYaw > 0.f ? 1 : -1);
		}
		else
		{
			Yaw -= DYaw * OrbitYawStep;
		}
	}
	if (DPitch != 0.f)
	{
		if (bFirstPerson)
		{
			LookPitch = FMath::Clamp(LookPitch + DPitch * LookPitchStep, -LookPitchMax, LookPitchMax);
		}
		else
		{
			Pitch = FMath::Clamp(Pitch - DPitch * OrbitPitchStep, 0.25f, 1.5f);
		}
	}
}

void FZztCameraRig::SetGhost(bool bOn, float PlayerX, float PlayerZ)
{
	if (bOn == bGhost)
	{
		return;
	}
	bGhost = bOn;
	if (bOn)
	{
		GhostAt = FVector(PlayerX, 0.f, PlayerZ);
	}
}

void FZztCameraRig::DriftGhost(float DX, float DZ, float DeltaSeconds)
{
	if (!bGhost || (DX == 0.f && DZ == 0.f))
	{
		return;
	}
	const float UseYaw = bFirstPerson ? LookYaw : Yaw;
	const float Sin = FMath::Sin(UseYaw);
	const float Cos = FMath::Cos(UseYaw);
	const float Step = GhostSpeed * DeltaSeconds;
	GhostAt.X = FMath::Clamp(GhostAt.X + (Sin * DZ + Cos * DX) * Step, 0.f, BoardW);
	GhostAt.Z = FMath::Clamp(GhostAt.Z + (-Cos * DZ + Sin * DX) * Step, 0.f, BoardD);
}

void FZztCameraRig::Fog(float& OutNear, float& OutFar) const
{
	if (Mode == EZztViewMode::Classic || bIsometric)
	{
		// These look from far off through a narrow lens; the fog stays past them.
		OutNear = FlatDistance * 4.f;
		OutFar = FlatDistance * 8.f;
		return;
	}
	if (bFirstPerson)
	{
		OutNear = 34.f;
		OutFar = 95.f;
		return;
	}
	OutNear = FMath::Max(20.f, Dist * 2.2f);
	OutFar = FMath::Max(55.f, Dist * 5.f);
}

FZztCameraPose FZztCameraRig::Update(float DeltaSeconds, float PlayerX, float PlayerZ)
{
	FZztCameraPose Pose;
	if (Mode == EZztViewMode::Classic || bIsometric)
	{
		// Classic is the flat text screen (drawn straight down until the 2D
		// screen exists): the 80-column screen, the board on its left three
		// quarters. Isometric looks at the whole board from its south-east.
		const FVector Center(BoardW / 2.f, 0.f, BoardD / 2.f);
		Pose.bOrthographic = true;
		if (bIsometric && Mode == EZztViewMode::World)
		{
			// The true isometric elevation, atan(1/sqrt 2). Quarter 0 looks
			// from the south-east; each quarter turns the eye 90 degrees west.
			const float K = bSnapNext ? 1.f : 1.f - FMath::Exp(-DeltaSeconds * 8.f);
			IsoYaw = LerpAngle(IsoYaw, PI / 4.f - IsoQuarter * PI / 2.f, K);
			DrawnIsoWidth = FMath::Lerp(DrawnIsoWidth, IsoWidth, K);
			FVector Goal = bGhost ? GhostAt : FVector(PlayerX, 0.f, PlayerZ);
			// Past the board's own size there is nothing to follow.
			const float HalfW = FMath::Min(DrawnIsoWidth * 0.5f, BoardW / 2.f);
			const float HalfD = FMath::Min(DrawnIsoWidth * 0.32f, BoardD / 2.f);
			Goal.X = FMath::Clamp(Goal.X, HalfW, BoardW - HalfW);
			Goal.Z = FMath::Clamp(Goal.Z, HalfD, BoardD - HalfD);
			IsoTarget = bSnapNext ? Goal : FMath::Lerp(IsoTarget, Goal, K);
			const float Far = FlatDistance;
			const float Elev = FMath::DegreesToRadians(35.264f);
			Pose.Look = IsoTarget;
			Pose.Eye = IsoTarget + FVector(FMath::Sin(IsoYaw) * FMath::Cos(Elev), FMath::Sin(Elev), FMath::Cos(IsoYaw) * FMath::Cos(Elev)) * Far;
			Pose.OrthoWidth = DrawnIsoWidth;
		}
		else
		{
			const FVector ScreenCenter(40.f, 0.f, BoardD / 2.f);
			Pose.Look = ScreenCenter;
			// A hair off vertical so "up" on screen stays north.
			Pose.Eye = ScreenCenter + FVector(0.f, FlatDistance, 0.01f);
			Pose.OrthoWidth = 80.f;
		}
		bSnapNext = false;
		return Pose;
	}

	const float K = bSnapNext ? 1.f : 1.f - FMath::Exp(-DeltaSeconds * 10.f);
	const float TurnK = bSnapNext ? 1.f : 1.f - FMath::Exp(-DeltaSeconds * 12.f);
	DrawnDist = FMath::Lerp(DrawnDist, Dist, K);
	const float GoalBlend = bFirstPerson ? 1.f : 0.f;
	if (bSnapNext)
	{
		Blend = GoalBlend;
	}
	else
	{
		const float Step = DeltaSeconds / BlendSeconds;
		Blend = GoalBlend > Blend ? FMath::Min(GoalBlend, Blend + Step) : FMath::Max(GoalBlend, Blend - Step);
	}
	bSnapNext = false;

	LookYaw = LerpAngle(LookYaw, Facing * PI / 2.f, TurnK);
	const float T = Ease(Blend);
	Pose.VerticalFov = FovOrbit + (FovFirst - FovOrbit) * T;

	// A ghost is already where it wants to be; only a body needs following,
	// and only a camera looking at you from a distance is clamped.
	FVector Goal = bGhost ? GhostAt : FVector(PlayerX, 0.f, PlayerZ);
	if (!bGhost && !bFirstPerson)
	{
		ClampTarget(Goal, DrawnDist);
	}
	Target = FMath::Lerp(Target, Goal, bGhost ? 1.f : K);

	const FVector OrbitEye(
		Target.X - FMath::Sin(Yaw) * FMath::Cos(Pitch) * DrawnDist,
		FMath::Sin(Pitch) * DrawnDist,
		Target.Z + FMath::Cos(Yaw) * FMath::Cos(Pitch) * DrawnDist);
	const FVector OrbitLook(Target.X, 0.6f, Target.Z);
	const FVector FirstEye(Target.X, EyeHeight, Target.Z);
	// The -0.03 is the horizon: a head looks very slightly down.
	const FVector FirstLook(
		FirstEye.X + FMath::Sin(LookYaw),
		EyeHeight - 0.03f + FMath::Tan(LookPitch),
		FirstEye.Z - FMath::Cos(LookYaw));

	Pose.Eye = FMath::Lerp(OrbitEye, FirstEye, T);
	Pose.Look = FMath::Lerp(OrbitLook, FirstLook, T);
	return Pose;
}

uint16 ZztInput3D::FacingMask(uint16 Mask, int32 Facing)
{
	const uint16 FacingMasks[4] = {Zzt::MaskUp, Zzt::MaskRight, Zzt::MaskDown, Zzt::MaskLeft};
	const uint16 Wire = Zzt::MaskUp | Zzt::MaskDown | Zzt::MaskLeft | Zzt::MaskRight | Zzt::MaskShift | Zzt::MaskShoot;
	uint16 Out = Mask & (Zzt::MaskShift | Zzt::MaskShoot);
	if (Mask & Zzt::MaskUp)
	{
		Out |= FacingMasks[Facing];
	}
	if (Mask & Zzt::MaskDown)
	{
		Out |= FacingMasks[(Facing + 2) % 4];
	}
	if (Mask & Zzt::MaskLeft)
	{
		Out |= FacingMasks[(Facing + 3) % 4];
	}
	if (Mask & Zzt::MaskRight)
	{
		Out |= FacingMasks[(Facing + 1) % 4];
	}
	return Out & Wire;
}
