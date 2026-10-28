// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDWeaponAbilities.h"

AWDProjectileWeapon::AWDProjectileWeapon()
{
	Slot = EWDWeaponSlot::Ability1;
	FireAbility = UWDGameplayAbility_LaunchProjectile::StaticClass();
	FireMode = EWDFireMode::SemiAutomatic;
	// Rounds fly as actors, not through the bullet simulation
	MuzzleVelocity = 0.f;
}
