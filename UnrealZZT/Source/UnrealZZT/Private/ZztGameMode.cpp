#include "ZztGameMode.h"

#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "HAL/IConsoleManager.h"
#include "ZztView3D.h"
#include "ZztConnection.h"
#include "ZztHud.h"
#include "ZztPawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogZzt, Log, All);

AZztGameMode::AZztGameMode()
{
	DefaultPawnClass = AZztPawn::StaticClass();
	HUDClass = AZztHud::StaticClass();
}

void AZztGameMode::StartPlay()
{
	Super::StartPlay();

	SetUpPicture();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	View = GetWorld()->SpawnActor<AZztView3D>(AZztView3D::StaticClass(), FTransform::Identity, Params);

	Connection = NewObject<UZztConnection>(this);
	Connection->OnFrame.AddUObject(this, &AZztGameMode::HandleFrame);
	Connection->OnStatus.AddUObject(this, &AZztGameMode::HandleStatus);
	Connection->Connect(TEXT("Unreal"));
}

void AZztGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Connection)
	{
		Connection->Close();
	}
	Super::EndPlay(EndPlayReason);
}

void AZztGameMode::SetUpPicture()
{
	// zztmmo's shader writes the exact EGA values to the screen, unlit. Here
	// the material emits them in linear, so everything between the material
	// and the screen is made neutral: a fixed exposure of one, no tone curve
	// or gamut expansion, no bloom, vignette, grain or motion blur, and no
	// temporal smearing of the nearest-sampled glyphs (antialias: false).
	APostProcessVolume* Volume = GetWorld()->SpawnActor<APostProcessVolume>();
	if (Volume)
	{
		Volume->bUnbound = true;
		Volume->Priority = 100.f;
		FPostProcessSettings& P = Volume->Settings;
		P.bOverride_AutoExposureMethod = true;
		P.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		P.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		P.AutoExposureApplyPhysicalCameraExposure = false;
		P.bOverride_AutoExposureBias = true;
		P.AutoExposureBias = 0.f;
		P.bOverride_ToneCurveAmount = true;
		P.ToneCurveAmount = 0.f;
		P.bOverride_ExpandGamut = true;
		P.ExpandGamut = 0.f;
		P.bOverride_BlueCorrection = true;
		P.BlueCorrection = 0.f;
		P.bOverride_BloomIntensity = true;
		P.BloomIntensity = 0.f;
		P.bOverride_VignetteIntensity = true;
		P.VignetteIntensity = 0.f;
		P.bOverride_FilmGrainIntensity = true;
		P.FilmGrainIntensity = 0.f;
		P.bOverride_MotionBlurAmount = true;
		P.MotionBlurAmount = 0.f;
		P.bOverride_SceneFringeIntensity = true;
		P.SceneFringeIntensity = 0.f;
	}
	if (IConsoleVariable* AA = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		AA->Set(0, ECVF_SetByCode);
	}
}

void AZztGameMode::HandleFrame(const FZztFrame& Frame)
{
	if (Frame.bBoardState && View)
	{
		View->ApplyFrame(Frame);
		if (Frame.Players.Num() > 0)
		{
			View->SetRoster(Frame.Players);
		}
	}
	if (Frame.bSnapshot && Frame.BoardId != LastBoardId)
	{
		// The server drops a player's open scrolls when they change boards,
		// and none could be answered on the new one.
		Scrolls.Clear();
		LastBoardId = Frame.BoardId;
	}
	if (Frame.bHasHud)
	{
		LastHud = Frame.Hud;
		bHaveHud = true;
	}
	for (const FZztProtocolEvent& Event : Frame.Events)
	{
		Scrolls.Offer(Event, Connection ? Connection->GetMyStatId() : -1);
	}
}

void AZztGameMode::ScrollChoose()
{
	if (Scrolls.IsOpen())
	{
		SendReply(Scrolls.Choose());
	}
}

void AZztGameMode::ScrollCancel()
{
	if (Scrolls.IsOpen())
	{
		SendReply(Scrolls.Cancel());
	}
}

void AZztGameMode::SendReply(const FZztScrollReply& Reply)
{
	if (Connection)
	{
		Connection->SendScrollReply(Reply.StatId, Reply.Label);
	}
}

void AZztGameMode::HandleStatus(const FString& Status)
{
	UE_LOG(LogZzt, Log, TEXT("%s"), *Status);
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 6.f, FColor::Cyan, FString::Printf(TEXT("ZZT: %s"), *Status));
	}
}
