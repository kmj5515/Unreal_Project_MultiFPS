// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WDHealEffect.generated.h"

/**
 * 시간에 걸친 회복. 호출자가 DurationDataName(초)과 TickAmountDataName(한 번에 오르는 체력)을 정하고,
 * TickPeriod마다 체력 기본값에 더한다(최대 체력에서 잘림). 그동안 State.Healing을 갖고, 죽으면 지운다.
 * 정해진 횟수만 들어가게 하려면 지속 시간을 MakeDuration으로 만든다.
 */
UCLASS()
class MULTIFPS_API UWDGameplayEffect_Heal : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWDGameplayEffect_Heal();

	static const FName DurationDataName;
	static const FName TickAmountDataName;
	static constexpr float TickPeriod = 0.25f;

	/** HealTime(초) 동안 TickPeriod마다 한 번씩, 마지막 틱이 끝과 겹쳐 빠지거나 한 번 더 들어가지 않도록 반 틱 늘린 지속 시간. */
	static float MakeDuration(float HealTime) { return FMath::Max(1, FMath::RoundToInt(HealTime / TickPeriod)) * TickPeriod + TickPeriod * 0.5f; }
	static int32 GetTickCount(float HealTime) { return FMath::Max(1, FMath::RoundToInt(HealTime / TickPeriod)); }
};
