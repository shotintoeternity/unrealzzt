#include "ZztProtocol.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	double Num(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, double Default = 0.0)
	{
		double Value = Default;
		if (Obj.IsValid())
		{
			Obj->TryGetNumberField(Field, Value);
		}
		return Value;
	}

	const TArray<TSharedPtr<FJsonValue>>* Arr(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* Out = nullptr;
		if (Obj.IsValid() && Obj->TryGetArrayField(Field, Out))
		{
			return Out;
		}
		return nullptr;
	}

	FZztPlayer ParsePlayer(const TSharedPtr<FJsonObject>& Obj)
	{
		FZztPlayer P;
		if (!Obj.IsValid())
		{
			return P;
		}
		P.Id = static_cast<int64>(Num(Obj, TEXT("id")));
		P.StatId = static_cast<int32>(Num(Obj, TEXT("statId"), -1));
		P.StatIdentity = static_cast<uint32>(Num(Obj, TEXT("statIdentity")));
		P.X = static_cast<int32>(Num(Obj, TEXT("x")));
		P.Y = static_cast<int32>(Num(Obj, TEXT("y")));
		P.Health = static_cast<int32>(Num(Obj, TEXT("health")));
		Obj->TryGetStringField(TEXT("name"), P.Name);
		Obj->TryGetStringField(TEXT("color"), P.Color);
		Obj->TryGetStringField(TEXT("handle"), P.Handle);
		Obj->TryGetBoolField(TEXT("hasProfile"), P.bHasProfile);
		return P;
	}

	void ParseCells(const TArray<TSharedPtr<FJsonValue>>* Values, TArray<FZztCell>& Out)
	{
		if (!Values)
		{
			return;
		}
		Out.Reserve(Values->Num());
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			const TSharedPtr<FJsonObject> C = V->AsObject();
			FZztCell Cell;
			Cell.X = static_cast<int32>(Num(C, TEXT("x")));
			Cell.Y = static_cast<int32>(Num(C, TEXT("y")));
			Cell.Ch = static_cast<uint8>(Num(C, TEXT("ch")));
			Cell.Color = static_cast<uint8>(Num(C, TEXT("color")));
			Cell.Element = static_cast<uint8>(Num(C, TEXT("element")));
			Out.Add(Cell);
		}
	}

	void ParseStats(const TArray<TSharedPtr<FJsonValue>>* Values, TArray<FZztStatView>& Out)
	{
		if (!Values)
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& V : *Values)
		{
			const TSharedPtr<FJsonObject> S = V->AsObject();
			FZztStatView Stat;
			Stat.Id = static_cast<uint32>(Num(S, TEXT("id")));
			Stat.Element = static_cast<uint8>(Num(S, TEXT("element")));
			Stat.X = static_cast<int32>(Num(S, TEXT("x")));
			Stat.Y = static_cast<int32>(Num(S, TEXT("y")));
			Out.Add(Stat);
		}
	}

	void ParsePlayers(const TSharedPtr<FJsonObject>& Obj, FZztFrame& Out)
	{
		if (const TArray<TSharedPtr<FJsonValue>>* Players = Arr(Obj, TEXT("players")))
		{
			for (const TSharedPtr<FJsonValue>& V : *Players)
			{
				Out.Players.Add(ParsePlayer(V->AsObject()));
			}
		}
	}

	FZztProtocolEvent ParseEvent(const TSharedPtr<FJsonObject>& Obj)
	{
		FZztProtocolEvent Ev;
		if (!Obj.IsValid())
		{
			return Ev;
		}
		Obj->TryGetStringField(TEXT("type"), Ev.Type);
		Ev.StatId = static_cast<int32>(Num(Obj, TEXT("statId")));
		Ev.PlayerStatId = static_cast<int32>(Num(Obj, TEXT("playerStatId"), -1));
		Obj->TryGetStringField(TEXT("title"), Ev.Title);
		Obj->TryGetStringField(TEXT("filename"), Ev.Filename);
		Obj->TryGetStringField(TEXT("error"), Ev.Error);
		Obj->TryGetBoolField(TEXT("paused"), Ev.bPaused);
		Ev.Priority = static_cast<int32>(Num(Obj, TEXT("priority")));
		Ev.FreqHz = static_cast<float>(Num(Obj, TEXT("freqHz")));
		if (const TArray<TSharedPtr<FJsonValue>>* Notes = Arr(Obj, TEXT("notes")))
		{
			for (const TSharedPtr<FJsonValue>& V : *Notes)
			{
				Ev.Notes.Add(static_cast<uint8>(static_cast<int32>(V->AsNumber()) & 0xFF));
			}
		}
		if (const TArray<TSharedPtr<FJsonValue>>* Lines = Arr(Obj, TEXT("lines")))
		{
			for (const TSharedPtr<FJsonValue>& V : *Lines)
			{
				Ev.Lines.Add(V->AsString());
			}
		}
		return Ev;
	}

	void ParseEvents(const TSharedPtr<FJsonObject>& Obj, FZztFrame& Out)
	{
		if (const TArray<TSharedPtr<FJsonValue>>* Events = Arr(Obj, TEXT("events")))
		{
			for (const TSharedPtr<FJsonValue>& V : *Events)
			{
				Out.Events.Add(ParseEvent(V->AsObject()));
			}
		}
	}

	void ParseHud(const TSharedPtr<FJsonObject>& Obj, FZztFrame& Out)
	{
		const TSharedPtr<FJsonObject>* Hud = nullptr;
		if (!Obj->TryGetObjectField(TEXT("hud"), Hud) || !Hud->IsValid())
		{
			return;
		}
		Out.bHasHud = true;
		FZztHud& H = Out.Hud;
		H.Health = static_cast<int32>(Num(*Hud, TEXT("health")));
		H.Ammo = static_cast<int32>(Num(*Hud, TEXT("ammo")));
		H.Gems = static_cast<int32>(Num(*Hud, TEXT("gems")));
		H.Torches = static_cast<int32>(Num(*Hud, TEXT("torches")));
		H.TorchTicks = static_cast<int32>(Num(*Hud, TEXT("torchTicks")));
		H.EnergizerTicks = static_cast<int32>(Num(*Hud, TEXT("energizerTicks")));
		H.Score = static_cast<int32>(Num(*Hud, TEXT("score")));
		H.BoardTimeSec = static_cast<int32>(Num(*Hud, TEXT("boardTimeSec")));
		H.TimeLimitSec = static_cast<int32>(Num(*Hud, TEXT("timeLimitSec")));
		(*Hud)->TryGetBoolField(TEXT("soundEnabled"), H.bSoundEnabled);
		if (const TArray<TSharedPtr<FJsonValue>>* Keys = Arr(*Hud, TEXT("keys")))
		{
			for (int32 I = 0; I < 7 && I < Keys->Num(); ++I)
			{
				H.Keys[I] = (*Keys)[I]->AsBool();
			}
		}
	}

	void ParseSnapshot(const TSharedPtr<FJsonObject>& Obj, FZztFrame& Out)
	{
		Out.bSnapshot = true;
		Out.Protocol = static_cast<int32>(Num(Obj, TEXT("protocol")));
		Obj->TryGetStringField(TEXT("world"), Out.WorldName);
		Obj->TryGetStringField(TEXT("resumeToken"), Out.ResumeToken);
		Out.BoardId = static_cast<int32>(Num(Obj, TEXT("boardId")));
		Out.Tick = static_cast<int32>(Num(Obj, TEXT("tick")));
		const TSharedPtr<FJsonObject>* You = nullptr;
		if (Obj->TryGetObjectField(TEXT("you"), You))
		{
			Out.bHasYou = true;
			Out.You = ParsePlayer(*You);
		}
		ParsePlayers(Obj, Out);
		ParseCells(Arr(Obj, TEXT("screen")), Out.Cells);
		ParseStats(Arr(Obj, TEXT("stats")), Out.Stats);
		Out.bStatsFull = true;
		Obj->TryGetBoolField(TEXT("dark"), Out.bDark);
		ParseEvents(Obj, Out);
		ParseHud(Obj, Out);
	}

	void ParseDiff(const TSharedPtr<FJsonObject>& Obj, FZztFrame& Out)
	{
		Out.BoardId = static_cast<int32>(Num(Obj, TEXT("boardId")));
		Out.Tick = static_cast<int32>(Num(Obj, TEXT("tick")));
		ParsePlayers(Obj, Out);
		ParseCells(Arr(Obj, TEXT("cells")), Out.Cells);
		ParseStats(Arr(Obj, TEXT("stats")), Out.Stats);
		if (const TArray<TSharedPtr<FJsonValue>>* Gone = Arr(Obj, TEXT("statsGone")))
		{
			for (const TSharedPtr<FJsonValue>& V : *Gone)
			{
				Out.StatsGone.Add(static_cast<uint32>(V->AsNumber()));
			}
		}
		Obj->TryGetBoolField(TEXT("statsFull"), Out.bStatsFull);
		ParseEvents(Obj, Out);
		ParseHud(Obj, Out);
		if (const TArray<TSharedPtr<FJsonValue>>* World = Arr(Obj, TEXT("world")))
		{
			for (const TSharedPtr<FJsonValue>& V : *World)
			{
				const TSharedPtr<FJsonObject> E = V->AsObject();
				FZztWorldEvent Ev;
				E->TryGetStringField(TEXT("type"), Ev.Type);
				Ev.Id = static_cast<uint32>(Num(E, TEXT("id")));
				Ev.Element = static_cast<uint8>(Num(E, TEXT("element")));
				Ev.FromX = static_cast<int32>(Num(E, TEXT("fromX")));
				Ev.FromY = static_cast<int32>(Num(E, TEXT("fromY")));
				Ev.X = static_cast<int32>(Num(E, TEXT("x")));
				Ev.Y = static_cast<int32>(Num(E, TEXT("y")));
				Out.World.Add(Ev);
			}
		}
	}

	FString Write(const TSharedRef<FJsonObject>& Obj)
	{
		FString Out;
		const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer =
			TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out);
		FJsonSerializer::Serialize(Obj, Writer);
		return Out;
	}
}

