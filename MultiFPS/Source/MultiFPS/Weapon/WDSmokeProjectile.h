// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDProjectile.h"
#include "WDSmokeProjectile.generated.h"

class UNiagaraComponent;

/**
 * A smoke grenade. When the fuse runs out it lies where it is and pours out smoke for CloudDuration: a cloud that
 * grows to CloudRadius, then thins out over CloudFadeTime. Bots cannot see through it (UWDSmokeSubsystem).
 * The start is replicated, so a player who comes into range later still sees the cloud as it is.
 */
UCLASS()
class MULTIFPS_API AWDSmokeProjectile : public AWDProjectile
{
	GENERATED_BODY()

public:
	AWDSmokeProjectile();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Radius of the cloud now, on any machine: growing, full, then thinning out; 0 before and after. */
	float GetCloudRadius() const;

	FVector GetCloudCentre() const;

	/** How long it pours out smoke, the fade included. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "1", Units = "s"))
	float CloudDuration = 25.f;

	/** Radius that blocks bots' sight once the cloud is full. Match the SmokeEmitter's look. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "0", Units = "cm"))
	float CloudRadius = 500.f;

	/** The cloud's centre is this far above the grenade, as smoke sits on the ground. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (Units = "cm"))
	float CloudHeight = 150.f;

	/** Time to grow from nothing to CloudRadius. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "0", Units = "s"))
	float CloudGrowTime = 3.f;

	/** The last part of CloudDuration, over which the emitter stops and the cloud shrinks away. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Smoke", meta = (ClampMin = "0", Units = "s"))
	float CloudFadeTime = 5.f;

protected:
	virtual void Detonate() override;

	/** The smoke, off until it goes off. Not turned with the grenade, so the plume rises straight. The Blueprint sets its system. */
	UPROPERTY(VisibleAnywhere, Category = "Projectile")
	TObjectPtr<UNiagaraComponent> SmokeEmitter;

private:
	/** Every machine: starts the cloud from SmokeStartTime. */
	void StartSmoke();

	/** Every machine, CloudFadeTime before the end: stops making new smoke. */
	void StopEmitting();

	UFUNCTION()
	void OnRep_SmokeStartTime();

	/** Seconds the cloud has been going, on the server clock; negative before it starts. */
	double GetCloudAge() const;

	/** Server clock when the smoke started; negative before. */
	UPROPERTY(ReplicatedUsing = OnRep_SmokeStartTime)
	double SmokeStartTime = -1.0;

	FTimerHandle StopEmittingTimer;
};
