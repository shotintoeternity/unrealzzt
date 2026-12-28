#include "ZztConnection.h"

#include "GenericPlatform/GenericPlatformHttp.h"

#include "IWebSocket.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Containers/Ticker.h"
#include "Modules/ModuleManager.h"
#include "WebSocketsModule.h"
#include "ZztEditor.h"

FString UZztConnection::ServerUrl() const
{
	FString Url = DefaultServerUrl;
	FString FromCommandLine;
	if (FParse::Value(FCommandLine::Get(), TEXT("ZztServer="), FromCommandLine) && !FromCommandLine.IsEmpty())
	{
		Url = FromCommandLine;
	}
	if (!Url.StartsWith(TEXT("ws://")) && !Url.StartsWith(TEXT("wss://")))
	{
		// An unquoted URL in an ini file is cut at its "//", leaving "ws:".
		Url = TEXT("ws://127.0.0.1:8080/ws?world=TOWN");
	}
	return Url;
}

FString UZztConnection::HttpBase() const
{
	const FString Url = ServerUrl();
	const bool bSecure = Url.StartsWith(TEXT("wss://"));
	FString Rest = Url.Mid(bSecure ? 6 : 5);
	int32 Slash;
	if (Rest.FindChar(TEXT('/'), Slash))
	{
		Rest.LeftInline(Slash);
	}
	int32 Query;
	if (Rest.FindChar(TEXT('?'), Query))
	{
		Rest.LeftInline(Query);
	}
	return (bSecure ? TEXT("https://") : TEXT("http://")) + Rest;
}

FString UZztConnection::UrlWorld() const
{
	const FString Url = ServerUrl();
	const int32 At = Url.Find(TEXT("world="));
	if (At == INDEX_NONE)
	{
		return TEXT("TOWN");
	}
	FString World = Url.Mid(At + 6);
	int32 Amp;
	if (World.FindChar(TEXT('&'), Amp))
	{
		World.LeftInline(Amp);
	}
	return World.IsEmpty() ? TEXT("TOWN") : World;
}

void UZztConnection::Connect(const FString& PlayerName, const FString& World)
{
	if (DispatchDepth > 0)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, PlayerName, World](float)
		{
			Connect(PlayerName, World);
			return false;
		}));
		return;
	}
	Close();
	FString Url = ServerUrl();
	if (!World.IsEmpty())
	{
		// Each world is its own room on the server, reached by ?world=.
		const FString Encoded = FGenericPlatformHttp::UrlEncode(World);
		const int32 At = Url.Find(TEXT("world="));
		if (At == INDEX_NONE)
		{
			Url += (Url.Contains(TEXT("?")) ? TEXT("&world=") : TEXT("?world=")) + Encoded;
		}
		else
		{
			int32 End = Url.Find(TEXT("&"), ESearchCase::CaseSensitive, ESearchDir::FromStart, At);
			if (End == INDEX_NONE)
			{
				End = Url.Len();
			}
			Url = Url.Left(At + 6) + Encoded + Url.Mid(End);
		}
	}
	PendingWorld = World;
	bEditorSocket = false;
	bVersionChecked = false;
	bJoined = false;

	FWebSocketsModule& Module = FModuleManager::LoadModuleChecked<FWebSocketsModule>(TEXT("WebSockets"));
	Socket = Module.CreateWebSocket(Url, TEXT(""));
	PendingName = PlayerName;

	TWeakObjectPtr<UZztConnection> WeakThis(this);
	Socket->OnConnected().AddLambda([WeakThis]()
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			TGuardValue<int32> Dispatching(Self->DispatchDepth, Self->DispatchDepth + 1);
			Self->ReconnectAttempt = 0;
			// The held keys are the new socket's to hear about.
			Self->LastKeymask = 0;
			Self->Socket->Send(ZztProtocol::JoinMessage(Self->PendingName, Self->PlayerColor, Self->ResumeTokens.FindRef(Self->PendingWorld)));
			Self->OnStatus.Broadcast(TEXT("connected"));
		}
	});
	Socket->OnConnectionError().AddLambda([WeakThis](const FString& Error)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			TGuardValue<int32> Dispatching(Self->DispatchDepth, Self->DispatchDepth + 1);
			Self->OnStatus.Broadcast(FString::Printf(TEXT("connection error: %s"), *Error));
			Self->Lost(TEXT("Connection error"));
		}
	});
	Socket->OnClosed().AddLambda([WeakThis](int32 Code, const FString& Reason, bool bWasClean)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			TGuardValue<int32> Dispatching(Self->DispatchDepth, Self->DispatchDepth + 1);
			Self->OnStatus.Broadcast(FString::Printf(TEXT("closed %d: %s"), Code, *Reason));
			Self->Lost(TEXT("Disconnected"));
		}
	});
	Socket->OnMessage().AddLambda([WeakThis](const FString& Message)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			TGuardValue<int32> Dispatching(Self->DispatchDepth, Self->DispatchDepth + 1);
			Self->HandleMessage(Message);
		}
	});

	OnStatus.Broadcast(FString::Printf(TEXT("connecting to %s"), *Url));
	Socket->Connect();
}

