// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "WDHealCueComponent.generated.h"

class UAbilitySystemComponent;
class UAudioComponent;
class USoundBase;

/**
 * 붙어 있는 캐릭터가 시간에 걸친 회복(State.Healing)을 받는 동안의 연출. 태그 이벤트로만 켜고 끈다(Tick 없음).
 * 어빌리티 시스템은 플레이어 상태에 있어 다음 병사로 이어지므로, 캐릭터가 살아 있는 동안만 묶는다(Bind · Unbind).
 * Mixed 복제에서도 부여 태그는 모든 머신에 오므로 다른 사람도 회복 중인 병사의 소리를 듣는다.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDHealCueComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDHealCueComponent();

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** 회복 중 반복해서 들리는 소리. 감쇠는 사운드 자체 값. */
	UPROPERTY(EditDefaultsOnly, Category = "Healing")
	TObjectPtr<USoundBase> LoopSound;

	/** AbilitySystem의 State.Healing을 따라간다. 이미 회복 중이면 바로 켠다. */
	void Bind(UAbilitySystemComponent& AbilitySystem);
	/** 따라가기를 멈추고 연출을 끈다. 죽거나 사라질 때. */
	void Unbind();

private:
	void HandleHealingChanged(const FGameplayTag Tag, int32 Count);
	void SetHealing(bool bHealing);

	TWeakObjectPtr<UAbilitySystemComponent> BoundSystem;
	FDelegateHandle HealingHandle;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LoopAudio;
};
