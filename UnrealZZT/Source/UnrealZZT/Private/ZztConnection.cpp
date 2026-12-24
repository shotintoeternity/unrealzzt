#include "ZztConnection.h"

#include "IWebSocket.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"
#include "WebSocketsModule.h"

void UZztConnection::Connect(const FString& PlayerName)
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
		OnStatus.Broadcast(FString::Printf(TEXT("server address '%s' is not a ws:// URL; using the default"), *Url));
		Url = TEXT("ws://127.0.0.1:8080/ws?world=TOWN");
	}

	FWebSocketsModule& Module = FModuleManager::LoadModuleChecked<FWebSocketsModule>(TEXT("WebSockets"));
	Socket = Module.CreateWebSocket(Url, TEXT(""));
	PendingName = PlayerName;

	TWeakObjectPtr<UZztConnection> WeakThis(this);
	Socket->OnConnected().AddLambda([WeakThis]()
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			Self->Socket->Send(ZztProtocol::JoinMessage(Self->PendingName));
			Self->OnStatus.Broadcast(TEXT("connected"));
		}
	});
	Socket->OnConnectionError().AddLambda([WeakThis](const FString& Error)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			Self->OnStatus.Broadcast(FString::Printf(TEXT("connection error: %s"), *Error));
		}
	});
	Socket->OnClosed().AddLambda([WeakThis](int32 Code, const FString& Reason, bool bWasClean)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			Self->OnStatus.Broadcast(FString::Printf(TEXT("closed %d: %s"), Code, *Reason));
		}
	});
	Socket->OnMessage().AddLambda([WeakThis](const FString& Message)
	{
		if (UZztConnection* Self = WeakThis.Get())
		{
			Self->HandleMessage(Message);
		}
	});

	OnStatus.Broadcast(FString::Printf(TEXT("connecting to %s"), *Url));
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

void UZztConnection::Rejoin()
{
	const FString Name = PendingName;
	Close();
	PlayerId = 0;
	MyStatId = -1;
	MyX = 0;
	MyY = 0;
	LastKeymask = 0;
	Connect(Name);
}

bool UZztConnection::IsConnected() const
{
	return Socket.IsValid() && Socket->IsConnected();
}

void UZztConnection::Close()
{
	if (Socket.IsValid())
	{
		Socket->OnConnected().Clear();
		Socket->OnConnectionError().Clear();
		Socket->OnClosed().Clear();
		Socket->OnMessage().Clear();
		if (Socket->IsConnected())
		{
			Socket->Close();
		}
		Socket.Reset();
	}
}

void UZztConnection::BeginDestroy()
{
	Close();
	Super::BeginDestroy();
}
