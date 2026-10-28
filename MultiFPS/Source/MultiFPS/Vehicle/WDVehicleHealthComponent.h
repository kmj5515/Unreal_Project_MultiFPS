// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AbilitySystemComponent.h"
#include "WDVehicleHealthComponent.generated.h"

class AWDCharacter;
class UParticleSystem;
class UParticleSystemComponent;
class USoundBase;
class UWDAttributeSet;
class UWDVehicleSeatComponent;
struct FWDExplosionParams;

/**
 * Ability system and health of a vehicle or aircraft. Weapons damage it like a character, through
 * UWDGameplayEffect_Damage on the UWDAttributeSet the owner creates as a default subobject.
 *
 * At 0 health the vehicle is wrecked: it explodes, kills everyone aboard, locks its seats, burns for a while
 * and is destroyed; the game mode then pays whoever wrecked an enemy vehicle and, unless it was bought, spawns a
 * fresh one where this one started.
 * Hard impacts damage it too, so a crashed aircraft blows up.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDVehicleHealthComponent : public UAbilitySystemComponent
{
	GENERATED_BODY()

public:
	UWDVehicleHealthComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetMaxHealth() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsWrecked() const { return bWrecked; }

	/** Health the vehicle starts with. */
	UPROPERTY(EditDefaultsOnly, Category = "Health", meta = (ClampMin = "1"))
	float MaxHealth = 500.f;

	/** Smoke rises from the vehicle below this fraction of its health. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Effects", meta = (ClampMin = "0", ClampMax = "1"))
	float SmokeHealthFraction = 0.5f;

	/** The vehicle burns below this fraction of its health, and as a wreck. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Effects", meta = (ClampMin = "0", ClampMax = "1"))
	float FireHealthFraction = 0.25f;

	/** Where smoke and fire come out, relative to the vehicle root. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Effects")
	FVector DamageEffectOffset = FVector(0.f, 0.f, 100.f);

	UPROPERTY(EditDefaultsOnly, Category = "Health|Effects")
	TObjectPtr<UParticleSystem> SmokeEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Health|Effects")
	TObjectPtr<UParticleSystem> FireEffect;

	/** Replaces FireEffect once the vehicle is wrecked. FireEffect keeps burning when unset. */
	UPROPERTY(EditDefaultsOnly, Category = "Wreck|Effects")
	TObjectPtr<UParticleSystem> WreckFireEffect;

	/** Collisions that change the vehicle's speed by more than this damage it. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Impact", meta = (ClampMin = "0", Units = "cm/s"))
	float ImpactDamageMinSpeed = 1200.f;

	/** Damage per cm/s of speed change above ImpactDamageMinSpeed. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Impact", meta = (ClampMin = "0"))
	float ImpactDamagePerSpeed = 0.25f;

	/** Damage to a destructible (AWDDestructible) driven into, per cm/s of speed change. The vehicle takes none. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Impact", meta = (ClampMin = "0"))
	float RamDamagePerSpeed = 0.3f;

	/** Damage at the centre of the wreck explosion. Spares the destroyer's team; a wreck nobody caused spares nobody. */
	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0"))
	float ExplosionDamage = 120.f;

	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0", Units = "cm"))
	float ExplosionRadius = 800.f;

	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0", ClampMax = "1"))
	float ExplosionMinDamageFraction = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "Wreck|Effects")
	TObjectPtr<UParticleSystem> ExplosionEffect;

	UPROPERTY(EditDefaultsOnly, Category = "Wreck|Effects")
	TObjectPtr<USoundBase> ExplosionSound;

	/** Damage to each occupant thrown out of the wreck; less than a full health so they can be downed and revived. */
	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0"))
	float OccupantWreckDamage = 60.f;

	/** Speed occupants are thrown out at, away from the vehicle's middle, on top of its horizontal velocity. */
	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0", Units = "cm/s"))
	float OccupantEjectSpeed = 400.f;

	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0", Units = "cm/s"))
	float OccupantEjectLift = 400.f;

	/** Upward speed the explosion gives the wreck itself. */
	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0", Units = "cm/s"))
	float WreckLaunchSpeed = 450.f;

	/** Largest random spin the explosion gives the wreck. */
	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0", Units = "deg/s"))
	float WreckSpinSpeed = 60.f;

	/** How long the wreck stays before it is removed. */
	UPROPERTY(EditDefaultsOnly, Category = "Wreck", meta = (ClampMin = "0.1", Units = "s"))
	float WreckLifeSpan = 15.f;

protected:
	UFUNCTION()
	void OnRep_Wrecked();

	/** Ejected are the occupants thrown out, whom the blast does not push again. */
	UFUNCTION(NetMulticast, Reliable)
	void MulticastExploded(FVector_NetQuantize Origin, const TArray<AWDCharacter*>& Ejected);

	UFUNCTION()
	void OnOwnerHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);

	/** Server. */
	void HandleDamaged(AActor* DamageInstigator, AActor* DamageCauser, float Damage);
	void HandleOutOfHealth(AActor* DamageInstigator, AActor* DamageCauser);

	/** Server: kills the occupants, explodes, and hands the wreck to the game mode. */
	void Wreck(AActor* DamageInstigator);

	/** Turns smoke and fire on or off for the current health. Not on a dedicated server. */
	void UpdateDamageEffects();
	void OnHealthChanged(const FOnAttributeChangeData& Data);

	FWDExplosionParams GetExplosionParams() const;
	UWDVehicleSeatComponent* GetSeats() const;
	UParticleSystemComponent* SpawnDamageEffect(UParticleSystem* Effect) const;

	UPROPERTY(ReplicatedUsing = OnRep_Wrecked)
	bool bWrecked = false;

private:
	UPROPERTY(Transient)
	TObjectPtr<UParticleSystemComponent> SmokeComponent;

	UPROPERTY(Transient)
	TObjectPtr<UParticleSystemComponent> FireComponent;

	TWeakObjectPtr<UWDAttributeSet> HealthSet;

	/** Server: where the vehicle started, for its replacement. */
	FTransform HomeTransform;
	float LastImpactDamageTime = -1.f;
};
