// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WDDamageEffect.generated.h"

/**
 * Instant health change. The caller sets the SetByCaller value under DamageDataName to minus the damage.
 */
UCLASS()
class MULTIFPS_API UWDGameplayEffect_Damage : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWDGameplayEffect_Damage();

	static const FName DamageDataName;
};
