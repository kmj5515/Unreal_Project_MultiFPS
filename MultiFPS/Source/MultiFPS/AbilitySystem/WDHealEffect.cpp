// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/WDHealEffect.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

const FName UWDGameplayEffect_Heal::DurationDataName(TEXT("Duration"));
const FName UWDGameplayEffect_Heal::TickAmountDataName(TEXT("TickAmount"));

UWDGameplayEffect_Heal::UWDGameplayEffect_Heal()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;
	FSetByCallerFloat Duration;
	Duration.DataName = DurationDataName;
	DurationMagnitude = FGameplayEffectModifierMagnitude(Duration);

	Period = TickPeriod;
	bExecutePeriodicEffectOnApplication = false;

	FSetByCallerFloat TickAmount;
	TickAmount.DataName = TickAmountDataName;
	FGameplayModifierInfo Modifier;
	Modifier.Attribute = UWDAttributeSet::GetHealthAttribute();
	Modifier.ModifierOp = EGameplayModOp::Additive;
	Modifier.ModifierMagnitude = FGameplayEffectModifierMagnitude(TickAmount);
	Modifiers.Add(Modifier);

	UTargetTagsGameplayEffectComponent* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTags"));
	GEComponents.Add(TargetTags);
	FInheritedTagContainer GrantedTags;
	GrantedTags.Added.AddTag(WDGameplayTags::State_Healing);
	TargetTags->SetAndApplyTargetTagChanges(GrantedTags);
}
