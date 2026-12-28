#include "ZztGameMode.h"

#include "Framework/Application/NavigationConfig.h"
#include "Framework/Application/SlateApplication.h"

#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PointLight.h"
#include "Components/PointLightComponent.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureCube.h"
#include "Engine/ExponentialHeightFog.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Materials/MaterialInterface.h"
#include "HAL/IConsoleManager.h"
#include "ZztView3D.h"
#include "ZztConnection.h"
#include "ZztHud.h"
#include "ZztTextScreen.h"
#include "ZztSoundWave.h"
#include "ZztSpeaker.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "ZztPawn.h"
#include "ZztTitle.h"
#include "ZztWorldSearch.h"
#include "ZztColorPicker.h"
#include "ZztDream.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "Misc/ConfigCacheIni.h"
#include "GenericPlatform/GenericPlatformHttp.h"
#include "Kismet/KismetSystemLibrary.h"

DEFINE_LOG_CATEGORY_STATIC(LogZzt, Log, All);

AZztGameMode::AZztGameMode()
{
	DefaultPawnClass = AZztPawn::StaticClass();
	HUDClass = AZztHud::StaticClass();
}

void AZztGameMode::StartPlay()
{
	Super::StartPlay();

	// The arrows and Tab are the game's keys (and the editor's), never
	// Slate's focus navigation, which would take them once the editor shows
	// the mouse.
	if (FSlateApplication::IsInitialized())
	{
		TSharedRef<FNavigationConfig> Navigation = MakeShared<FNavigationConfig>();
		Navigation->bKeyNavigation = false;
		Navigation->bTabNavigation = false;
		Navigation->bAnalogNavigation = false;
		FSlateApplication::Get().SetNavigationConfig(Navigation);
	}

	SetUpPicture();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	View = GetWorld()->SpawnActor<AZztView3D>(AZztView3D::StaticClass(), FTransform::Identity, Params);

	Connection = NewObject<UZztConnection>(this);
	Connection->OnFrame.AddUObject(this, &AZztGameMode::HandleFrame);
	Connection->OnStatus.AddUObject(this, &AZztGameMode::HandleStatus);
	Connection->OnRefused.AddWeakLambda(this, [this](const FString& Reason, const TArray<FString>& Lines)
	{
		// main.ts refuseJoin: back to the title, with the server's reason on top.
		LeaveToTitle();
		Scrolls.OfferWindow(Reason, Lines, true);
	});

	// main.ts opens on the title screen of the world the address names; -ZztPlay
	// skips straight into it.
	GConfig->GetString(TEXT("ZZTMMO"), TEXT("PlayerColor"), PlayerColor, GGameUserSettingsIni);
	if (!FZztColorPicker::IsHexColor(PlayerColor))
	{
		PlayerColor.Reset();
	}
	Title = NewObject<UZztTitle>(this);
	Title->Init(Connection->HttpBase());
	if (FParse::Param(FCommandLine::Get(), TEXT("ZztPlay")))
	{
		Title->Show(Connection->UrlWorld());
		PlayWorld();
	}
	else
	{
		ShowTitle(Connection->UrlWorld());
	}

	int32 StoredLook = 0;
	if (!GConfig->GetInt(TEXT("ZZTMMO"), TEXT("Look"), StoredLook, GGameUserSettingsIni))
	{
		bool bStoredPhotoreal = false;
		GConfig->GetBool(TEXT("ZZTMMO"), TEXT("Photoreal"), bStoredPhotoreal, GGameUserSettingsIni);
		StoredLook = bStoredPhotoreal ? 1 : 0;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("ZztPhotoreal")))
	{
		StoredLook = 2;
	}
	// -ZztLook=0, 1 or 2 opens in that look whatever was saved.
	FParse::Value(FCommandLine::Get(), TEXT("ZztLook="), StoredLook);
	ApplyLook(StoredLook);

	// The PC speaker, playing for the whole session.
	Speaker = MakeShared<FZztSpeaker, ESPMode::ThreadSafe>(48000);
	SpeakerWave = NewObject<UZztSoundWave>(this);
	SpeakerWave->Speaker = Speaker;
	SpeakerAudio = UGameplayStatics::CreateSound2D(GetWorld(), SpeakerWave, 1.f, 1.f, 0.f, nullptr, true, false);
	if (SpeakerAudio)
	{
		SpeakerAudio->Play();
	}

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
	Picture = Volume;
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

namespace
{
	// Where the sun stands, in degrees: how far below the horizon it points
	// (pitch) and its compass turn (yaw). Console variables, so the light can
	// be tuned in a running game.
	TAutoConsoleVariable<float> CVarSunPitch(TEXT("zzt.SunPitch"), -40.f, TEXT("The photoreal sun's pitch, degrees (negative points down)."));
	TAutoConsoleVariable<float> CVarSunYaw(TEXT("zzt.SunYaw"), 135.f, TEXT("The photoreal sun's yaw, degrees."));

	// The photoreal light: a late-afternoon sun, the sky's fill, and the
	// exposure that puts a sunlit white face near white.
	constexpr float SunLux = 6.f;
	// How far from the camera shadows are drawn, in centimetres: across a
	// board, and out to one seen from the isometric camera.
	constexpr float ShadowDistance = 12000.f;
	constexpr float FarShadowDistance = 220000.f;
	constexpr float FarShadowBias = 6.f;
	constexpr float SkyIntensity = 2.f;
	// True photoreal fills its shade more: its exposure is lower.
	constexpr float RealSkyIntensity = 5.f;
	TAutoConsoleVariable<float> CVarDioramaExposure(TEXT("zzt.DioramaExposure"), 0.5f, TEXT("The diorama's exposure bias, in stops; read when the look changes."));
	// True photoreal's textures are far lighter than the EGA colours the
	// diorama is exposed for.
	constexpr float RealExposureBias = 0.2f;
}

