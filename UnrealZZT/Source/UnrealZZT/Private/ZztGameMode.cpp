#include "ZztGameMode.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/SkyLight.h"
#include "EngineUtils.h"
#include "ZztBoard.h"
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

	EnsureLighting();

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Board = GetWorld()->SpawnActor<AZztBoard>(AZztBoard::StaticClass(), FTransform::Identity, Params);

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

void AZztGameMode::EnsureLighting()
{
	UWorld* World = GetWorld();
	if (TActorIterator<ADirectionalLight>(World))
	{
		return; // the level brings its own lighting
	}

	ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
		FTransform(FRotator(-48.f, 35.f, 0.f), FVector::ZeroVector));
	if (UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
	{
		SunLight->SetMobility(EComponentMobility::Movable);
		SunLight->SetIntensity(8.f);
		SunLight->SetAtmosphereSunLight(true);
	}

	World->SpawnActor<ASkyAtmosphere>(ASkyAtmosphere::StaticClass(), FTransform::Identity);

	ASkyLight* Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(), FTransform::Identity);
	if (USkyLightComponent* SkyLight = Sky->GetLightComponent())
	{
		SkyLight->SetMobility(EComponentMobility::Movable);
		SkyLight->bRealTimeCapture = true;
		SkyLight->RecaptureSky();
	}
}

void AZztGameMode::HandleFrame(const FZztFrame& Frame)
{
	if (Frame.bBoardState && Board)
	{
		Board->ApplyFrame(Frame);
	}
	if (Frame.bSnapshot && Frame.BoardId != LastBoardId)
	{
		// The server drops a player's open scrolls when they change boards,
		// and none could be answered on the new one.
		Scrolls.Clear();
		LastBoardId = Frame.BoardId;
	}
	for (const FZztProtocolEvent& Event : Frame.Events)
	{
		Scrolls.Offer(Event, Connection ? Connection->GetMyStatId() : -1);
	}
	if (Frame.bHasYou)
	{
		APlayerController* Controller = GetWorld()->GetFirstPlayerController();
		if (AZztPawn* Pawn = Controller ? Cast<AZztPawn>(Controller->GetPawn()) : nullptr)
		{
			Pawn->SetOwnStatIdentity(Frame.You.StatIdentity);
		}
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
