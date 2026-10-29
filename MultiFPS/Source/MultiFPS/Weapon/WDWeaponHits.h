// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class AWDCharacter;
class AWDWeapon;
class UPrimitiveComponent;
class UWorld;
struct FHitResult;

/** Bullet and melee hits: tracing a bullet through walls, and the server's side of a hit the shooter reports. */
namespace WDWeaponHits
{
	/** Most walls one bullet goes through. */
	constexpr int32 MaxWalls = 3;

	/** Component tag of walls no bullet goes through, however thin, such as a deployed shield. */
	MULTIFPS_API extern const FName ImpenetrableTag;

	/**
	 * Where Wall's far side is along Direction from Entry, where a bullet struck it: false when it is thicker than
	 * MaxThickness there, or impenetrable (ImpenetrableTag). Only Wall itself is traced.
	 */
	bool FindWallExit(UPrimitiveComponent& Wall, const FVector& Entry, const FVector& Direction, float MaxThickness, FVector& OutExit);

	/**
	 * Owning client: traces one bullet of Weapon from Start along Direction, on through walls (anything but a pawn) up
	 * to the weapon's PenetrationDepth. The hit is the first pawn, the wall that stopped it, or a miss at MaxRange;
	 * its TraceStart and TraceEnd are always the whole bullet's, Start and MaxRange along Direction.
	 */
	FHitResult TraceBullet(const UWorld& World, const AActor* Shooter, const AWDWeapon& Weapon, const FVector& Start, const FVector& Direction);

	/**
	 * Server: the total thickness of level geometry (static objects) between Start and End, Target aside, measured
	 * as a bullet would go through it. False when a wall is thicker than MaxThickness allows, or there are more than
	 * MaxWalls of them.
	 */
	bool MeasureWalls(const UWorld& World, const AActor* Shooter, const AActor* Target, const FVector& Start, const FVector& End, float MaxThickness, float& OutThickness);

	/**
	 * Whether Hit's target was where the shooter saw it: a character rewound by the shooter's ping
	 * (UWDLagCompensation), anything else roughly where the server has it, since only characters are rewound.
	 */
	bool IsTargetWhereShooterSawIt(const AWDCharacter* Shooter, const FHitResult& Hit);

	/**
	 * Damages what Hit struck with Weapon's damage, scaled by the body part and by DamageScale (what walls on the way
	 * left of it). Nothing for a dead character, an actor without an ability system, or a teammate unless the
	 * weapon's fire ability allows friendly fire.
	 */
	void ApplyHit(AWDCharacter* Shooter, const AWDWeapon* Weapon, const FHitResult& Hit, float DamageScale = 1.f);
}
