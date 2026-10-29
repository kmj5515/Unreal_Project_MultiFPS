// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "WDWeaponAbilities.generated.h"

class AWDCharacter;
class AWDDeviceWeapon;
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
 * Bullets are hitscan: the owning client traces each one the moment it fires (a line, or a short swept sphere
 * for melee), on through walls as far as the weapon's PenetrationDepth, and sends the hits as target data; the
 * server takes one per bullet, checks each for range and lag compensation, and measures the walls on the way itself
 * for what damage they leave. UWDShotEffects shows the shot. Damage is UWDGameplayEffect_Damage.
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
	 * Owning client: aims every bullet of the shot from the camera and traces it now (WDWeaponHits::TraceBullet).
	 * Misses go too, so other machines can show them.
	 */
	void TraceShot();

	/** Called with the local shot on the owning client and with the received copy on the server. */
	void OnTargetDataReady(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag);

	/** Server: damages each hit, up to one per bullet, that passes the range, wall and lag compensation checks. */
	void ApplyHits(const FGameplayAbilityTargetDataHandle& Data);

	/**
	 * Server: what is left of a hit's damage after the walls between the shooter and it, as the server has them;
	 * 0 when it is out of range or behind more wall than the weapon goes through.
	 */
	float GetHitDamageScale(const FHitResult& Hit) const;

private:
	FDelegateHandle TargetDataDelegateHandle;
};

/**
 * Launches one round of the held AWDProjectileWeapon: a thrown grenade. The owning client spends it at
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

/**
 * Uses one charge of the held AWDDeviceWeapon: a dash, a heal, a shield. The owning client spends it and uses the
 * device at once for what it predicts, the server spends it and uses it for real (AWDDeviceWeapon::Use). Spending the
 * last charge of the device in hand switches back to the previous weapon.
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

protected:
	/** The device to use: the one in hand. */
	virtual AWDDeviceWeapon* GetDevice(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const;

	UFUNCTION()
	void OnUseFinished();
};

/**
 * Uses the AWDDeviceWeapon it was given for (its spec's source object) without taking it out: the weapon in hand stays.
 * Each device with bUseAtOnce gives its owner one for as long as it exists; AWDCharacter::UseDeviceAtOnce activates it.
 */
UCLASS()
class MULTIFPS_API UWDGameplayAbility_UseDeviceAtOnce : public UWDGameplayAbility_UseDevice
{
	GENERATED_BODY()

protected:
	virtual AWDDeviceWeapon* GetDevice(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo) const override;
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
