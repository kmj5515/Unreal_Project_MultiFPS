// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDChatTypes.generated.h"

class AWDPlayerState;

/** Who a chat message goes to. */
UENUM()
enum class EWDChatChannel : uint8
{
	/** Everyone in the match, enemies too. */
	All,
	/** The sender's team. */
	Team,
	/** The sender's squad; the team when they are in none. */
	Squad,
};

/** A chat message as the server sends it to each recipient. */
USTRUCT()
struct FWDChatMessage
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AWDPlayerState> Sender;

	/** Kept apart from Sender, so the message still names them after they leave. */
	UPROPERTY()
	FString SenderName;

	UPROPERTY()
	int32 SenderTeam = INDEX_NONE;

	UPROPERTY()
	EWDChatChannel Channel = EWDChatChannel::All;

	/** What the player typed, trimmed and cut to UWDChatComponent::MaxLength. Shown as typed, never translated. */
	UPROPERTY()
	FString Text;
};