void AZztGameMode::CycleLook()
{
	const int32 Current = bReal ? 2 : bPhotoreal ? 1 : 0;
	ApplyLook((Current + 1) % 3);
	GConfig->SetInt(TEXT("ZZTMMO"), TEXT("Look"), bReal ? 2 : bPhotoreal ? 1 : 0, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void AZztGameMode::ApplyLook(int32 Look)
{
	ApplyPhotoreal(Look >= 1);
	bReal = bPhotoreal && Look == 2 && View && View->SetReal(true);
	if (!bReal && View)
	{
		View->SetReal(false);
	}
	if (Picture)
	{
		Picture->Settings.AutoExposureBias = bReal ? RealExposureBias : bPhotoreal ? CVarDioramaExposure.GetValueOnGameThread() : 0.f;
	}
	// The diorama is a model on a table: no weather between it and the eye.
	// The isometric camera stands far enough off for haze to cover the board.
	if (HeightFog)
	{
		HeightFog->SetActorHiddenInGame(!bReal);
		HeightFog->GetComponent()->SetVisibility(bReal);
	}
	if (Atmosphere)
	{
		Atmosphere->GetComponent()->SetAerialPespectiveViewDistanceScale(bReal ? 1.f : 0.f);
	}
	// True photoreal has a sky with weather in it: the engine's own
	// volumetric clouds, lit by the sun and the atmosphere.
	if (bReal && !Clouds && GetWorld())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Clouds = GetWorld()->SpawnActor<AVolumetricCloud>(AVolumetricCloud::StaticClass(), FTransform::Identity, Params);
		if (Clouds)
		{
			if (UMaterialInterface* Cloud = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst")))
			{
				Clouds->FindComponentByClass<UVolumetricCloudComponent>()->SetMaterial(Cloud);
			}
		}
	}
	if (Clouds)
	{
		Clouds->SetActorHiddenInGame(!bReal);
		Clouds->GetRootComponent()->SetVisibility(bReal, true);
	}
}

void AZztGameMode::SetFarCamera(bool bFar)
{
	UDirectionalLightComponent* L = Sun ? Cast<UDirectionalLightComponent>(Sun->GetLightComponent()) : nullptr;
	const float Wanted = bFar && !bReal ? FarShadowDistance : ShadowDistance;
	if (!L || L->DynamicShadowDistanceMovableLight == Wanted)
	{
		return;
	}
	L->SetDynamicShadowDistanceMovableLight(Wanted);
	// From that far off a shadow texel is coarse enough for the floor to
	// shadow itself in stripes; a larger bias lifts it clear.
	if (IConsoleVariable* Bias = IConsoleManager::Get().FindConsoleVariable(TEXT("r.Shadow.Virtual.NormalBias")))
	{
		if (NearShadowBias < 0.f)
		{
			NearShadowBias = Bias->GetFloat();
		}
		Bias->Set(Wanted == FarShadowDistance ? FarShadowBias : NearShadowBias, ECVF_SetByCode);
	}
}

void AZztGameMode::ApplyPhotoreal(bool bOn)
{
	if (!View || !View->SetPhotoreal(bOn))
	{
		if (bOn)
		{
			UE_LOG(LogZzt, Warning, TEXT("photoreal look unavailable: run tools/make_view3d_lit_material.py"));
		}
		bOn = false;
	}
	bPhotoreal = bOn;
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (bOn && !Sun)
	{
		// A late-afternoon sun over the isometric camera's shoulder, so the
		// faces that view looks at are sunlit and the walls' shadows fall
		// away from it, across the board.
		Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FVector(3000.f, 2200.f, 3000.f), FRotator(CVarSunPitch.GetValueOnGameThread(), CVarSunYaw.GetValueOnGameThread(), 0.f), Params);
		if (UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
		{
			L->SetMobility(EComponentMobility::Movable);
			L->SetIntensity(SunLux);
			L->SetLightColor(FLinearColor(1.f, 0.95f, 0.86f));
			L->SetAtmosphereSunLight(true);
			L->SetCastShadows(true);
			L->SetDynamicShadowDistanceMovableLight(ShadowDistance);
			L->SetDynamicShadowCascades(4);
		}
		Atmosphere = World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FTransform::Identity, Params);
		Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FVector(3000.f, 2200.f, 500.f), FRotator::ZeroRotator, Params);
		if (USkyLightComponent* S = Sky->GetLightComponent())
		{
			S->SetMobility(EComponentMobility::Movable);
			// A photographed daylight sky, when the Starter Content is there,
			// fills the shade the way a real one does; otherwise the sky the
			// atmosphere draws is captured as it renders.
			UTextureCube* Daylight = LoadObject<UTextureCube>(nullptr,
				TEXT("/Game/StarterContent/HDRI/HDRI_Epic_Courtyard_Daylight.HDRI_Epic_Courtyard_Daylight"));
			if (Daylight)
			{
				S->bRealTimeCapture = false;
				S->SourceType = ESkyLightSourceType::SLS_SpecifiedCubemap;
				S->SetCubemap(Daylight);
			}
			else
			{
				S->bRealTimeCapture = true;
				S->SourceType = ESkyLightSourceType::SLS_CapturedScene;
			}
			S->SetIntensity(SkyIntensity);
			S->RecaptureSky();
		}
		HeightFog = World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(), FVector(0.f, 0.f, -200.f), FRotator::ZeroRotator, Params);
		if (UExponentialHeightFogComponent* F = HeightFog->GetComponent())
		{
			F->SetFogDensity(0.012f);
			F->SetFogHeightFalloff(0.4f);
			F->SetStartDistance(1500.f);
		}
	}
	for (AActor* Actor : TArray<AActor*>{Sun, Sky, Atmosphere, HeightFog})
	{
		if (Actor)
		{
			Actor->SetActorHiddenInGame(!bOn);
			Actor->GetRootComponent()->SetVisibility(bOn, true);
		}
	}
	if (Picture)
	{
		FPostProcessSettings& P = Picture->Settings;
		// The flat look keeps the EGA values exact; the photoreal one is a
		// photograph of the board: filmic tone, bloom on the glowing ink,
		// ambient occlusion in the corners, a little vignette, Lumen light.
		P.ToneCurveAmount = bOn ? 1.f : 0.f;
		// The flat look's EGA values are exact at no exposure bias; the lit
		// look is a photograph, exposed for its sunlit faces.
		P.AutoExposureBias = bOn ? CVarDioramaExposure.GetValueOnGameThread() : 0.f;
		P.BloomIntensity = bOn ? 0.45f : 0.f;
		P.VignetteIntensity = bOn ? 0.3f : 0.f;
		P.bOverride_AmbientOcclusionIntensity = bOn;
		P.AmbientOcclusionIntensity = 0.65f;
		P.bOverride_AmbientOcclusionRadius = bOn;
		P.AmbientOcclusionRadius = 120.f;
		P.bOverride_DynamicGlobalIlluminationMethod = bOn;
		P.DynamicGlobalIlluminationMethod = EDynamicGlobalIlluminationMethod::Lumen;
		P.bOverride_ReflectionMethod = bOn;
		P.ReflectionMethod = EReflectionMethod::Lumen;
	}
	if (IConsoleVariable* AA = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod")))
	{
		// Temporal super resolution smooths the lit edges; the flat look keeps
		// every glyph texel sharp.
		AA->Set(bOn ? 4 : 0, ECVF_SetByCode);
	}
}

