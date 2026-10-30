// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Comms/WDChatTypes.h"
#include "WDChatComponent.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnChatReceived, const FWDChatMessage& /*Message*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnChatInputOpenChanged, bool /*bOpen*/);

/**
 * AWDPlayerController에 붙는다. 로컬 플레이어가 이걸로 텍스트 채팅을 보낸다(Send). 서버가 메시지를 검사하고
 * 도배를 막은 뒤 해당 채널의 모두에게 전달한다(ClientReceiveChat). 받은 컨트롤러는 HUD용으로 최근 메시지를
 * 여기에 보관한다. 로컬 플레이어가 입력 중인지도 추적하여 HUD가 채팅창에 자리를 내주게 한다.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDChatComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDChatComponent();

	/** 로컬: Channel로 Text를 보낸다. 빈 글은 보내지 않고, 연달아 너무 많이 보내면 알림과 함께 막힌다. */
	void Send(EWDChatChannel Channel, const FString& Text);

	/** 이 플레이어가 속한 채널의 메시지. */
	UFUNCTION(Client, Reliable)
	void ClientReceiveChat(const FWDChatMessage& Message);

	struct FReceivedMessage
	{
		FWDChatMessage Message;
		/** 이 머신의 시계 기준. */
		double Time = 0.0;
	};

	/** 최근 메시지. 오래된 것부터, 최대 MaxHistory개. */
	const TArray<FReceivedMessage>& GetHistory() const { return History; }

	/** 로컬: 채팅창이 열리거나 닫혔다. */
	void SetInputOpen(bool bOpen);
	bool IsInputOpen() const { return bInputOpen; }

	/** 로컬 플레이어가 마지막으로 보낸 채널. 채팅창이 이 채널로 열린다. */
	EWDChatChannel GetLastChannel() const { return LastChannel; }

	/** 이 길이를 넘는 글은 잘린다. */
	static constexpr int32 MaxLength = 150;

	FWDOnChatReceived OnChatReceived;
	FWDOnChatInputOpenChanged OnInputOpenChanged;

protected:
	UPROPERTY(EditDefaultsOnly, Category = "Chat", meta = (ClampMin = "1"))
	int32 MaxHistory = 30;

private:
	UFUNCTION(Server, Reliable)
	void ServerSend(EWDChatChannel Channel, const FString& Text);

	/** 표시할 수 있게 만든 글. 제어 문자를 없애고 다듬어 최대 MaxLength로 자른다. */
	static FString Sanitize(const FString& Text);
	/** Now 시점에 도배 제한 안이면 true. 그러면 메시지를 기록한다. */
	static bool ConsumeAllowance(TArray<double, TInlineAllocator<8>>& RecentTimes, double Now);

	TArray<FReceivedMessage> History;
	bool bInputOpen = false;
	EWDChatChannel LastChannel = EWDChatChannel::Team;

	/** 리슨 서버에서는 로컬 플레이어의 메시지가 이 컴포넌트 하나에서 두 검사를 모두 거치므로 따로 둔다. */
	TArray<double, TInlineAllocator<8>> LocalSendTimes;
	TArray<double, TInlineAllocator<8>> ServerSendTimes;
};