void UZztConnection::ConnectEditor(const FString& World, const FString& Token)
{
	if (DispatchDepth > 0)
	{
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, World, Token](float)
		{
			ConnectEditor(World, Token);
			return false;
		}));
		return;
	}
	Close();
	bEditorSocket = true;
	PendingWorld = World;
	PendingToken = Token;
	FWebSocketsModule& Module = FModuleManager::LoadModuleChecked<FWebSocketsModule>(TEXT("WebSockets"));
	Socket = Module.CreateWebSocket(ServerUrl(), TEXT(""));

	TWeakObjectPtr<UZztConnection> WeakThis(this);
	Socket->OnConnected().AddLambda([WeakThis]()
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			TGuardValue<int32> Dispatching(Self->DispatchDepth, Self->DispatchDepth + 1);
			Self->Socket->Send(ZztEditor::EnterMessage(Self->PendingWorld, Self->PendingToken));
			Self->OnStatus.Broadcast(TEXT("editor connected"));
		}
	});
	Socket->OnConnectionError().AddLambda([WeakThis](const FString& Error)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			TGuardValue<int32> Dispatching(Self->DispatchDepth, Self->DispatchDepth + 1);
			Self->OnStatus.Broadcast(FString::Printf(TEXT("editor connection error: %s"), *Error));
			Self->OnEditorClosed.Broadcast();
		}
	});
	Socket->OnClosed().AddLambda([WeakThis](int32 Code, const FString& Reason, bool bWasClean)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			TGuardValue<int32> Dispatching(Self->DispatchDepth, Self->DispatchDepth + 1);
			Self->OnStatus.Broadcast(FString::Printf(TEXT("editor closed %d: %s"), Code, *Reason));
			Self->OnEditorClosed.Broadcast();
		}
	});
	Socket->OnMessage().AddLambda([WeakThis](const FString& Message)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			TGuardValue<int32> Dispatching(Self->DispatchDepth, Self->DispatchDepth + 1);
			Self->OnEditorMessage.Broadcast(Message);
		}
	});
	Socket->Connect();
}

void UZztConnection::HandleMessage(const FString& Message)
{
	FZztFrame Frame;
	FString Type;
	if (!ZztProtocol::ParseFrame(Message, Frame, Type))
	{
		return;
	}
	if (ZztProtocol::IsJoinRefusal(Frame, bJoined))
	{
		// Asking again would be refused again, about twice a second.
		const FZztProtocolEvent Refusal = Frame.Events[0];
		Reset();
		OnRefused.Broadcast(Refusal.Title, Refusal.Lines);
		return;
	}
	if (Frame.bSnapshot)
	{
		bJoined = true;
		Notice.Reset();
		if (!Frame.WorldName.IsEmpty())
		{
			PendingWorld = Frame.WorldName;
		}
		if (!Frame.ResumeToken.IsEmpty())
		{
			ResumeTokens.Add(PendingWorld, Frame.ResumeToken);
		}
	}
	// Said once a connection, on the snapshot a join is answered with.
	if (Frame.bSnapshot && !bVersionChecked)
	{
		bVersionChecked = true;
		const FString Warning = ZztProtocol::VersionWarning(Frame.Protocol);
		if (!Warning.IsEmpty())
		{
			OnStatus.Broadcast(Warning);
		}
	}
	if (Frame.bHasYou)
	{
		PlayerId = Frame.You.Id;
		MyStatId = Frame.You.StatId;
		MyX = Frame.You.X;
		MyY = Frame.You.Y;
	}
	for (const FZztPlayer& Player : Frame.Players)
	{
		if (Player.Id == PlayerId)
		{
			MyStatId = Player.StatId;
			MyX = Player.X;
			MyY = Player.Y;
		}
	}
	OnFrame.Broadcast(Frame);
}