void AZztGameMode::UpdateDarkness()
{
	if (Sun)
	{
		const FRotator Wanted(CVarSunPitch.GetValueOnGameThread(), CVarSunYaw.GetValueOnGameThread(), 0.f);
		if (!Sun->GetActorRotation().Equals(Wanted, 0.01f))
		{
			Sun->SetActorRotation(Wanted);
		}
	}
	if (!bPhotoreal || !Sun || !View)
	{
		if (Lantern)
		{
			Lantern->GetLightComponent()->SetVisibility(false);
		}
		return;
	}
	// A dark room (ZZT's dark board: squares the player cannot see) puts the
	// sun and sky out, and the player's own light takes over.
	const bool bDark = !bOnTitle && View->IsDark();
	if (ULightComponent* L = Sun->GetLightComponent())
	{
		L->SetIntensity(bDark ? 0.02f : SunLux);
	}
	if (Sky)
	{
		Sky->GetLightComponent()->SetIntensity(bDark ? 0.04f : bReal ? RealSkyIntensity : SkyIntensity);
	}
	const bool bHaveSquare = Connection && Connection->GetMyX() > 0;
	if (!bDark || !bHaveSquare)
	{
		if (Lantern)
		{
			Lantern->GetLightComponent()->SetVisibility(false);
		}
		return;
	}
	if (!Lantern)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Lantern = GetWorld()->SpawnActor<APointLight>(APointLight::StaticClass(), FTransform::Identity, Params);
		if (UPointLightComponent* P = Cast<UPointLightComponent>(Lantern->GetLightComponent()))
		{
			P->SetMobility(EComponentMobility::Movable);
			P->SetIntensityUnits(ELightUnits::Candelas);
			P->SetLightColor(FLinearColor(1.f, 0.72f, 0.42f));
			P->SetCastShadows(true);
		}
	}
	// ZZT's torch shows the squares within (dx^2 + (2 dy)^2) < 50 of the
	// player: about seven columns across the board. Without one only the
	// player's own square shows, so the glimmer reaches little further.
	const bool bTorch = bHaveHud && LastHud.TorchTicks > 0;
	const FVector At = AZztView3D::ToUnreal(Connection->GetMyX() - 0.5f, 1.2f, (Connection->GetMyY() - 0.5f) * AZztView3D::TileDepth);
	// At is in the board's own space; the board stands where its actor does.
	Lantern->SetActorLocation(View->GetActorTransform().TransformPosition(At));
	if (UPointLightComponent* P = Cast<UPointLightComponent>(Lantern->GetLightComponent()))
	{
		P->SetVisibility(true);
		// True photoreal is exposed lower, so its lantern burns brighter.
		P->SetIntensity((bTorch ? 45.f : 6.f) * (bReal ? 4.f : 1.f));
		P->SetAttenuationRadius(bTorch ? 800.f : 260.f);
	}
}

void AZztGameMode::HandleFrame(const FZztFrame& Frame)
{
	if (Frame.bBoardChange && View)
	{
		// startBoardTransition: capture the outgoing board, shuffle the order
		// (presentation only, so any random source will do), then apply the new
		// board; only what the text screen paints changes during the fade.
		const int32 Cells = FZztTextScreen::BoardCols * FZztTextScreen::Rows;
		TransitionOld.SetNum(Cells);
		TArray<int32> Order;
		Order.SetNum(Cells);
		for (int32 I = 0; I < Cells; ++I)
		{
			TransitionOld[I] = View->GetModel().CellAt(I % FZztTextScreen::BoardCols, I / FZztTextScreen::BoardCols);
			Order[I] = I;
		}
		FRandomStream Random(FPlatformTime::Cycles());
		for (int32 I = Cells - 1; I > 0; --I)
		{
			Order.Swap(I, Random.RandRange(0, I));
		}
		TransitionPos.SetNum(Cells);
		for (int32 I = 0; I < Cells; ++I)
		{
			TransitionPos[Order[I]] = I;
		}
		TransitionStart = GetWorld()->GetRealTimeSeconds();
	}
	if (Frame.bBoardState && View)
	{
		View->ApplyFrame(Frame);
		if (Frame.Players.Num() > 0)
		{
			View->SetRoster(Frame.Players);
			Roster = Frame.Players;
			// The players hint, only once someone other than this player is here.
			const int64 Self = Connection ? Connection->GetPlayerId() : 0;
			if (Roster.ContainsByPredicate([Self](const FZztPlayer& P) { return P.Id != Self && P.Id != 0; }))
			{
				TryShowHint(TEXT("players"));
			}
		}
	}
	if (Frame.bSnapshot && !Frame.bBoardChange)
	{
		// main.ts disconnect: a pause does not outlast the connection it was on.
		bPaused = false;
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
		// main.ts updateSidebar: the B key's sound setting comes back in the HUD.
		if (Speaker.IsValid())
		{
			Speaker->SetEnabled(Frame.Hud.bSoundEnabled);
		}
	}
	if (Frame.bHasChat)
	{
		// chatLineText: "<from> text", or "[PM from x] text" / "[PM to y] text".
		FString Line;
		if (Frame.bChatPrivate)
		{
			Line = Frame.bChatOutgoing
				? FString::Printf(TEXT("[PM to %s] %s"), Frame.ChatTo.IsEmpty() ? TEXT("player") : *Frame.ChatTo, *Frame.ChatText)
				: FString::Printf(TEXT("[PM from %s] %s"), Frame.ChatFrom.IsEmpty() ? TEXT("player") : *Frame.ChatFrom, *Frame.ChatText);
		}
		else
		{
			Line = FString::Printf(TEXT("<%s> %s"), *Frame.ChatFrom, *Frame.ChatText);
		}
		AddChatLine(Line, Frame.ChatFrom, Frame.ChatPlayerId);
		if (!Frame.bChatPrivate && Frame.ChatPlayerId != 0 && Connection && Frame.ChatPlayerId != Connection->GetPlayerId())
		{
			TryShowHint(TEXT("chat"));
		}
	}
	if (Frame.bHasAnnounce)
	{
		// handleAnnounceMessage: held a little past the time it names.
		Announcement = Frame.AnnounceText;
		AnnouncementUntil = GetWorld()->GetRealTimeSeconds() + Frame.AnnounceSeconds + 8.0;
		if (Frame.bSessionEnded)
		{
			// A kick ends the game here too, or the reconnect would walk the
			// player straight back in.
			LeaveToTitle();
			return;
		}
	}
	if (!Frame.ResultType.IsEmpty())
	{
		if (Frame.ResultType == TEXT("blockResult"))
		{
			if (Frame.bResultFlag)
			{
				BlockedIds.Add(Frame.ResultPlayerId);
			}
			else
			{
				BlockedIds.Remove(Frame.ResultPlayerId);
			}
		}
		if (Frame.bResultShow)
		{
			const FString Title = Frame.ResultType == TEXT("blockResult") ? TEXT("Players") : TEXT("Private Message");
			Scrolls.OfferWindow(Title, {FString(), TEXT("  ") + Frame.ResultText, FString()}, true);
		}
	}
	for (const FZztProtocolEvent& Event : Frame.Events)
	{
		HandleEvent(Event);
	}
}

bool AZztGameMode::TransitionCell(int32 X, int32 Y, uint8& OutCh, uint8& OutColor) const
{
	if (TransitionStart < 0.0 || X < 0 || X >= FZztTextScreen::BoardCols || Y < 0 || Y >= FZztTextScreen::Rows)
	{
		return false;
	}
	// TRANSITION_DURATION_MS 420 over both phases: the fill, then the reveal.
	const int32 Total = TransitionPos.Num();
	const double Elapsed = GetWorld()->GetRealTimeSeconds() - TransitionStart;
	const int32 Step = FMath::Min(2 * Total, static_cast<int32>(Elapsed / 0.42 * 2 * Total));
	if (Step >= 2 * Total)
	{
		return false;
	}
	const int32 Index = Y * FZztTextScreen::BoardCols + X;
	const int32 Pos = TransitionPos[Index];
	if (Step < Total)
	{
		if (Pos < Step)
		{
			OutCh = 0xDB;
			OutColor = 0x05;
		}
		else
		{
			OutCh = TransitionOld[Index].Ch;
			OutColor = TransitionOld[Index].Color;
		}
		return true;
	}
	if (Pos < Step - Total)
	{
		return false; // revealed: the new board
	}
	OutCh = 0xDB;
	OutColor = 0x05;
	return true;
}

