// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WDWeaponAbilities.generated.h"

class AWDCharacter;
class AWDWeapon;
class AWDProjectileWeapon;

/** Base for abilities that act on the avatar's held weapon. */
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
 * Fires one shot of the held weapon. Held triggers re-activate it every frame, and the weapon's fire interval
 * paces the shots.
 *
 * Bullets fly (UWDBallistics): the owning client sends the shot, where it left and which way each bullet went,
 * as target data, flies the bullets itself and reports what they hit; the server records the shot and checks
 * each reported hit against it. Hitscan weapons (melee) trace at once on the owning client and send the hits,
 * which the server checks for range, line of sight and lag compensation. Damage is UWDGameplayEffect_Damage.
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

	/** Damages players on the shooter's own team. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon")
	bool bFriendlyFire = false;

protected:
	/**
	 * Owning client: aims every bullet of the shot from the camera. Bullets in flight go as one
	 * FWDGameplayAbilityTargetData_Shot; hitscan ones are traced now, as a line or a swept sphere.
	 */
	void TraceShot();

	/** Called with the local shot on the owning client and with the received copy on the server. */
	void OnTargetDataReady(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag);

	/** Server: damages each hitscan hit that passes the range, line-of-sight and lag compensation checks. */
	void ApplyHits(const FGameplayAbilityTargetDataHandle& Data);

	bool IsHitPlausible(const FHitResult& Hit) const;

private:
	FDelegateHandle TargetDataDelegateHandle;
};

/**
 * Launches one round of the held AWDProjectileWeapon: a thrown grenade or a rocket. The owning client spends it at
 * once; the server spends it too and spawns the projectile, which replicates to everyone. Spending the last round
 * switches back to the previous weapon.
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
	/** Server: spawns the projectile in front of the view, scattered within SpreadAngle. */
	void SpawnProjectile(AWDCharacter* Character, const AWDProjectileWeapon* Weapon, float SpreadAngle);

	UFUNCTION()
	void OnLaunchFinished();
};

/** Refills the held weapon's magazine after its reload time. Switching weapons cancels it. */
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
