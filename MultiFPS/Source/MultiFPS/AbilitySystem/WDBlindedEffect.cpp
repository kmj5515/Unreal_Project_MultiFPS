// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/WDBlindedEffect.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "GameplayEffectComponents/TargetTagsGameplayEffectComponent.h"

const FName UWDGameplayEffect_Blinded::DurationDataName(TEXT("Duration"));

UWDGameplayEffect_Blinded::UWDGameplayEffect_Blinded()
{
	DurationPolicy = EGameplayEffectDurationType::HasDuration;

	FSetByCallerFloat SetByCaller;
	SetByCaller.DataName = DurationDataName;
	DurationMagnitude = FGameplayEffectModifierMagnitude(SetByCaller);

	UTargetTagsGameplayEffectComponent* TargetTags = CreateDefaultSubobject<UTargetTagsGameplayEffectComponent>(TEXT("TargetTags"));
	GEComponents.Add(TargetTags);
	FInheritedTagContainer GrantedTags;
	GrantedTags.Added.AddTag(WDGameplayTags::State_Blinded);
	TargetTags->SetAndApplyTargetTagChanges(GrantedTags);
}
