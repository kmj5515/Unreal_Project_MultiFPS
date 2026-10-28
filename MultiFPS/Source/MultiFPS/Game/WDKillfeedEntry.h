// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDKillfeedEntry.generated.h"

/** What a death came from. Who did it is the entry's killer; a suicide has none. */
UENUM()
enum class EWDDeathCause : uint8
{
	/** A weapon, named by WeaponName: guns, melee, and the grenades and rockets they launched. */
	Weapon,
	Unknown,
};

/** One line of the killfeed, sent by the game mode to every player. */
USTRUCT()
struct FWDKillfeedEntry
{
	GENERATED_BODY()

	/** Empty for a suicide or a death with no killer. */
	UPROPERTY()
	FString KillerName;

	UPROPERTY()
	FString VictimName;

	UPROPERTY()
	EWDDeathCause Cause = EWDDeathCause::Unknown;

	/** The weapon's display name when Cause is Weapon. */
	UPROPERTY()
	FText WeaponName;

	/** What the killfeed shows between the names. */
	MULTIFPS_API FText GetCauseText() const;

	UPROPERTY()
	int32 KillerTeam = INDEX_NONE;

	UPROPERTY()
	int32 VictimTeam = INDEX_NONE;

	/** The killing hit was a headshot. */
	UPROPERTY()
	bool bHeadshot = false;
};
