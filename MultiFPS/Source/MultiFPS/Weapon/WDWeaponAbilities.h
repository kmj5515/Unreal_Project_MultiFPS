// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "Weapon/WDShotEffects.h"
#include "WDWeaponAbilities.generated.h"

class AWDCharacter;
class AWDDeviceWeapon;
class AWDWeapon;
class AWDProjectileWeapon;

/** avatar가 든 무기에 작용하는 어빌리티의 기반. */
UCLASS(Abstract)
class MULTIFPS_API UWDWeaponAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UWDWeaponAbility();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;

protected:
	static AWDCharacter* GetCharacter(const FGameplayAbilityActorInfo* ActorInfo);
	static AWDWeapon* GetWeapon(const FGameplayAbilityActorInfo* ActorInfo);

	AWDWeapon* GetWeapon() const { return GetWeapon(CurrentActorInfo); }
};

/**
 * 든 무기로 한 발을 쏜다. 방아쇠를 누르고 있으면 매 프레임 다시 활성화되고, 무기의 발사 간격이 사격 속도를 정한다.
 *
 * 탄은 히트스캔이다. 소유 클라이언트가 발사 즉시 탄마다 추적(선, 근접은 짧은 스윕 구)하며 벽을 PenetrationDepth까지 통과하고,
 * 명중을 타깃 데이터로 보낸다. 서버는 탄당 하나를 받아 사거리와 랙 보상을 확인하고,
 * 벽 두께는 직접 재서 남는 피해를 정한다. UWDShotEffects가 사격을 보여 준다. 피해는 UWDGameplayEffect_Damage.
 */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_FireWeapon : public UWDWeaponAbility
{
	GENERATED_BODY()

public:
	UWDGameplayAbility_FireWeapon();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

	/** 사수와 같은 팀 플레이어에게도 피해를 준다. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	bool bFriendlyFire = false;

protected:
	/** Alt면 무기의 AltAttack 스탯(피해 · 사거리 배율, 회복 시간)과 우클릭 동작을 쓴다. */
	EWDAttack Attack = EWDAttack::Primary;

	/**
	 * 소유 클라이언트: 카메라에서 사격의 모든 탄을 조준해 즉시 추적한다(WDWeaponHits::TraceBullet).
	 * 빗나감도 보내, 다른 머신이 보여 줄 수 있게 한다.
	 */
	void TraceShot();

	/** 소유 클라이언트에서는 로컬 사격으로, 서버에서는 받은 사본으로 호출된다. */
	void OnTargetDataReady(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag);

	/** 서버: 사거리, 벽, 랙 보상 검사를 통과한 명중마다(탄당 최대 하나) 피해를 준다. */
	void ApplyHits(const FGameplayAbilityTargetDataHandle& Data);

	/**
	 * 서버: 서버가 아는 사수와 명중 사이의 벽을 지난 뒤 남는 피해.
	 * 사거리 밖이거나 무기가 관통하는 것보다 벽이 많으면 0.
	 */
	float GetHitDamageScale(const FHitResult& Hit) const;

private:
	FDelegateHandle TargetDataDelegateHandle;

	/** 소유 클라이언트: TraceShot이 뚫고 지나간 벽의 들어간 곳 · 나온 곳. 사격이 실제로 나갈 때 탄흔만 보이고 비운다. */
	TArray<FHitResult> LocalWallHits;
};

/** 우클릭 공격(칼 강공격). 무기의 AltFireAbility로 둔다. */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_FireWeaponAlt : public UWDGameplayAbility_FireWeapon
{
	GENERATED_BODY()

public:
	UWDGameplayAbility_FireWeaponAlt() { Attack = EWDAttack::Alt; }
};

/**
 * 든 AWDProjectileWeapon(수류탄 투척)의 탄 하나를 발사한다. 소유 클라이언트는 즉시 소모하고,
 * 서버도 소모한 뒤 투사체를 스폰해 모두에게 복제한다. 마지막 탄을 쓰면 이전 무기로 돌아간다.
 */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_LaunchProjectile : public UWDWeaponAbility
{
	GENERATED_BODY()

public:
	UWDGameplayAbility_LaunchProjectile();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	/** 서버: 시점 앞에 투사체를 스폰한다. SpreadAngle 안에서 퍼진다. */
	void SpawnProjectile(AWDCharacter* Character, const AWDProjectileWeapon* Weapon, float SpreadAngle);

	UFUNCTION()
	void OnLaunchFinished();

	/** 우클릭 변형: AltLaunchSpeed · AltLaunchLoftAngle로 가볍게 던진다. */
	bool bAlternate = false;
};

/** 우클릭으로 가볍게 던진다. */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_LaunchProjectileAlt : public UWDGameplayAbility_LaunchProjectile
{
	GENERATED_BODY()

public:
	UWDGameplayAbility_LaunchProjectileAlt() { bAlternate = true; }
};

/**
 * 든 AWDDeviceWeapon의 충전 하나를 쓴다(대시, 치료, 방어벽). 소유 클라이언트는 소모하고 예측 가능한 효과를
 * 즉시 쓰며, 서버는 소모한 뒤 실제로 쓴다(AWDDeviceWeapon::Use). 든 장치의 마지막 충전을 쓰면 이전 무기로 돌아간다.
 */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_UseDevice : public UWDWeaponAbility
{
	GENERATED_BODY()

public:
	UWDGameplayAbility_UseDevice();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

protected:
	/** 사용할 장치: 든 것. */
	virtual AWDDeviceWeapon* GetDevice(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const;

	/** 충전을 쓰고 효과를 낸 뒤 회복 시간을 기다린다. 시전이 있으면 시전이 끝난 뒤. */
	void UseNow();

	UFUNCTION()
	void OnCastFinished();

	UFUNCTION()
	void OnUseFinished();

	bool bCasting = false;

	/** 우클릭 변형: AWDDeviceWeapon::CanUseAlternate · UseAlternate. */
	bool bAlternate = false;
};

/** 든 장치의 우클릭 사용(예: 자기 치유). */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_UseDeviceAlt : public UWDGameplayAbility_UseDevice
{
	GENERATED_BODY()

public:
	UWDGameplayAbility_UseDeviceAlt() { bAlternate = true; }
};

/**
 * 받은 AWDDeviceWeapon(스펙의 source object)을 꺼내지 않고 쓴다. 든 무기는 그대로 유지된다.
 * bUseAtOnce인 장치는 존재하는 동안 소유자에게 하나씩 준다. AWDCharacter::UseDeviceAtOnce가 활성화한다.
 */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_UseDeviceAtOnce : public UWDGameplayAbility_UseDevice
{
	GENERATED_BODY()

protected:
	virtual AWDDeviceWeapon* GetDevice(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const override;
};

/** 재장전 시간 뒤 든 무기의 탄창을 채운다. 무기를 바꾸면 취소된다. */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_Reload : public UWDWeaponAbility
{
	GENERATED_BODY()

public:
	UWDGameplayAbility_Reload();

	virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayTagContainer* SourceTags, const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const override;
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

protected:
	UFUNCTION()
	void OnReloadFinished();
};