bool AZztGameMode::IsMine(const FZztProtocolEvent& Event) const
{
	// main.ts isMine: room-wide broadcasts filtered to this player's own.
	const int32 Mine = Connection ? Connection->GetMyStatId() : -1;
	return Mine < 0 || Event.StatId == Mine;
}

void AZztGameMode::HandleEvent(const FZztProtocolEvent& Event)
{
	// main.ts handleProtocolEvent, for the events this client acts on.
	if (Event.Type == TEXT("sound"))
	{
		if (Speaker.IsValid())
		{
			Speaker->Queue(Event.Priority, Event.Notes);
		}
	}
	else if (Event.Type == TEXT("walkClick"))
	{
		if (Speaker.IsValid())
		{
			Speaker->Click(Event.FreqHz);
		}
	}
	else if (Event.Type == TEXT("scroll"))
	{
		Scrolls.Offer(Event, Connection ? Connection->GetMyStatId() : -1);
	}
	else if (Event.Type == TEXT("help"))
	{
		if (IsMine(Event))
		{
			const FString Title = !Event.Title.IsEmpty() ? Event.Title : (!Event.Filename.IsEmpty() ? Event.Filename : FString(TEXT("Help")));
			Scrolls.OfferWindow(Title, Event.Lines, true);
		}
	}
	else if (Event.Type == TEXT("pause"))
	{
		if (IsMine(Event))
		{
			bPaused = Event.bPaused;
		}
	}
	else if (Event.Type == TEXT("debugPrompt"))
	{
		if (IsMine(Event))
		{
			// GameDebugPrompt: the bare eleven-wide sidebar field, any
			// characters. Escape still sends the empty command, since vanilla
			// runs the rest of the routine either way.
			OpenEntry(FString(), FString(), 11, FString(), [this](const FString* Text)
			{
				if (Connection)
				{
					Connection->SendDebugCommand(Text ? *Text : FString());
				}
			});
		}
	}
	else if (Event.Type == TEXT("savePrompt"))
	{
		if (IsMine(Event))
		{
			Prompt = EZztPrompt::SaveName;
			PromptBuffer.Reset();
		}
	}
	else if (Event.Type == TEXT("saveResult"))
	{
		// Addressed to one client, so not gated by stat.
		TArray<FString> Lines;
		Lines.Add(FString());
		Lines.Add(Event.Error.IsEmpty() ? FString::Printf(TEXT("  Saved as %s.SAV"), *Event.Filename) : FString::Printf(TEXT("  Not saved: %s"), *Event.Error));
		Lines.Add(FString());
		Scrolls.OfferWindow(TEXT("Saving"), Lines, true);
	}
	else if (Event.Type == TEXT("death"))
	{
		if (IsMine(Event))
		{
			TryShowHint(TEXT("death"));
		}
	}
	else if (Event.Type == TEXT("quitPrompt"))
	{
		// GamePromptEndPlay's SidebarPromptYesNo("End this game? ").
		if (IsMine(Event))
		{
			OpenYesNo(TEXT("End this game? "), [this](bool bYes)
			{
				if (Connection)
				{
					Connection->SendQuitReply(bYes);
				}
			});
		}
	}
	else if (Event.Type == TEXT("quit"))
	{
		// The room has already dropped us and the score did not place:
		// straight back to the title, as GameTitleLoop does when GamePlayLoop
		// returns.
		LeaveToTitle();
	}
	else if (Event.Type == TEXT("highScoreEntry"))
	{
		// The score placed: the list with "-- You! --" in the new slot, then
		// PopupPromptString asks for a name (game.go:1892-1908).
		if (Event.Lines.Num() > 0)
		{
			Scrolls.OfferWindow(Event.Title.IsEmpty() ? TEXT("New high score") : Event.Title, Event.Lines, true);
			AfterWindows = [this]() { OpenHighScoreName(); };
		}
		else
		{
			OpenHighScoreName();
		}
	}
	else if (Event.Type == TEXT("highScores"))
	{
		// The finished list, after the name was recorded. Closing it ends the game.
		HighScoreGiveUpAt = 0.0;
		if (Event.Lines.Num() > 0)
		{
			Scrolls.OfferWindow(Event.Title.IsEmpty() ? TEXT("High scores") : Event.Title, Event.Lines, true);
			AfterWindows = [this]() { LeaveToTitle(); };
		}
		else
		{
			LeaveToTitle();
		}
	}
}

void AZztGameMode::AddChatLine(const FString& Line, const FString& From, int64 PlayerId)
{
	// handleChatMessage: kept to the last 50, the newest on the bottom row
	// for five seconds.
	ChatHistory.Add(Line);
	ChatEntries.Add({From, PlayerId});
	if (ChatHistory.Num() > 50)
	{
		ChatHistory.RemoveAt(0);
		ChatEntries.RemoveAt(0);
	}
	ChatLine = Line;
	ChatLineUntil = GetWorld()->GetRealTimeSeconds() + 5.0;
}

void AZztGameMode::OpenYesNo(const FString& Message, TFunction<void(bool)> OnAnswer)
{
	Prompt = EZztPrompt::YesNo;
	PromptMessage = Message;
	YesNoAnswer = MoveTemp(OnAnswer);
}

void AZztGameMode::OpenPopupEntry(const FString& Question, TFunction<void(const FString*)> OnSubmit)
{
	Prompt = EZztPrompt::PopupEntry;
	PromptMessage = Question;
	PromptBuffer.Reset();
	EntrySubmit = MoveTemp(OnSubmit);
}

void AZztGameMode::PopupChar(TCHAR Ch)
{
	// entryKey "any": printable ASCII, up to POPUP_FIELD_WIDTH (50 - 16).
	if (Ch >= TEXT(' ') && Ch < 0x7F && PromptBuffer.Len() < 34)
	{
		PromptBuffer.AppendChar(Ch);
	}
}

