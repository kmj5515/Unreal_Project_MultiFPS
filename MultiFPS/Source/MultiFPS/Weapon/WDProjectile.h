// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GenericTeamAgentInterface.h"
#include "WDProjectile.generated.h"

class AWDWeapon;
class UAbilitySystemComponent;
class UAudioComponent;
class UParticleSystem;
class UParticleSystemComponent;
class UProjectileMovementComponent;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

/**
 * A thrown grenade or a launched round. The server spawns it and simulates the flight; clients see the replicated
 * movement. It detonates when the fuse runs out, or on impact if bDetonateOnImpact; what that does is up to the
 * subclass: an explosion, smoke, a flash.
 *
 * The Blueprint subclass (Content/Blueprints/Weapons) sets the mesh, trail, effects, and the flight on the
 * ProjectileMovement component: bounces, gravity.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDProjectile : public AActor
{
	GENERATED_BODY()

public:
	AWDProjectile();

	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void PostNetReceiveVelocity(const FVector& NewVelocity) override;

	/** Server, between deferred spawn and FinishSpawning: who launched it, with what and how fast. */
	void InitLaunch(UAbilitySystemComponent* InSourceAbilitySystem, const AWDWeapon* InSourceWeapon, const FVector& Velocity);

	/** The weapon it was launched from, which names it in the killfeed. */
	TSubclassOf<AWDWeapon> GetSourceWeaponClass() const { return SourceWeaponClass; }

	/** Its flight, such as its gravity, for aiming a throw. */
	const UProjectileMovementComponent* GetProjectileMovement() const { return ProjectileMovement; }

	/** Detonates this long after launch if nothing set it off before. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "0", Units = "s"))
	float FuseTime = 3.5f;

	/** Detonates on the first thing it hits, like a rocket, rather than bouncing until the fuse runs out. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile")
	bool bDetonateOnImpact = false;

	/** Hits characters rather than passing through them. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile")
	bool bHitCharacters = false;

	/** Played where it detonates. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects")
	TObjectPtr<UParticleSystem> DetonationEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects")
	TObjectPtr<USoundBase> DetonationSound;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects")
	TObjectPtr<USoundBase> BounceSound;

	/** Looped while it flies, e.g. a rocket motor. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects")
	TObjectPtr<USoundBase> FlightSound;

	/** Bounces slower than this make no sound, so a rolling grenade is quiet. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float MinBounceSoundSpeed = 150.f;

protected:
	/** Server, once, when the fuse runs out or on impact. */
	virtual void Detonate() PURE_VIRTUAL(AWDProjectile::Detonate, );

	/** Server: plays PlayDetonationEffects on every machine. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastDetonated(FVector_NetQuantize Origin);

	/** Every machine: stops the flight, trail and flight sound, hides the mesh and plays the detonation effect and sound. */
	virtual void PlayDetonationEffects(const FVector& Origin);

	/** Server, for a projectile that is spent once it goes off: hides it and removes it once the multicast is out. */
	void Retire();

	bool HasDetonated() const { return bDetonated; }

	/** The launcher's, on their PlayerState, so it outlives the launcher's pawn. */
	UAbilitySystemComponent* GetSourceAbilitySystem() const { return SourceAbilitySystem.Get(); }
	FGenericTeamId GetSourceTeam() const { return SourceTeam; }

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<USphereComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UStaticMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UParticleSystemComponent> Trail;

	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

private:
	/** Server: runs Detonate once. */
	void TriggerDetonation();

	UFUNCTION()
	void OnBounce(const FHitResult& ImpactResult, const FVector& ImpactVelocity);

	UFUNCTION()
	void OnStop(const FHitResult& ImpactResult);

	TWeakObjectPtr<UAbilitySystemComponent> SourceAbilitySystem;
	FGenericTeamId SourceTeam = FGenericTeamId::NoTeam;
	TSubclassOf<AWDWeapon> SourceWeaponClass;

	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> FlightAudio;

	FTimerHandle FuseTimer;
	bool bDetonated = false;
};
