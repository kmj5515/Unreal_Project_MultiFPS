// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "WDVehicleRunOverComponent.generated.h"

class AWDCharacter;

/**
 * Knocks characters aside when the vehicle drives into them, hurting enemies by the speed. Character capsules take
 * no part in the physics simulation (so a vehicle is not stopped dead by a person), which leaves this to do it.
 *
 * A box around the vehicle's body that overlaps characters. Entering it starts a short timer that, while anyone is
 * inside, checks whether the body is closing on them at speed and within ContactDistance. Characters riding on the
 * vehicle are left alone. Runs on the server for everyone and on clients for their own character, so the push is
 * predicted locally; only the server deals damage.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDVehicleRunOverComponent : public UBoxComponent
{
	GENERATED_BODY()

public:
	UWDVehicleRunOverComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** How far around the body's bounds characters are watched. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0", Units = "cm"))
	float SensorMargin = 60.f;

	/** A character this close to the body's collision is being hit. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0", Units = "cm"))
	float ContactDistance = 25.f;

	/** Slower than this toward a character, the vehicle only nudges them out of the way. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0", Units = "cm/s"))
	float MinClosingSpeed = 50.f;

	/** The least a character is pushed away, so they never end up inside the vehicle. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0", Units = "cm/s"))
	float MinPushSpeed = 300.f;

	/** Share of the vehicle's velocity the character is thrown with. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0"))
	float PushSpeedScale = 1.f;

	/** Upward speed of the push, plus LiftPerClosingSpeed of the closing speed. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0", Units = "cm/s"))
	float PushLift = 150.f;

	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0"))
	float LiftPerClosingSpeed = 0.15f;

	/** Enemies hit faster than this take damage: DamagePerSpeed per cm/s above it. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0", Units = "cm/s"))
	float DamageMinSpeed = 500.f;

	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0"))
	float DamagePerSpeed = 0.1f;

	/** How often characters inside the sensor are checked. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0.01", Units = "s"))
	float CheckInterval = 0.05f;

	/** The same character is not hit again sooner than this. */
	UPROPERTY(EditDefaultsOnly, Category = "Run Over", meta = (ClampMin = "0", Units = "s"))
	float HitCooldown = 0.5f;

private:
	UFUNCTION()
	void OnSensorBeginOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UFUNCTION()
	void OnSensorEndOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	/** Whether this machine handles Character: the server all of them, a client its own. */
	bool HandlesCharacter(const AWDCharacter* Character) const;

	void CheckNearby();
	/** Pushes (and on the server hurts) Character if the body is driving into them. */
	void CheckCharacter(AWDCharacter* Character, float& LastHitTime);
	void DamageCharacter(AWDCharacter* Character, float ClosingSpeed) const;

	UPrimitiveComponent* GetBody() const;

	struct FNearbyCharacter
	{
		TWeakObjectPtr<AWDCharacter> Character;
		float LastHitTime = -1.e9f;
	};
	TArray<FNearbyCharacter> Nearby;

	FTimerHandle CheckTimer;
};
