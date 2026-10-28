// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDSquadTypes.generated.h"

class AWDPlayerState;

/** How a squad request went. */
UENUM(BlueprintType)
enum class EWDSquadResult : uint8
{
	Success,
	/** The player has no team yet. */
	NoTeam,
	/** No squad has that id any more. */
	NotFound,
	/** The squad belongs to another team. */
	WrongTeam,
	Full,
	/** The leader closed the squad to new members. */
	Locked,
	/** The player is in that squad already. */
	AlreadyMember,
	/** Only the squad leader may do that. */
	NotLeader,
	/** The player, or the one they named, is not in the squad. */
	NotMember,
	/** A bot cannot lead a squad with players in it. */
	BotCannotLead,
};

/** A squad of one team. Members[0] leads it; a squad never stays empty. Players come before bots. */
USTRUCT(BlueprintType)
struct FWDSquad
{
	GENERATED_BODY()

	/** Unique within the match; never reused. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	int32 Id = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	uint8 Team = 0;

	/** Which of the team's squad names it has, from 0. The lowest one free is taken when the squad is made. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	int32 Number = 0;

	/** The leader first, then players and then bots in the order they joined. Null on clients until a member's PlayerState arrives. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	TArray<TObjectPtr<AWDPlayerState>> Members;

	/** Closed to new members by the leader. */
	UPROPERTY(BlueprintReadOnly, Category = "Squad")
	bool bLocked = false;

	AWDPlayerState* GetLeader() const { return Members.Num() > 0 ? Members[0].Get() : nullptr; }
	bool HasMember(const AWDPlayerState* Player) const { return Player && Members.Contains(Player); }
};
