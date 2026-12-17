// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameplayTagContainer.h"
#include "WDHealCueComponent.generated.h"

class UAbilitySystemComponent;
class UAudioComponent;
class UMaterialInterface;
class UParticleSystem;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * 붙어 있는 캐릭터의 의무 연출: 시간에 걸친 회복(State.Healing)을 받는 동안의 소리와 빛, 되살아날 때의 전기 불꽃.
 * 회복은 태그 이벤트로만 켜고 끈다(Tick 없음).
 * 어빌리티 시스템은 플레이어 상태에 있어 다음 병사로 이어지므로, 캐릭터가 살아 있는 동안만 묶는다(Bind · Unbind).
 * Mixed 복제에서도 부여 태그는 모든 머신에 오므로 다른 사람도 회복 중인 병사를 보고 듣는다.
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

	/** 회복이 끝날 때 한 번(죽어서 끊길 때는 없음). */
	UPROPERTY(EditDefaultsOnly, Category = "Healing")
	TObjectPtr<USoundBase> EndSound;

	/** 되살아나는 순간(숨 들이켬 + 맑은 울림). */
	UPROPERTY(EditDefaultsOnly, Category = "Revive")
	TObjectPtr<USoundBase> ReviveSound;

	/**
	 * 회복 중 몸 둘레에서 떠오르는 알갱이. 재질이 정점을 움직이는 입자 메시(SM_HealMotes)로, 크기 1로 캡슐 가운데에 붙인다.
	 * 메시 · 재질은 SourceArt/Warden/build_medical_fx.py가 만들어 BP_Character에 넣는다. 생성자에서 찾지 않는다:
	 * 시작 때 불린 에셋은 루트가 되어 그 스크립트가 재질을 다시 만들 때 멈춘다.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Healing")
	TObjectPtr<UStaticMesh> MotesMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Healing")
	TObjectPtr<UMaterialInterface> MotesMaterial;

	/** 발밑 바닥 고리 메시. 가운데 피벗 100cm 평면(엔진 Plane), 캡슐 반지름에 맞춰 늘린다. */
	UPROPERTY(EditDefaultsOnly, Category = "Healing")
	TObjectPtr<UStaticMesh> RingMesh;

	UPROPERTY(EditDefaultsOnly, Category = "Healing")
	TObjectPtr<UMaterialInterface> RingMaterial;

	/** 바닥 고리 지름 = 캡슐 반지름 × 이 값. */
	UPROPERTY(EditDefaultsOnly, Category = "Healing", meta = (ClampMin = "0"))
	float RingRadiusScale = 3.2f;

	/** 되살아날 때 가슴에서 튀는 효과(제세동). */
	UPROPERTY(EditDefaultsOnly, Category = "Revive")
	TObjectPtr<UParticleSystem> ReviveEffect;

	/** 되살아난 뒤 치유 빛이 남는 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "Revive", meta = (ClampMin = "0", Units = "s"))
	float ReviveAuraTime = 1.5f;

	/** AbilitySystem의 State.Healing을 따라간다. 이미 회복 중이면 바로 켠다. */
	void Bind(UAbilitySystemComponent& AbilitySystem);
	/** 따라가기를 멈추고 연출을 끈다. 죽거나 사라질 때. */
	void Unbind();

	/** 되살아난 순간의 연출. 데디케이티드 서버에서는 아무것도 안 한다. */
	void PlayRevived();

	/** 시간에 걸친 회복을 받는 중(State.Healing). 데디케이티드 서버에서는 늘 false. */
	bool IsHealing() const { return bHealing; }
	/** IsHealing이 바뀌었다(본인 화면 가장자리 빛 등). */
	FSimpleMulticastDelegate OnHealingChanged;

private:
	void StopListening();
	void HandleHealingChanged(const FGameplayTag Tag, int32 Count);
	void SetHealing(bool bInHealing);
	void EndReviveAura();
	/** 회복 중이거나 되살아난 직후면 빛을 보인다. */
	void UpdateAura();

	TWeakObjectPtr<UAbilitySystemComponent> BoundSystem;
	FDelegateHandle HealingHandle;
	FTimerHandle ReviveAuraTimer;
	bool bHealing = false;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> LoopAudio;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> MotesComponent;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> RingComponent;
};