void AZztGameMode::OpenPlayers()
{
	if (Prompt != EZztPrompt::None || Scrolls.IsOpen())
	{
		return;
	}
	// blocks.ts blockCandidates: the roster by arrival (id), then people known
	// only from chat, newest first; never this player, never an id of 0.
	struct FCandidate
	{
		int64 Id = 0;
		FString Name;
		FString Handle;
		bool bHasProfile = false;
		bool bHere = false;
		bool bBlocked = false;
	};
	const int64 Self = Connection ? Connection->GetPlayerId() : 0;
	TArray<FCandidate> Candidates;
	TSet<int64> Seen;
	TArray<FZztPlayer> Arrived = Roster;
	Arrived.Sort([](const FZztPlayer& A, const FZztPlayer& B) { return A.Id < B.Id; });
	for (const FZztPlayer& Player : Arrived)
	{
		if (Player.Id == 0 || Player.Id == Self || Seen.Contains(Player.Id))
		{
			continue;
		}
		Seen.Add(Player.Id);
		const FString Name = Player.Name.TrimStartAndEnd();
		Candidates.Add({Player.Id, Name.IsEmpty() ? TEXT("player") : Name, Player.Handle.TrimStartAndEnd(), Player.bHasProfile, true, BlockedIds.Contains(Player.Id)});
	}
	for (int32 I = ChatEntries.Num() - 1; I >= 0; --I)
	{
		const FChatEntry& Entry = ChatEntries[I];
		if (Entry.PlayerId == 0 || Entry.PlayerId == Self || Seen.Contains(Entry.PlayerId))
		{
			continue;
		}
		Seen.Add(Entry.PlayerId);
		const FString Name = Entry.From.TrimStartAndEnd();
		Candidates.Add({Entry.PlayerId, Name.IsEmpty() ? TEXT("player") : Name, FString(), false, false, BlockedIds.Contains(Entry.PlayerId)});
	}
	if (Candidates.Num() == 0)
	{
		Scrolls.OfferWindow(TEXT("Players"), {FString(), TEXT("  Nobody else is here and nobody else has"), TEXT("  said anything yet."), FString()}, true);
		return;
	}
	// blockRowLabel: the id makes two players called "bob" two rows.
	TMap<FString, FCandidate> ByLabel;
	TArray<FString> Labels;
	for (const FCandidate& Candidate : Candidates)
	{
		FString Label = Candidate.Handle.IsEmpty()
			? FString::Printf(TEXT("%s #%lld"), *Candidate.Name, Candidate.Id)
			: FString::Printf(TEXT("@%s #%lld"), *Candidate.Handle, Candidate.Id);
		if (Candidate.bBlocked)
		{
			Label += TEXT(" [blocked]");
		}
		else if (Candidate.bHasProfile)
		{
			Label += TEXT(" [profile]");
		}
		else if (!Candidate.bHere)
		{
			Label += TEXT(" (elsewhere)");
		}
		Label = Label.Left(40);
		if (!ByLabel.Contains(Label))
		{
			Labels.Add(Label);
			ByLabel.Add(Label, Candidate);
		}
	}
	const TArray<FString> Header = {FString(), TEXT("  Choose someone to block or unblock."), TEXT("  Blocking only changes what YOU hear."), FString()};
	Scrolls.OfferSelectList(TEXT("Players"), Labels, [this, ByLabel](const FString& Picked)
	{
		const FCandidate* Candidate = ByLabel.Find(Picked);
		if (!Candidate)
		{
			return;
		}
		const FCandidate Target = *Candidate;
		const FString BlockVerb = Target.bBlocked ? TEXT("Unblock") : TEXT("Block");
		TArray<FString> Choices = {TEXT("Private message"), BlockVerb};
		Scrolls.OfferSelectList(TEXT("Players"), Choices, [this, Target, BlockVerb](const FString& Choice)
		{
			if (Choice == TEXT("Private message"))
			{
				const FString Label = Target.Handle.IsEmpty() ? Target.Name : TEXT("@") + Target.Handle;
				OpenPopupEntry(FString::Printf(TEXT("PM %s:"), *Label), [this, Target](const FString* Text)
				{
					if (Text && Connection)
					{
						Connection->SendRaw(ZztProtocol::PrivateMessage(Target.Id, *Text));
					}
				});
				return;
			}
			OpenYesNo(FString::Printf(TEXT("%s %s? "), *BlockVerb, *Target.Name), [this, Target](bool bYes)
			{
				if (bYes && Connection)
				{
					Connection->SendRaw(ZztProtocol::BlockMessage(Target.Id, !Target.bBlocked));
				}
			});
		});
	}, Header);
}

void AZztGameMode::OpenChat()
{
	if (Prompt == EZztPrompt::None && !Scrolls.IsOpen())
	{
		Prompt = EZztPrompt::Chat;
		PromptBuffer.Reset();
		ChatOpenedAt = GetWorld()->GetRealTimeSeconds();
	}
}

void AZztGameMode::ChatChar(TCHAR Ch)
{
	if ((Ch == TEXT('c') || Ch == TEXT('C')) && GetWorld()->GetRealTimeSeconds() - ChatOpenedAt < 0.25)
	{
		ChatOpenedAt = -1.0;
		return;
	}
	// modal.ts chatKey: printable ASCII only, at most 120.
	if (Ch >= TEXT(' ') && Ch < 0x7F && PromptBuffer.Len() < 120)
	{
		PromptBuffer.AppendChar(Ch);
	}
}

FString AZztGameMode::GetChatLine() const
{
	if (!GetWorld())
	{
		return FString();
	}
	const double Now = GetWorld()->GetRealTimeSeconds();
	if (Now < HintLineUntil)
	{
		return HintLine;
	}
	return Now < ChatLineUntil ? ChatLine : FString();
}

void AZztGameMode::TryShowHint(const FString& Key)
{
	if (SeenHints.Contains(Key))
	{
		return;
	}
	static const TMap<FString, FString> Hints = {
		{TEXT("players"), TEXT("That other face is a real person - C chats")},
		{TEXT("death"), TEXT("You respawn. Your things stay yours.")},
		{TEXT("chat"), TEXT("C opens chat. Someone just spoke.")},
		// This client's own, not the browser's.
		{TEXT("zoomIso"), TEXT("The mouse wheel zooms, and so do + and -")},
	};
	if (const FString* Text = Hints.Find(Key))
	{
		SeenHints.Add(Key);
		HintLine = *Text;
		HintLineUntil = GetWorld()->GetRealTimeSeconds() + 6.0;
	}
}

