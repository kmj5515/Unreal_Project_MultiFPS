// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDKillfeedEntry.generated.h"

/** 죽음의 원인. 누가 했는지는 항목의 killer이며, 자살이면 없다. */
UENUM()
enum class EWDDeathCause : uint8
{
	/** WeaponName의 무기: 총, 근접, 그리고 그것이 발사한 수류탄·로켓. */
	Weapon,
	Unknown,
};

/** 킬피드 한 줄. 게임 모드가 모든 플레이어에게 보낸다. */
USTRUCT()
struct FWDKillfeedEntry
{
	GENERATED_BODY()

	/** 자살이거나 죽인 사람이 없으면 비어 있다. */
	UPROPERTY()
	FString KillerName;

	UPROPERTY()
	FString VictimName;

	UPROPERTY()
	EWDDeathCause Cause = EWDDeathCause::Unknown;

	/** Cause가 Weapon일 때 무기 표시 이름. */
	UPROPERTY()
	FText WeaponName;

	/** 킬피드에서 이름 사이에 표시하는 글. */
	MULTIFPS_API FText GetCauseText() const;

	UPROPERTY()
	int32 KillerTeam = INDEX_NONE;

	UPROPERTY()
	int32 VictimTeam = INDEX_NONE;

	/** 죽인 사람 말고 충분히 피해를 준 적(AWDGameMode::AssistMinDamage). 모두 희생자의 적이라 한 팀이다. */
	UPROPERTY()
	TArray<FString> AssistNames;

	UPROPERTY()
	int32 AssistTeam = INDEX_NONE;

	/** 치명타가 헤드샷이었다. */
	UPROPERTY()
	bool bHeadshot = false;
};
