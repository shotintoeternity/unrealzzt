#include "ZztGameMode.h"

#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
#include "HAL/IConsoleManager.h"
#include "ZztView3D.h"
#include "ZztConnection.h"
#include "ZztHud.h"
#include "ZztCharInput.h"
#include "Framework/Application/SlateApplication.h"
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

	if (FSlateApplication::IsInitialized())
	{
		CharInput = MakeShared<FZztCharInput>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(CharInput);
	}
}

void AZztGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Connection)
	{
		Connection->Close();
	}
	if (CharInput.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(CharInput);
	}
	CharInput.Reset();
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
			Roster = Frame.Players;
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
	if (Frame.bHasChat)
	{
		// handleChatMessage: kept to the last 50, the newest on the bottom row
		// for five seconds.
		const FString Line = FString::Printf(TEXT("<%s> %s"), *Frame.ChatFrom, *Frame.ChatText);
		ChatHistory.Add(Line);
		if (ChatHistory.Num() > 50)
		{
			ChatHistory.RemoveAt(0);
		}
		ChatLine = Line;
		ChatLineUntil = GetWorld()->GetRealTimeSeconds() + 5.0;
	}
	for (const FZztProtocolEvent& Event : Frame.Events)
	{
		HandleEvent(Event);
	}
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
	if (Event.Type == TEXT("scroll"))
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
	else if (Event.Type == TEXT("quitPrompt"))
	{
		if (IsMine(Event))
		{
			Prompt = EZztPrompt::QuitYesNo;
		}
	}
	else if (Event.Type == TEXT("quit"))
	{
		// The room has dropped this player. With no title screen yet, join
		// again rather than sit on a board that is gone.
		Scrolls.Clear();
		Prompt = EZztPrompt::None;
		bPaused = false;
		LastBoardId = -1;
		if (Connection)
		{
			Connection->Rejoin();
		}
	}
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
	return GetWorld() && GetWorld()->GetRealTimeSeconds() < ChatLineUntil ? ChatLine : FString();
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
		// The characters come from FZztCharInput; here only the keys that act.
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
	if (Prompt == EZztPrompt::QuitYesNo)
	{
		// modal.ts yesNoKey: Y answers yes; N or Escape answers no.
		if (Key == EKeys::Y || Key == EKeys::N || Key == EKeys::Escape)
		{
			if (Connection)
			{
				Connection->SendQuitReply(Key == EKeys::Y);
			}
			Prompt = EZztPrompt::None;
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
