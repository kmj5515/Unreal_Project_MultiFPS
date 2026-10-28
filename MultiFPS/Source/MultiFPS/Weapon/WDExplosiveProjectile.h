// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDExplosion.h"
#include "Weapon/WDProjectile.h"
#include "WDExplosiveProjectile.generated.h"

/**
 * A frag grenade or a rocket. When it goes off, the server damages everything with an ability system in range and
 * in line of sight, less with distance, through UWDGameplayEffect_Damage from the launcher's ability system.
 */
UCLASS()
class MULTIFPS_API AWDExplosiveProjectile : public AWDProjectile
{
	GENERATED_BODY()

public:
	/** Damage at the centre of the explosion. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion", meta = (ClampMin = "0"))
	float ExplosionDamage = 150.f;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion", meta = (ClampMin = "0", Units = "cm"))
	float ExplosionRadius = 600.f;

	/** Fraction of the damage left at the edge of the radius. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion", meta = (ClampMin = "0", ClampMax = "1"))
	float MinDamageFraction = 0.1f;

	/** Damage to vehicles is multiplied by this, so anti-vehicle rounds can be weak against infantry. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion", meta = (ClampMin = "0"))
	float VehicleDamageScale = 1.f;

	/** Damages the launcher's teammates. The launcher is always damaged. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion")
	bool bFriendlyFire = false;

	/** Local players closer than ExplosionRadius times this feel the blast shake their view, more the closer they are. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "0"))
	float ViewShakeRadiusScale = 3.f;

	/** Speed given to loose physics bodies at the centre, such as ragdolls, falling off toward the edge. Heavier things move less. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float BlastSpeed = 500.f;

	/** Bodies heavier than this get proportionally less speed, so the blast nudges a vehicle rather than throwing it. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "1", Units = "kg"))
	float BlastFullSpeedMass = 150.f;

	/** Speed a living character in the open is knocked away with at the centre, falling off toward the edge. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float CharacterBlastSpeed = 800.f;

protected:
	virtual void Detonate() override;
	virtual void PlayDetonationEffects(const FVector& Origin) override;

	FWDExplosionParams GetExplosionParams() const;
};
