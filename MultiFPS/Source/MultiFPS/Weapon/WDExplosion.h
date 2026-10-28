// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GenericTeamAgentInterface.h"

class AActor;
class UAbilitySystemComponent;
class UWorld;

/** Shape of a blast, shared by explosive projectiles and exploding vehicles. */
struct FWDExplosionParams
{
	/** Damage at the centre. */
	float Damage = 150.f;
	float Radius = 600.f;
	/** Fraction of the damage left at the edge of the radius. */
	float MinDamageFraction = 0.1f;
	/** Damage to vehicles is multiplied by this. */
	float VehicleDamageScale = 1.f;

	/** Damages the source team as well as everyone else. */
	bool bFriendlyFire = false;

	/** Speed given to loose physics bodies at the centre, falling off toward the edge. Heavier things move less. */
	float BlastSpeed = 500.f;
	/** Bodies heavier than this get proportionally less speed. */
	float BlastFullSpeedMass = 150.f;

	/** Speed a living character in the open is knocked away with at the centre, falling off toward the edge. */
	float CharacterBlastSpeed = 800.f;

	/** Local players closer than Radius times this feel the blast shake their view. */
	float ViewShakeRadiusScale = 3.f;

	/** How far bots hear the blast. */
	float NoiseRange = 15000.f;
};

namespace WDExplosion
{
	/**
	 * Server: damages everything with an ability system in the radius and in line of sight, less with distance,
	 * through UWDGameplayEffect_Damage from Source. Source's owner is the instigator, Causer the damage causer.
	 * Members of SourceTeam are spared without friendly fire, except AlwaysDamaged (the thrower).
	 * Bots within NoiseRange hear it, from Causer's instigator or Causer itself.
	 */
	void ApplyDamage(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params, UAbilitySystemComponent* Source, AActor* Causer,
		FGenericTeamId SourceTeam, const AActor* AlwaysDamaged, TArrayView<const AActor* const> IgnoredActors = {});

	/**
	 * Pushes simulating bodies in the radius away from Origin, and knocks back living characters not behind cover.
	 * Runs on every machine, since ragdolls are local; characters are pushed by the server and their own client.
	 * Characters in UnpushedCharacters are left alone, for those already sent flying another way.
	 */
	void PushPhysicsBodies(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params, const AActor* IgnoredActor = nullptr,
		TArrayView<const AActor* const> UnpushedCharacters = {});

	/** Shakes the view of local players near Origin. */
	void ShakeLocalViews(UWorld* World, const FVector& Origin, const FWDExplosionParams& Params);
}
