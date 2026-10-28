// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WDStaminaEffects.generated.h"

/**
 * Infinite periodic effect that drains Stamina while the character sprints.
 * The server swaps it with UWDGameplayEffect_StaminaRegen when sprinting starts or stops.
 */
UCLASS()
class MULTIFPS_API UWDGameplayEffect_StaminaDrain : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWDGameplayEffect_StaminaDrain();
};

/**
 * Infinite periodic effect that refills Stamina while the character is not sprinting.
 */
UCLASS()
class MULTIFPS_API UWDGameplayEffect_StaminaRegen : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWDGameplayEffect_StaminaRegen();
};
