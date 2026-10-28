// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDWeapon.h"
#include "WDProjectileWeapon.generated.h"

class AWDProjectile;

/**
 * A weapon whose rounds are projectiles the server spawns, such as rocket and grenade launchers, fired by
 * UWDGameplayAbility_LaunchProjectile. Rounds leave from in front of the eye along the aim, scattered by the
 * weapon's spread. The Blueprint subclass (Content/Blueprints/Weapons) sets the projectile.
 */
UCLASS()
class MULTIFPS_API AWDProjectileWeapon : public AWDWeapon
{
	GENERATED_BODY()

public:
	AWDProjectileWeapon();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile")
	TSubclassOf<AWDProjectile> ProjectileClass;

	/** Speed the projectile leaves at, on top of the launcher's own velocity. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile", meta = (ClampMin = "0", Units = "cm/s"))
	float LaunchSpeed = 1500.f;

	/** Launches go this far above the aim, so a throw at the horizon still arcs. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile", meta = (Units = "deg"))
	float LaunchLoftAngle = 0.f;

	/** Time after a launch before the weapon can be put away or fired again, such as a throw's follow-through. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile", meta = (ClampMin = "0", Units = "s"))
	float LaunchRecoveryTime = 0.f;
};
