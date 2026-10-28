// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AWDCharacter;
class AWDWeapon;
struct FHitResult;

/** Server side of a bullet or melee hit, whether it was flown on the server or reported by the shooter. */
namespace WDWeaponHits
{
	/**
	 * Whether Hit's target was where the shooter saw it: a character rewound by the shooter's ping
	 * (UWDLagCompensation), anything else roughly where the server has it, since vehicles are not rewound.
	 */
	bool IsTargetWhereShooterSawIt(const AWDCharacter* Shooter, const FHitResult& Hit);

	/**
	 * Damages what Hit struck with Weapon's damage, scaled by the body part. Nothing for a dead character, an actor
	 * without an ability system, or a teammate unless the weapon's fire ability allows friendly fire.
	 */
	void ApplyHit(AWDCharacter* Shooter, const AWDWeapon* Weapon, const FHitResult& Hit);
}
