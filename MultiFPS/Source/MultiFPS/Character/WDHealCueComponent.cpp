// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDHealCueComponent.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/AudioComponent.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"
#include "MultiFPS.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

UWDHealCueComponent::UWDHealCueComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 합성음(SourceArt/Sounds/make_sounds.py)
	static ConstructorHelpers::FObjectFinder<USoundBase> HealLoop(TEXT("/Game/Audio/Abilities/S_Heal_Loop.S_Heal_Loop"));
	if (HealLoop.Succeeded())
	{
		LoopSound = HealLoop.Object;
	}
}

void UWDHealCueComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	Unbind();
	Super::EndPlay(EndPlayReason);
}

void UWDHealCueComponent::Bind(UAbilitySystemComponent& AbilitySystem)
{
	Unbind();
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	BoundSystem = &AbilitySystem;
	HealingHandle = AbilitySystem.RegisterGameplayTagEvent(WDGameplayTags::State_Healing, EGameplayTagEventType::NewOrRemoved)
		.AddUObject(this, &ThisClass::HandleHealingChanged);
	SetHealing(AbilitySystem.HasMatchingGameplayTag(WDGameplayTags::State_Healing));
}

void UWDHealCueComponent::Unbind()
{
	if (UAbilitySystemComponent* AbilitySystem = BoundSystem.Get())
	{
		AbilitySystem->RegisterGameplayTagEvent(WDGameplayTags::State_Healing, EGameplayTagEventType::NewOrRemoved).Remove(HealingHandle);
	}
	BoundSystem.Reset();
	HealingHandle.Reset();
	SetHealing(false);
}

void UWDHealCueComponent::HandleHealingChanged(const FGameplayTag Tag, int32 Count)
{
	UE_LOGF(LogMultiFPS, Verbose, "%ls healing cue %ls", *GetNameSafe(GetOwner()), Count > 0 ? TEXT("on") : TEXT("off"));
	SetHealing(Count > 0);
}

void UWDHealCueComponent::SetHealing(bool bHealing)
{
	if (!bHealing)
	{
		if (LoopAudio)
		{
			LoopAudio->Stop();
			LoopAudio = nullptr;
		}
		return;
	}
	const AActor* Owner = GetOwner();
	if (!LoopAudio && LoopSound && Owner)
	{
		LoopAudio = UGameplayStatics::SpawnSoundAttached(LoopSound, Owner->GetRootComponent());
	}
}
