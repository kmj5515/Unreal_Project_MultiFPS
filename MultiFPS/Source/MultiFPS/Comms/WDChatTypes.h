// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDChatTypes.generated.h"

class AWDPlayerState;

/** 채팅 메시지를 받는 대상. */
UENUM()
enum class EWDChatChannel : uint8
{
	/** 적을 포함한 매치의 모두. */
	All,
	/** 보낸 사람의 팀. */
	Team,
};

/** 서버가 각 수신자에게 보내는 채팅 메시지. */
USTRUCT()
struct FWDChatMessage
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AWDPlayerState> Sender;

	/** Sender와 따로 둔다. 보낸 사람이 나간 뒤에도 메시지에 이름이 남는다. */
	UPROPERTY()
	FString SenderName;

	UPROPERTY()
	int32 SenderTeam = INDEX_NONE;

	UPROPERTY()
	EWDChatChannel Channel = EWDChatChannel::All;

	/** 플레이어가 입력한 글. 다듬고 UWDChatComponent::MaxLength로 잘랐다. 입력한 그대로 표시하며 번역하지 않는다. */
	UPROPERTY()
	FString Text;
};