void UZztConnection::SendKeymask(uint16 Keymask, bool bResend)
{
	if (!IsConnected() || PlayerId == 0)
	{
		return;
	}
	// main.ts sendInput: nothing to say when nothing is held and nothing was.
	if (Keymask == LastKeymask && (!bResend || Keymask == 0))
	{
		return;
	}
	LastKeymask = Keymask;
	Socket->Send(ZztProtocol::InputMessage(PlayerId, ++Seq, Keymask));
}

void UZztConnection::SendCommandKey(uint8 Key)
{
	if (!IsConnected() || PlayerId == 0)
	{
		return;
	}
	// The keymask after this one must be sent even if it repeats the old one.
	LastKeymask = 0xFFFF;
	Socket->Send(ZztProtocol::InputMessage(PlayerId, ++Seq, 0, Key));
}

void UZztConnection::SendScrollReply(int32 StatId, const FString& Label)
{
	if (!IsConnected() || PlayerId == 0 || StatId < 0)
	{
		return;
	}
	Socket->Send(ZztProtocol::ScrollReplyMessage(PlayerId, StatId, Label));
}

void UZztConnection::SendQuitReply(bool bQuit)
{
	if (IsConnected() && PlayerId != 0)
	{
		Socket->Send(ZztProtocol::QuitReplyMessage(PlayerId, bQuit));
	}
}

void UZztConnection::SendChat(const FString& Text)
{
	if (IsConnected())
	{
		Socket->Send(ZztProtocol::ChatMessage(Text));
	}
}

void UZztConnection::SendRaw(const FString& Json)
{
	if (IsConnected())
	{
		Socket->Send(Json);
	}
}

void UZztConnection::SendSaveFilename(const FString& Name)
{
	if (IsConnected() && PlayerId != 0)
	{
		Socket->Send(ZztProtocol::SaveFilenameMessage(PlayerId, Name));
	}
}

void UZztConnection::SendDebugCommand(const FString& Text)
{
	if (IsConnected() && PlayerId != 0)
	{
		Socket->Send(ZztProtocol::DebugCommandMessage(PlayerId, Text));
	}
}

bool UZztConnection::SendHighScoreName(const FString& Name)
{
	if (!IsConnected() || PlayerId == 0)
	{
		return false;
	}
	Socket->Send(ZztProtocol::HighScoreNameMessage(PlayerId, Name));
	return true;
}

void UZztConnection::Rejoin()
{
	const FString Name = PendingName;
	const FString World = PendingWorld;
	Reset();
	Connect(Name, World);
}

void UZztConnection::Lost(const FString& Reason)
{
	// The socket's other callback, and any late message, are no longer wanted.
	Close();
	Notice = Reason;
	const int32 Generation = SocketGeneration;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this, Generation](float)
	{
		if (Generation == SocketGeneration)
		{
			const FString Name = PendingName;
			const FString World = PendingWorld;
			Connect(Name, World);
		}
		return false;
	}), ZztProtocol::ReconnectDelay(ReconnectAttempt++));
}

void UZztConnection::ForgetRun()
{
	ResumeTokens.Remove(PendingWorld);
}

void UZztConnection::Reset()
{
	Close();
	Notice.Reset();
	ReconnectAttempt = 0;
	bEditorSocket = false;
	PlayerId = 0;
	MyStatId = -1;
	MyX = 0;
	MyY = 0;
	LastKeymask = 0;
}

bool UZztConnection::IsConnected() const
{
	return Socket.IsValid() && Socket->IsConnected();
}

void UZztConnection::Close()
{
	++SocketGeneration;
	if (Socket.IsValid())
	{
		Socket->OnConnected().Clear();
		Socket->OnConnectionError().Clear();
		Socket->OnClosed().Clear();
		Socket->OnMessage().Clear();
		Retired.Add(Socket);
		Socket.Reset();
		RetireLater();
	}
}

void UZztConnection::RetireLater()
{
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateWeakLambda(this, [this](float)
	{
		for (const TSharedPtr<IWebSocket>& Old : Retired)
		{
			if (Old.IsValid() && Old->IsConnected())
			{
				Old->Close();
			}
		}
		Retired.Reset();
		return false;
	}));
}

void UZztConnection::BeginDestroy()
{
	// Going away: no later tick will close them, so close them now.
	Close();
	for (const TSharedPtr<IWebSocket>& Old : Retired)
	{
		if (Old.IsValid() && Old->IsConnected())
		{
			Old->Close();
		}
	}
	Retired.Reset();
	Super::BeginDestroy();
}
