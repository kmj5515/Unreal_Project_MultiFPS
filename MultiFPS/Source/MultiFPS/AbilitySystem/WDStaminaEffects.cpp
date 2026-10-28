// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/WDStaminaEffects.h"
#include "AbilitySystem/WDAttributeSet.h"

namespace WDStamina
{
	constexpr float TickInterval = 0.1f;
	constexpr float DrainPerSecond = 10.f;	// full bar lasts 10 s of sprinting
	constexpr float RegenPerSecond = 20.f;	// empty bar refills in 5 s

	void MakePeriodicStaminaEffect(UGameplayEffect& Effect, float AmountPerSecond, bool bExecuteOnApplication)
	{
		Effect.DurationPolicy = EGameplayEffectDurationType::Infinite;
		Effect.Period = TickInterval;
		Effect.bExecutePeriodicEffectOnApplication = bExecuteOnApplication;

		FGameplayModifierInfo Modifier;
		Modifier.Attribute = UWDAttributeSet::GetStaminaAttribute();
		Modifier.ModifierOp = EGameplayModOp::Additive;
		Modifier.ModifierMagnitude = FScalableFloat(AmountPerSecond * TickInterval);
		Effect.Modifiers.Add(Modifier);
	}
}

UWDGameplayEffect_StaminaDrain::UWDGameplayEffect_StaminaDrain()
{
	WDStamina::MakePeriodicStaminaEffect(*this, -WDStamina::DrainPerSecond, true);
}

UWDGameplayEffect_StaminaRegen::UWDGameplayEffect_StaminaRegen()
{
	// First refill comes one period after sprinting stops
	WDStamina::MakePeriodicStaminaEffect(*this, WDStamina::RegenPerSecond, false);
}