bool AZztGameMode::PromptKey(const FKey& Key)
{
	if (Prompt == EZztPrompt::None)
	{
		return false;
	}
	TakenFrame = GFrameCounter;
	if (Prompt == EZztPrompt::Chat)
	{
		// The characters come from UZztGameViewportClient; here only the keys that act.
		if (Key == EKeys::Enter)
		{
			const FString Text = PromptBuffer.TrimStartAndEnd();
			if (!Text.IsEmpty())
			{
				if (Connection)
				{
					Connection->SendChat(Text);
				}
				Prompt = EZztPrompt::None;
			}
		}
		else if (Key == EKeys::Escape)
		{
			Prompt = EZztPrompt::None;
		}
		else if (Key == EKeys::BackSpace || Key == EKeys::Left)
		{
			if (PromptBuffer.Len() > 0)
			{
				PromptBuffer.LeftChopInline(1);
			}
		}
		return true;
	}
	if (Prompt == EZztPrompt::Dream)
	{
		// modal.ts multiLineEntryKey; characters come from the viewport.
		if (Key == EKeys::Enter)
		{
			const FString Premise = PromptBuffer.TrimStartAndEnd();
			Prompt = EZztPrompt::None;
			if (!Premise.IsEmpty())
			{
				StartDream(Premise);
			}
		}
		else if (Key == EKeys::Escape)
		{
			Prompt = EZztPrompt::None;
		}
		else if ((Key == EKeys::BackSpace || Key == EKeys::Left) && PromptBuffer.Len() > 0)
		{
			PromptBuffer.LeftChopInline(1);
		}
		return true;
	}
	if (Prompt == EZztPrompt::ColorPicker)
	{
		// color_picker.ts colorPickerKey; hex digits come from the viewport.
		if (Key == EKeys::Escape)
		{
			Prompt = EZztPrompt::None;
		}
		else if (Key == EKeys::Enter)
		{
			FString Value;
			if (ColorPicker->Value(Value))
			{
				Prompt = EZztPrompt::None;
				SavePlayerColor(Value);
			}
		}
		else if (Key == EKeys::Up)
		{
			ColorPicker->Up();
		}
		else if (Key == EKeys::Down)
		{
			ColorPicker->Down();
		}
		else if (Key == EKeys::Left)
		{
			ColorPicker->Left();
		}
		else if (Key == EKeys::Right)
		{
			ColorPicker->Right();
		}
		else if (Key == EKeys::BackSpace)
		{
			ColorPicker->Backspace();
		}
		return true;
	}
	if (Prompt == EZztPrompt::WorldSearch)
	{
		// modal.ts worldSearchKey; characters come from UZztGameViewportClient.
		constexpr int32 Page = 18 - 4; // TEXT_WINDOW_PAGE
		if (Key == EKeys::Escape)
		{
			Prompt = EZztPrompt::None;
		}
		else if (Key == EKeys::Enter)
		{
			if (const FZztWorldEntry* Entry = WorldSearch->Current())
			{
				// enterWorld: picking a world shows its title board; P plays it.
				const FString World = Entry->World;
				Prompt = EZztPrompt::None;
				ShowTitle(World);
			}
		}
		else if (Key == EKeys::Up)
		{
			WorldSearch->Move(-1);
		}
		else if (Key == EKeys::Down)
		{
			WorldSearch->Move(1);
		}
		else if (Key == EKeys::PageUp)
		{
			WorldSearch->Move(-Page);
		}
		else if (Key == EKeys::PageDown)
		{
			WorldSearch->Move(Page);
		}
		else if (Key == EKeys::BackSpace)
		{
			WorldSearch->Backspace();
		}
		return true;
	}
	if (Prompt == EZztPrompt::YesNo)
	{
		// modal.ts yesNoKey: Y answers yes; N or Escape answers no.
		if (Key == EKeys::Y || Key == EKeys::N || Key == EKeys::Escape)
		{
			Prompt = EZztPrompt::None;
			TFunction<void(bool)> Answer = MoveTemp(YesNoAnswer);
			if (Answer)
			{
				Answer(Key == EKeys::Y);
			}
		}
		return true;
	}
	if (Prompt == EZztPrompt::PopupEntry || Prompt == EZztPrompt::Entry)
	{
		// entryKey: Enter submits, Escape submits nothing; characters come
		// from UZztGameViewportClient.
		if (Key == EKeys::Enter || Key == EKeys::Escape)
		{
			Prompt = EZztPrompt::None;
			TFunction<void(const FString*)> Submit = MoveTemp(EntrySubmit);
			const FString Text = PromptBuffer;
			if (Submit)
			{
				Submit(Key == EKeys::Enter ? &Text : nullptr);
			}
		}
		else if (Key == EKeys::BackSpace || Key == EKeys::Left)
		{
			if (PromptBuffer.Len() > 0)
			{
				PromptBuffer.LeftChopInline(1);
			}
		}
		return true;
	}
	// modal.ts entryKey, alphanumeric, eight wide.
	if (Key == EKeys::Enter)
	{
		// An empty name cancels, as vanilla's prompt does.
		if (Connection && !PromptBuffer.IsEmpty())
		{
			Connection->SendSaveFilename(PromptBuffer);
		}
		Prompt = EZztPrompt::None;
		return true;
	}
	if (Key == EKeys::Escape)
	{
		Prompt = EZztPrompt::None;
		return true;
	}
	if (Key == EKeys::BackSpace || Key == EKeys::Left)
	{
		if (PromptBuffer.Len() > 0)
		{
			PromptBuffer.LeftChopInline(1);
		}
		return true;
	}
	const FString Name = Key.GetFName().ToString();
	TCHAR Ch = 0;
	if (Name.Len() == 1 && FChar::IsAlpha(Name[0]))
	{
		Ch = FChar::ToUpper(Name[0]);
	}
	else
	{
		static const TCHAR* Digits[] = {TEXT("Zero"), TEXT("One"), TEXT("Two"), TEXT("Three"), TEXT("Four"), TEXT("Five"), TEXT("Six"), TEXT("Seven"), TEXT("Eight"), TEXT("Nine")};
		for (int32 D = 0; D < 10; ++D)
		{
			if (Name == Digits[D])
			{
				Ch = TEXT('0') + D;
			}
		}
	}
	if (Ch != 0 && PromptBuffer.Len() < 8)
	{
		PromptBuffer.AppendChar(Ch);
	}
	return true;
}

void AZztGameMode::ScrollChoose()
{
	if (Scrolls.IsOpen())
	{
		SendReply(Scrolls.Choose());
		RunAfterWindows();
	}
}

void AZztGameMode::ScrollCancel()
{
	if (Scrolls.IsOpen())
	{
		SendReply(Scrolls.Cancel());
		RunAfterWindows();
	}
}

void AZztGameMode::RunAfterWindows()
{
	if (!Scrolls.IsOpen() && AfterWindows)
	{
		TFunction<void()> Next = MoveTemp(AfterWindows);
		AfterWindows = nullptr;
		Next();
	}
}

void AZztGameMode::OpenHighScoreName()
{
	// ZZT-QUIRK: Escape leaves the name empty and the entry is still
	// recorded (GAME.PAS PopupPromptString clears the buffer up front).
	OpenPopupEntry(TEXT("Congratulations!  Enter your name:"), [this](const FString* Name)
	{
		if (!Connection || !Connection->SendHighScoreName(Name ? *Name : FString()))
		{
			LeaveToTitle();
			return;
		}
		// The room is already left, so nothing else will move this screen:
		// if the finished list never comes, go back to the title anyway.
		HighScoreGiveUpAt = GetWorld()->GetRealTimeSeconds() + 3.0;
	});
}

FString AZztGameMode::GetAnnouncement() const
{
	return GetWorld()->GetRealTimeSeconds() < AnnouncementUntil ? Announcement : FString();
}

void AZztGameMode::ShowTitle(const FString& World)
{
	bOnTitle = true;
	Title->Show(World);
}

void AZztGameMode::PlayWorld()
{
	// startPlay: P is the only thing that joins the chosen world's room.
	bOnTitle = false;
	Scrolls.Clear();
	Prompt = EZztPrompt::None;
	AfterWindows = nullptr;
	Title->Stop();
	bPaused = false;
	bHaveHud = false;
	LastBoardId = -1;
	Roster.Reset();
	Connection->Reset();
	Connection->PlayerColor = PlayerColor;
	Connection->Connect(TEXT("Unreal"), Title->GetWorldName());
}