bool ZztProtocol::ParseFrame(const FString& Json, FZztFrame& Out, FString& OutType)
{
	TSharedPtr<FJsonObject> Obj;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Obj) || !Obj.IsValid())
	{
		return false;
	}
	if (!Obj->TryGetStringField(TEXT("type"), OutType))
	{
		return false;
	}
	if (OutType == TEXT("snapshot"))
	{
		ParseSnapshot(Obj, Out);
		return true;
	}
	if (OutType == TEXT("boardChange"))
	{
		const TSharedPtr<FJsonObject>* Snapshot = nullptr;
		if (Obj->TryGetObjectField(TEXT("snapshot"), Snapshot))
		{
			ParseSnapshot(*Snapshot, Out);
			Out.bBoardChange = true;
			return true;
		}
		return false;
	}
	if (OutType == TEXT("diff"))
	{
		ParseDiff(Obj, Out);
		return true;
	}
	if (OutType == TEXT("chat"))
	{
		Out.bBoardState = false;
		Out.bHasChat = true;
		Obj->TryGetStringField(TEXT("from"), Out.ChatFrom);
		Obj->TryGetStringField(TEXT("text"), Out.ChatText);
		Out.ChatPlayerId = static_cast<int64>(Num(Obj, TEXT("playerId")));
		return true;
	}
	if (OutType == TEXT("announce") || OutType == TEXT("moderationNotice"))
	{
		Out.bBoardState = false;
		Out.bHasAnnounce = true;
		Obj->TryGetStringField(TEXT("text"), Out.AnnounceText);
		// main.ts: a notice says no time and is held as if it said 20.
		Out.AnnounceSeconds = OutType == TEXT("announce") ? static_cast<int32>(Num(Obj, TEXT("seconds"), 60)) : 20;
		Obj->TryGetBoolField(TEXT("ended"), Out.bSessionEnded);
		return true;
	}
	if (OutType == TEXT("privateMessage"))
	{
		Out.bBoardState = false;
		Out.bHasChat = true;
		Out.bChatPrivate = true;
		Obj->TryGetStringField(TEXT("from"), Out.ChatFrom);
		Obj->TryGetStringField(TEXT("text"), Out.ChatText);
		Obj->TryGetStringField(TEXT("to"), Out.ChatTo);
		Obj->TryGetBoolField(TEXT("outgoing"), Out.bChatOutgoing);
		Out.ChatPlayerId = static_cast<int64>(Num(Obj, TEXT("fromId")));
		return true;
	}
	if (OutType == TEXT("blockResult") || OutType == TEXT("privateMessageResult"))
	{
		Out.bBoardState = false;
		Out.ResultType = OutType;
		Obj->TryGetStringField(TEXT("text"), Out.ResultText);
		Out.ResultPlayerId = static_cast<int64>(Num(Obj, TEXT("playerId")));
		if (OutType == TEXT("blockResult"))
		{
			Obj->TryGetBoolField(TEXT("blocked"), Out.bResultFlag);
			Out.bResultShow = true;
		}
		else
		{
			// handlePrivateResultMessage: only a failed delivery is shown.
			bool bDelivered = false;
			Obj->TryGetBoolField(TEXT("delivered"), bDelivered);
			Out.bResultShow = !bDelivered;
		}
		return true;
	}
	if (OutType == TEXT("event"))
	{
		const TSharedPtr<FJsonObject>* Event = nullptr;
		if (Obj->TryGetObjectField(TEXT("event"), Event))
		{
			Out.bBoardState = false;
			Out.Events.Add(ParseEvent(*Event));
			return true;
		}
		return false;
	}
	return false;
}

