// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WDDamageEffect.generated.h"

/**
 * 즉시 피해: 방어구가 먼저, 그다음 체력이 받는다(UWDAttributeSet::IncomingDamage). 호출자가
 * DamageDataName의 SetByCaller 값을 피해량으로 정한다.
 */
UCLASS()
class MULTIFPS_API UWDGameplayEffect_Damage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWDGameplayEffect_Damage();

	static const FName DamageDataName;
};