void AZztGameMode::LeaveToTitle()
{
	// leaveToTitle: the run is over; chat and hints belong to it.
	Connection->ForgetRun();
	Connection->Reset();
	Scrolls.Clear();
	Prompt = EZztPrompt::None;
	AfterWindows = nullptr;
	HighScoreGiveUpAt = 0.0;
	bPaused = false;
	bHaveHud = false;
	LastBoardId = -1;
	Roster.Reset();
	ChatHistory.Reset();
	ChatEntries.Reset();
	ChatLineUntil = 0.0;
	HintLineUntil = 0.0;
	ShowTitle(Title->GetWorldName());
}

void AZztGameMode::ShowWorlds()
{
	Title->FetchWorldList([this](bool bOk, const TArray<FZztWorldEntry>& Worlds, const TArray<FZztWorldShelf>& Shelves)
	{
		if (!bOnTitle || Prompt != EZztPrompt::None)
		{
			return;
		}
		if (!bOk)
		{
			Scrolls.OfferWindow(TEXT("ZZT Worlds"), {FString(), TEXT("  Not available: the server did not answer."), FString()}, true);
			return;
		}
		if (Worlds.Num() == 0)
		{
			Scrolls.OfferWindow(TEXT("ZZT Worlds"), {FString(), TEXT("  There are no ZZT worlds."), FString()}, true);
			return;
		}
		WorldSearch = MakeShared<FZztWorldSearch>();
		WorldSearch->Entries = Worlds;
		WorldSearch->Shelves = Shelves;
		Title->Occupancy = 0;
		Title->EditorOccupancy = 0;
		for (const FZztWorldEntry& Entry : Worlds)
		{
			Title->Occupancy += Entry.Players;
			Title->EditorOccupancy += Entry.Editors;
		}
		Prompt = EZztPrompt::WorldSearch;
	});
}

void AZztGameMode::SavePlayerColor(const FString& Color)
{
	PlayerColor = Color;
	GConfig->SetString(TEXT("ZZTMMO"), TEXT("PlayerColor"), *Color, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void AZztGameMode::DreamChar(TCHAR Ch)
{
	if (Prompt != EZztPrompt::Dream)
	{
		return;
	}
	if ((Ch == TEXT('d') || Ch == TEXT('D')) && GetWorld()->GetRealTimeSeconds() - DreamOpenedAt < 0.25)
	{
		DreamOpenedAt = -1.0;
		return;
	}
	if (Ch >= TEXT(' ') && Ch < 0x80 && PromptBuffer.Len() < ZztDream::MaxPremise)
	{
		PromptBuffer.AppendChar(Ch);
	}
}

namespace
{
	FString JsonText(const TSharedRef<FJsonObject>& Obj)
	{
		FString Json;
		const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
		FJsonSerializer::Serialize(Obj, Writer);
		return Json;
	}
}

void AZztGameMode::StartDream(const FString& Premise)
{
	// startDreamGeneration: Enter is the whole submission; the job starts now.
	Scrolls.UpdateWindow(TEXT("Dreaming a world"), ZztDream::GenerationLines({}));
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("prompt"), Premise);
	Obj->SetBoolField(TEXT("async"), true);
	Obj->SetBoolField(TEXT("ground"), false);
	Title->Request(TEXT("POST"), TEXT("/api/generate"), JsonText(Obj), [this](int32 Status, const FString& Body)
	{
		if (Status < 200 || Status >= 300)
		{
			DreamFailed(TEXT("Error: ") + Body.TrimStartAndEnd(), FString(), false, FString());
			return;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		FString Id;
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty())
		{
			DreamFailed(TEXT("Error: generation server returned no job id"), FString(), false, FString());
			return;
		}
		DreamJob = Id;
		NextDreamPoll = GetWorld()->GetRealTimeSeconds() + 0.5;
	});
}

void AZztGameMode::RetryDream(const FString& JobId)
{
	// retryDreamBoard: the same job continues from its failed board.
	Scrolls.UpdateWindow(TEXT("Dreaming a world"), ZztDream::GenerationLines({}));
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("retry"), JobId);
	Obj->SetBoolField(TEXT("async"), true);
	Title->Request(TEXT("POST"), TEXT("/api/generate"), JsonText(Obj), [this, JobId](int32 Status, const FString& Body)
	{
		if (Status < 200 || Status >= 300)
		{
			DreamFailed(TEXT("Error: ") + Body.TrimStartAndEnd(), FString(), false, FString());
			return;
		}
		DreamJob = JobId;
		NextDreamPoll = GetWorld()->GetRealTimeSeconds() + 0.5;
	});
}

void AZztGameMode::PollDream()
{
	bDreamPollInFlight = true;
	const FString Id = DreamJob;
	Title->Request(TEXT("GET"), TEXT("/api/generate?id=") + FGenericPlatformHttp::UrlEncode(Id), FString(), [this, Id](int32 Status, const FString& Body)
	{
		bDreamPollInFlight = false;
		if (DreamJob != Id)
		{
			return;
		}
		FZztGenerationJob Job;
		if (Status < 200 || Status >= 300 || !ZztDream::ParseJob(Body, Job))
		{
			DreamJob.Reset();
			DreamFailed(TEXT("Error: ") + Body.TrimStartAndEnd(), FString(), false, FString());
			return;
		}
		Scrolls.UpdateWindow(TEXT("Dreaming a world"), ZztDream::GenerationLines(Job.Progress));
		if (Job.Status == TEXT("complete") && !Job.World.IsEmpty())
		{
			DreamJob.Reset();
			Scrolls.RemoveWindow(TEXT("Dreaming a world"));
			if (!bOnTitle)
			{
				return;
			}
			// enterWorld, then offerDreamRepaint for a dream that lost rooms.
			ShowTitle(Job.World);
			const FString Lost = ZztDream::SalvagedBoards(Job);
			if (!Lost.IsEmpty())
			{
				const FString Repaint = TEXT("Repaint the lost rooms now");
				Scrolls.OfferSelectList(TEXT("Some rooms would not form"), {Repaint, TEXT("Play the world as it is")},
					[this, Id, Repaint](const FString& Choice)
					{
						if (Choice == Repaint)
						{
							RetryDream(Id);
						}
					},
					{FString(), (TEXT("The dream lost: ") + Lost).Left(42), FString(), TEXT("The world is yours to play now. Its lost"),
						TEXT("rooms are stubs until they are repainted."), FString()});
			}
			return;
		}
		if (Job.Status == TEXT("failed"))
		{
			DreamJob.Reset();
			DreamFailed(Job.Error.IsEmpty() ? FString(TEXT("generation failed")) : Job.Error, Id, Job.bRetryable, Job.FailedBoard);
			return;
		}
		NextDreamPoll = GetWorld()->GetRealTimeSeconds() + 0.5;
	});
}

void AZztGameMode::DreamFailed(const FString& Message, const FString& JobId, bool bRetryable, const FString& FailedBoard)
{
	Scrolls.RemoveWindow(TEXT("Dreaming a world"));
	// handleDreamFailure: a job with resume state offers to repaint its board.
	if (bRetryable && !JobId.IsEmpty())
	{
		const FString Board = FailedBoard.IsEmpty() ? FString(TEXT("the failed board")) : FailedBoard;
		OpenYesNo(FString::Printf(TEXT("Dream failed. Repaint \"%s\"? "), *Board), [this, JobId, Message](bool bYes)
		{
			if (bYes)
			{
				RetryDream(JobId);
			}
			else
			{
				Scrolls.OfferWindow(TEXT("Dream failed"), {FString(), Message, FString(), TEXT("Try a shorter premise later.")}, true);
			}
		});
		return;
	}
	Scrolls.OfferWindow(TEXT("Dream failed"), {FString(), Message, FString(), TEXT("Try a shorter premise later.")}, true);
}