FString ZztProtocol::VersionWarning(int32 ServerVersion)
{
	if (ServerVersion == Zzt::ProtocolVersion)
	{
		return FString();
	}
	if (ServerVersion < Zzt::ProtocolVersion)
	{
		return FString::Printf(TEXT("this server is older than the game (protocol %d, the game needs %d); some things may not show"), ServerVersion, Zzt::ProtocolVersion);
	}
	return FString::Printf(TEXT("this server is newer than the game (protocol %d, the game knows %d); look for an update"), ServerVersion, Zzt::ProtocolVersion);
}

float ZztProtocol::ReconnectDelay(int32 Attempt)
{
	return FMath::Min(0.5f * FMath::Pow(2.f, static_cast<float>(FMath::Clamp(Attempt, 0, 16))), 8.f);
}

bool ZztProtocol::IsJoinRefusal(const FZztFrame& Frame, bool bJoined)
{
	return !bJoined && !Frame.bBoardState && Frame.Events.Num() == 1 && Frame.Events[0].Type == TEXT("scroll")
		&& Frame.Events[0].StatId == -1 && Frame.Events[0].PlayerStatId == -1;
}

FString ZztProtocol::JoinMessage(const FString& Name, const FString& Color, const FString& ResumeToken)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("join"));
	Obj->SetStringField(TEXT("name"), Name);
	if (!Color.IsEmpty())
	{
		Obj->SetStringField(TEXT("color"), Color);
	}
	if (!ResumeToken.IsEmpty())
	{
		Obj->SetStringField(TEXT("resumeToken"), ResumeToken);
	}
	Obj->SetBoolField(TEXT("semantic"), true);
	return Write(Obj);
}

