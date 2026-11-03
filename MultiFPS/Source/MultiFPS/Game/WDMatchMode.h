// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDMatchMode.generated.h"

/**
 * 메인 메뉴에서 고르는 게임 모드. 로비와 매치 URL 옵션 Mode로 넘어가고, 로비 세션 설정에도 실려 매칭이 같은
 * 모드의 로비만 찾는다.
 * - Normal: 사람끼리 두 팀으로 나뉜다. 빈자리는 방장이 로비에서 넣은 봇만큼만 채운다.
 * - Bots: 플레이어는 모두 한 팀이고 상대 팀과 남는 자리는 봇이 자동으로 채운다.
 */
UENUM()
enum class EWDMatchMode : uint8
{
	Normal,
	Bots,
};

namespace WDMatchMode
{
	/** URL 옵션 이름. 값은 ToOptionValue. */
	inline const TCHAR* Option = TEXT("Mode");
	/** Normal 매치에서 각 팀 봇 수의 URL 옵션 접두사. 예: Bots0=2. */
	inline const TCHAR* TeamBotsOption = TEXT("Bots");

	inline const TCHAR* ToOptionValue(EWDMatchMode Mode)
	{
		return Mode == EWDMatchMode::Normal ? TEXT("Normal") : TEXT("Bots");
	}

	/** 모르는 값이나 빈 값이면 Bots. 예전 로비 URL에는 Mode가 없었다. */
	inline EWDMatchMode Parse(const FString& Value)
	{
		return Value == TEXT("Normal") ? EWDMatchMode::Normal : EWDMatchMode::Bots;
	}

	MULTIFPS_API FText GetDisplayName(EWDMatchMode Mode);
	MULTIFPS_API FText GetDescription(EWDMatchMode Mode);
}
