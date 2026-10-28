// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Comms/WDChatTypes.h"
#include "WDChatComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnChatReceived, const FWDChatMessage& /*Message*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnChatInputOpenChanged, bool /*bOpen*/);

/**
 * On AWDPlayerController. The local player sends text chat through it (Send); the server checks the message, holds
 * back spam and passes it to everyone on its channel (ClientReceiveChat), whose controllers keep the latest
 * messages here for the HUD. Also tracks whether the local player is typing, so the HUD can make way for the chat box.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDChatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDChatComponent();

	/** Local: sends Text on Channel. Empty text sends nothing; too many messages in a row are held back with a notice. */
	void Send(EWDChatChannel Channel, const FString& Text);

	/** A message on a channel this player is on. */
	UFUNCTION(Client, Reliable)
	void ClientReceiveChat(const FWDChatMessage& Message);

	struct FReceivedMessage
	{
		FWDChatMessage Message;
		/** On this machine's clock. */
		double Time = 0.0;
	};

	/** The latest messages, oldest first, up to MaxHistory. */
	const TArray<FReceivedMessage>& GetHistory() const { return History; }

	/** Local: the chat box opened or closed. */
	void SetInputOpen(bool bOpen);
	bool IsInputOpen() const { return bInputOpen; }

	/** The channel the local player sent on last, which the chat box opens on. */
	EWDChatChannel GetLastChannel() const { return LastChannel; }

	/** Text this long is cut. */
	static constexpr int32 MaxLength = 150;

	FWDOnChatReceived OnChatReceived;
	FWDOnChatInputOpenChanged OnInputOpenChanged;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Chat", meta = (ClampMin = "1"))
	int32 MaxHistory = 30;

private:
	UFUNCTION(Server, Reliable)
	void ServerSend(EWDChatChannel Channel, const FString& Text);

	/** Text as it may be shown: no control characters, trimmed, at most MaxLength. */
	static FString Sanitize(const FString& Text);
	/** Under the spam limit at Now; records the message when it is. */
	static bool ConsumeAllowance(TArray<double, TInlineAllocator<8>>& RecentTimes, double Now);

	TArray<FReceivedMessage> History;
	bool bInputOpen = false;
	EWDChatChannel LastChannel = EWDChatChannel::Team;

	/** Kept apart, as on a listen server the local player's messages pass both checks on this one component. */
	TArray<double, TInlineAllocator<8>> LocalSendTimes;
	TArray<double, TInlineAllocator<8>> ServerSendTimes;
};
