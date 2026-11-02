// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDProjectileWeapon.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDWeaponAbilities.h"

AWDProjectileWeapon::AWDProjectileWeapon()
{
	Slot = EWDWeaponSlot::Ability1;
	FireAbility = UWDGameplayAbility_LaunchProjectile::StaticClass();
	AltFireAbility = UWDGameplayAbility_LaunchProjectileAlt::StaticClass();
	FireMode = EWDFireMode::SemiAutomatic;
}
