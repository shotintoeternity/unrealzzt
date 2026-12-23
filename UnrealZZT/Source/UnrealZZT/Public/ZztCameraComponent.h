// The camera with its projection centre moved: zztmmo draws the 3D view on a
// canvas covering only the board's 60 columns, so the world is centred in the
// board area, not under the sidebar. Unreal renders the whole window, so the
// view's centre is shifted left by OffCenterX (a fraction of the screen in
// normalized device units) instead.
#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "ZztCameraComponent.generated.h"

UCLASS()
class UNREALZZT_API UZztCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	// 0 is centred; the board's middle, 30 of 80 columns in, is 0.25 (the
	// engine adds it to the projection, which moves the view's centre left).
	float OffCenterX = 0.f;

	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override
	{
		Super::GetCameraView(DeltaTime, DesiredView);
		DesiredView.OffCenterProjectionOffset = FVector2D(OffCenterX, 0.f);
	}
};
