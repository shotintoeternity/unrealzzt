#include "ZztGameMode.h"

#include "Engine/Engine.h"
#include "Engine/PostProcessVolume.h"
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
	if (Prompt == EZztPrompt::PopupEntry)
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
