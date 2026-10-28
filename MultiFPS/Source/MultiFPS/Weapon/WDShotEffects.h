// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDShotEffects.generated.h"

class AWDCharacter;
class AWDTracer;
class AWDWeapon;

/** One pull of the trigger as other machines play it: where the bullets left and the way each one went. */
USTRUCT()
struct FWDShot
{
	GENERATED_BODY()

	/** The shooter's eye. */
	UPROPERTY()
	FVector_NetQuantize10 Origin;

	/** One per bullet; several for a shotgun. None for a throw. */
	UPROPERTY()
	TArray<FVector_NetQuantizeNormal> Directions;
};

/**
 * What a shot looks like. Bullets are hitscan: the shooter's machine traces them the moment it fires and the
 * fire ability sends the hits to the server (UWDGameplayAbility_FireWeapon). This only shows them: other machines
 * trace each bullet again for impacts, and every machine sends a tracer from the muzzle to where the bullet
 * stopped, flying at the weapon's TracerSpeed. The subsystem only ticks while tracers fly.
 */
UCLASS()
class MULTIFPS_API UWDShotEffects : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	// FTickableGameObject; ticking is switched on only while tracers fly
	virtual ETickableTickType GetTickableTickType() const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	/** A shot fired on another machine by Shooter: its bullets traced again for impacts and tracers. */
	void PlayShot(AWDCharacter* Shooter, AWDWeapon* Weapon, const FWDShot& Shot);

	/** A tracer from Weapon's muzzle to End. Nothing for a weapon without a TracerMesh, or on a dedicated server. */
	void SpawnTracer(AWDWeapon* Weapon, const FVector& End);

private:
	struct FTracerFlight
	{
		TWeakObjectPtr<AWDTracer> Tracer;
		FVector Start = FVector::ZeroVector;
		FVector Direction = FVector::ForwardVector;
		float Length = 0.f;
		float Flown = 0.f;
		float Speed = 0.f;
		/** World time Flown is for. A tracer spawned this frame waits for the next. */
		double Time = 0.0;
	};

	/** Moves Flight on by DeltaSeconds. False once it has reached its end. */
	static bool StepTracer(FTracerFlight& Flight, float DeltaSeconds);

	void SetTicking(bool bTicking);

	TArray<FTracerFlight> Tracers;
};