void AZztGameMode::ColorPickerChar(TCHAR Ch)
{
	if (Prompt == EZztPrompt::ColorPicker && ColorPicker.IsValid())
	{
		if ((Ch == TEXT('c') || Ch == TEXT('C')) && GetWorld()->GetRealTimeSeconds() - ColorOpenedAt < 0.25)
		{
			ColorOpenedAt = -1.0;
			return;
		}
		ColorPicker->Type(Ch);
	}
}

void AZztGameMode::WorldSearchChar(TCHAR Ch)
{
	if (Prompt == EZztPrompt::WorldSearch && WorldSearch.IsValid())
	{
		WorldSearch->Type(Ch);
	}
}

void AZztGameMode::OpenFetchedWindow(const FString& Path, const FString& FallbackTitle)
{
	Title->FetchLines(Path, [this, FallbackTitle](bool bOk, const FString& WindowTitle, const TArray<FString>& Lines)
	{
		if (!bOnTitle && !bEditing)
		{
			return;
		}
		if (!bOk)
		{
			// openUnavailable.
			Scrolls.OfferWindow(FallbackTitle, {FString(), TEXT("  Not available: the server did not answer."), FString()}, true);
			return;
		}
		Scrolls.OfferWindow(WindowTitle.IsEmpty() ? FallbackTitle : WindowTitle, Lines, true);
	});
}

void AZztGameMode::FrameTick()
{
	if (bOnTitle)
	{
		Title->Pump();
	}
	EditorTick(GetWorld()->GetRealTimeSeconds());
	UpdateDarkness();
	if (!DreamJob.IsEmpty() && !bDreamPollInFlight && GetWorld()->GetRealTimeSeconds() >= NextDreamPoll)
	{
		PollDream();
	}
	if (HighScoreGiveUpAt > 0.0 && GetWorld()->GetRealTimeSeconds() >= HighScoreGiveUpAt)
	{
		LeaveToTitle();
	}
}

void AZztGameMode::ShowSavedGames()
{
	const FString World = Title->GetWorldName();
	Title->Request(TEXT("GET"), TEXT("/api/saves?world=") + FGenericPlatformHttp::UrlEncode(World), FString(), [this](int32 Status, const FString& Body)
	{
		if (!bOnTitle)
		{
			return;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Body);
		if (Status == 0 || !FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			Scrolls.OfferWindow(TEXT("Saved Games"), {FString(), TEXT("  Not available: the server did not answer."), FString()}, true);
			return;
		}
		TArray<FString> Saves;
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (Root->TryGetArrayField(TEXT("saves"), Values))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Values)
			{
				Saves.Add(Value->AsString());
			}
		}
		if (Saves.Num() == 0)
		{
			Scrolls.OfferWindow(TEXT("Saved Games"), {FString(), TEXT("  There are no saved games."), FString()}, true);
			return;
		}
		Scrolls.OfferSelectList(TEXT("Saved Games"), Saves, [this](const FString& Name) { RestoreSavedGame(Name); });
	});
}

void AZztGameMode::RestoreSavedGame(const FString& Name)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("world"), Title->GetWorldName());
	Obj->SetStringField(TEXT("name"), Name);
	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	FJsonSerializer::Serialize(Obj, Writer);
	Title->Request(TEXT("POST"), TEXT("/api/restore"), Json, [this, Name](int32 Status, const FString& Body)
	{
		if (!bOnTitle)
		{
			return;
		}
		if (Status == 0)
		{
			Scrolls.OfferWindow(TEXT("Restore game"), {FString(), TEXT("  Not restored: the server did not answer."), FString()}, true);
			return;
		}
		if (Status < 200 || Status >= 300)
		{
			FString Reason = Body.TrimStartAndEnd();
			if (Reason.IsEmpty())
			{
				Reason = FString::Printf(TEXT("error %d"), Status);
			}
			Scrolls.OfferWindow(TEXT("Restore game"), {FString(), TEXT("  Not restored: ") + Reason, FString()}, true);
			return;
		}
		// The world changed under the title screen: repaint board 0.
		ShowTitle(Title->GetWorldName());
		Scrolls.OfferWindow(TEXT("Restore game"), {FString(), FString::Printf(TEXT("  Restored %s.SAV. Press P to play."), *Name), FString()}, true);
	});
}

bool AZztGameMode::TitleKey(const FKey& Key)
{
	if (!bOnTitle || Prompt != EZztPrompt::None || Scrolls.IsOpen())
	{
		return false;
	}
	const FString Enc = FGenericPlatformHttp::UrlEncode(Title->GetWorldName());
	if (Key == EKeys::P)
	{
		PlayWorld();
	}
	else if (Key == EKeys::W)
	{
		ShowWorlds();
	}
	else if (Key == EKeys::A)
	{
		OpenFetchedWindow(TEXT("/api/help?file=ABOUT.HLP&title=ABOUT.HLP"), TEXT("About ZZT..."));
	}
	else if (Key == EKeys::H)
	{
		OpenFetchedWindow(TEXT("/api/highscores?world=") + Enc, TEXT("High scores for ") + Title->GetWorldName());
	}
	else if (Key == EKeys::F)
	{
		OpenFetchedWindow(TEXT("/api/help?file=BETA.HLP&title=BETA.HLP"), TEXT("ZZTMMO Beta"));
	}
	else if (Key == EKeys::Q || Key == EKeys::Escape)
	{
		// KEY_ESCAPE and Q share the quit prompt, exactly as in play mode.
		OpenYesNo(TEXT("Quit ZZT? "), [this](bool bYes)
		{
			if (bYes)
			{
				UKismetSystemLibrary::QuitGame(this, nullptr, EQuitPreference::Quit, false);
			}
		});
	}
	else if (Key == EKeys::C)
	{
		// openColorPicker: the pick is stored and read again at every join.
		ColorPicker = MakeShared<FZztColorPicker>(FZztColorPicker::Open(PlayerColor));
		Prompt = EZztPrompt::ColorPicker;
		ColorOpenedAt = GetWorld()->GetRealTimeSeconds();
	}
	else if (Key == EKeys::R)
	{
		ShowSavedGames();
	}
	else if (Key == EKeys::D)
	{
		PromptBuffer.Reset();
		Prompt = EZztPrompt::Dream;
		DreamOpenedAt = GetWorld()->GetRealTimeSeconds();
	}
	else if (Key == EKeys::E)
	{
		StartEditor();
	}
	else if (Key == EKeys::G)
	{
		// Sign-in is the browser's for now.
		Scrolls.OfferWindow(TEXT("ZZTMMO"), {FString(), TEXT("  That one is in the browser version"), TEXT("  for now."), FString()}, true);
	}
	else
	{
		return false;
	}
	TakenFrame = GFrameCounter;
	return true;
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
