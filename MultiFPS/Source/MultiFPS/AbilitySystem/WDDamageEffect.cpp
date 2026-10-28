// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystem/WDAttributeSet.h"

const FName UWDGameplayEffect_Damage::DamageDataName(TEXT("Damage"));

UWDGameplayEffect_Damage::UWDGameplayEffect_Damage()
{
	DurationPolicy = EGameplayEffectDurationType::Instant;

	FSetByCallerFloat SetByCaller;
	SetByCaller.DataName = DamageDataName;

	FGameplayModifierInfo Modifier;
	Modifier.Attribute = UWDAttributeSet::GetIncomingDamageAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(SetByCaller);
	Modifiers.Add(Modifier);
}
