// Copyright Epic Games, Inc. All Rights Reserved.

#include "Comms/WDChatComponent.h"
#include "Audio/WDAudioSettings.h"
#include "Engine/World.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "MultiFPS.h"

#define LOCTEXT_NAMESPACE "WDChat"

namespace WDChat
{
	// 플레이어당 SpamWindow초 동안 최대 SpamCount개의 메시지
	constexpr int32 SpamCount = 4;
	constexpr double SpamWindow = 5.0;

	const TCHAR* GetChannelName(EWDChatChannel Channel)
	{
		switch (Channel)
		{
		case EWDChatChannel::Team:
			return TEXT("Team");
		default:
			return TEXT("All");
		}
	}
}

UWDChatComponent::UWDChatComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWDChatComponent::Send(EWDChatChannel Channel, const FString& Text)
{
	const FString Clean = Sanitize(Text);
	if (Clean.IsEmpty())
	{
		return;
	}
	LastChannel = Channel;
	if (!ConsumeAllowance(LocalSendTimes, GetWorld()->GetTimeSeconds()))
	{
		if (AWDPlayerController* Controller = GetOwner<AWDPlayerController>())
		{
			Controller->ShowNotice(LOCTEXT("TooFast", "You are sending messages too fast."));
		}
		return;
	}
	ServerSend(Channel, Clean);
}

void UWDChatComponent::ServerSend_Implementation(EWDChatChannel Channel, const FString& Text)
{
	const AController* Controller = GetOwner<AController>();
	AWDPlayerState* Sender = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	const FString Clean = Sanitize(Text);
	if (!Sender || Clean.IsEmpty() || !ConsumeAllowance(ServerSendTimes, GetWorld()->GetTimeSeconds()))
	{
		return;
	}

	// 팀이 없는 사람의 팀 메시지는 다른 누구에게도 가지 않는다
	FWDChatMessage Message;
	Message.Sender = Sender;
	Message.SenderName = Sender->GetPlayerName();
	Message.SenderTeam = Sender->GetTeamIndex();
	Message.Channel = Channel;
	Message.Text = Clean;
	UE_LOGF(LogMultiFPS, Log, "Chat [%ls] %ls: %ls", WDChat::GetChannelName(Channel), *Message.SenderName, *Clean);

	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWDPlayerController* Listener = Cast<AWDPlayerController>(It->Get());
		const AWDPlayerState* ListenerState = Listener ? Listener->GetPlayerState<AWDPlayerState>() : nullptr;
		if (!ListenerState || !Listener->GetChatComponent())
		{
			continue;
		}
		const bool bReaches = Channel == EWDChatChannel::All
			|| (Channel == EWDChatChannel::Team && Message.SenderTeam != INDEX_NONE && ListenerState->GetTeamIndex() == Message.SenderTeam)
			|| ListenerState == Sender;
		if (bReaches)
		{
			Listener->GetChatComponent()->ClientReceiveChat(Message);
		}
	}
}

void UWDChatComponent::ClientReceiveChat_Implementation(const FWDChatMessage& Message)
{
	History.Add({ Message, GetWorld()->GetTimeSeconds() });
	if (History.Num() > MaxHistory)
	{
		History.RemoveAt(0, History.Num() - MaxHistory);
	}
	// 내가 보낸 글은 소리 없이
	const APlayerController* OwnerController = GetOwner<APlayerController>();
	if (!OwnerController || Message.Sender.Get() != OwnerController->GetPlayerState<AWDPlayerState>())
	{
		UWDAudioSettings::PlayInterfaceSound(this, GetDefault<UWDAudioSettings>()->ChatSound);
	}
	OnChatReceived.Broadcast(Message);
}

void UWDChatComponent::SetInputOpen(bool bOpen)
{
	if (bInputOpen != bOpen)
	{
		bInputOpen = bOpen;
		OnInputOpenChanged.Broadcast(bOpen);
	}
}

FString UWDChatComponent::Sanitize(const FString& Text)
{
	FString Clean = Text.Left(MaxLength);
	for (TCHAR& Character : Clean)
	{
		if (FChar::IsLinebreak(Character) || Character < TEXT(' '))
		{
			Character = TEXT(' ');
		}
	}
	Clean.TrimStartAndEndInline();
	return Clean;
}

bool UWDChatComponent::ConsumeAllowance(TArray<double, TInlineAllocator<8>>& RecentTimes, double Now)
{
	RecentTimes.RemoveAll([Now](double Time) { return Now - Time >= WDChat::SpamWindow; });
	if (RecentTimes.Num() >= WDChat::SpamCount)
	{
		return false;
	}
	RecentTimes.Add(Now);
	return true;
}

#undef LOCTEXT_NAMESPACE