FString ZztProtocol::InputMessage(int64 PlayerId, uint64 Seq, uint16 Keymask, uint8 Key)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("input"));
	Obj->SetNumberField(TEXT("playerId"), static_cast<double>(PlayerId));
	Obj->SetNumberField(TEXT("seq"), static_cast<double>(Seq));
	Obj->SetNumberField(TEXT("dx"), 0);
	Obj->SetNumberField(TEXT("dy"), 0);
	Obj->SetBoolField(TEXT("shift"), false);
	Obj->SetNumberField(TEXT("key"), Key);
	Obj->SetNumberField(TEXT("keymask"), Keymask);
	return Write(Obj);
}

FString ZztProtocol::ScrollReplyMessage(int64 PlayerId, int32 StatId, const FString& Label)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("scrollReply"));
	Obj->SetNumberField(TEXT("playerId"), static_cast<double>(PlayerId));
	Obj->SetNumberField(TEXT("statId"), StatId);
	Obj->SetStringField(TEXT("label"), Label);
	return Write(Obj);
}

FString ZztProtocol::QuitReplyMessage(int64 PlayerId, bool bQuit)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("quitReply"));
	Obj->SetNumberField(TEXT("playerId"), static_cast<double>(PlayerId));
	Obj->SetBoolField(TEXT("quit"), bQuit);
	return Write(Obj);
}

FString ZztProtocol::SaveFilenameMessage(int64 PlayerId, const FString& Name)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("saveFilename"));
	Obj->SetNumberField(TEXT("playerId"), static_cast<double>(PlayerId));
	Obj->SetStringField(TEXT("name"), Name);
	return Write(Obj);
}

FString ZztProtocol::DebugCommandMessage(int64 PlayerId, const FString& Text)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("debugCommand"));
	Obj->SetNumberField(TEXT("playerId"), static_cast<double>(PlayerId));
	Obj->SetStringField(TEXT("text"), Text);
	return Write(Obj);
}

FString ZztProtocol::HighScoreNameMessage(int64 PlayerId, const FString& Name)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("highScoreName"));
	Obj->SetNumberField(TEXT("playerId"), static_cast<double>(PlayerId));
	Obj->SetStringField(TEXT("name"), Name);
	return Write(Obj);
}

FString ZztProtocol::ChatMessage(const FString& Text)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("chat"));
	Obj->SetStringField(TEXT("text"), Text);
	return Write(Obj);
}

FString ZztProtocol::PrivateMessage(int64 ToPlayerId, const FString& Text)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("privateMessage"));
	Obj->SetNumberField(TEXT("playerId"), static_cast<double>(ToPlayerId));
	Obj->SetStringField(TEXT("text"), Text);
	return Write(Obj);
}

FString ZztProtocol::BlockMessage(int64 TargetPlayerId, bool bBlocked)
{
	const TSharedRef<FJsonObject> Obj = MakeShared<FJsonObject>();
	Obj->SetStringField(TEXT("type"), TEXT("block"));
	Obj->SetNumberField(TEXT("playerId"), static_cast<double>(TargetPlayerId));
	Obj->SetBoolField(TEXT("blocked"), bBlocked);
	return Write(Obj);
}
