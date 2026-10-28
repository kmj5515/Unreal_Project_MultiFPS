// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Weapon/WDWeapon.h"
#include "WDWeaponPickup.generated.h"

class AWDCharacter;
class USkeletalMeshComponent;
class USphereComponent;

/**
 * A weapon lying on the ground: dropped on death or with the drop key, with the rounds it had. There is no key to take
 * it: walking over it takes it when its slot is free. Dropped in the buy phase, it is how a player buys for a
 * teammate. The game mode clears them all at the start of each round.
 */
UCLASS()
class MULTIFPS_API AWDWeaponPickup : public AActor
{
	GENERATED_BODY()

public:
	AWDWeaponPickup();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Server: Character drops the weapon in Slot, in front of them or, bInFront false, at their feet. Null when there is none to drop. */
	static AWDWeaponPickup* Drop(AWDCharacter& Character, EWDWeaponSlot Slot, bool bInFront);

	/** Whether the weapon in Slot can be dropped: the primary and secondary weapons. */
	static bool CanDrop(EWDWeaponSlot Slot);

	TSubclassOf<AWDWeapon> GetWeaponClass() const { return WeaponClass; }

protected:
	virtual void BeginPlay() override;

private:
	/** Server: fills the pickup from Weapon. */
	void Fill(const AWDWeapon& Weapon, const AActor* Dropper);
	/** Server: Character takes the weapon into its free slot. */
	void GiveTo(AWDCharacter& Character);
	/** Shows the weapon's third-person mesh, lying down. */
	void ApplyMesh();

	UFUNCTION()
	void OnRep_WeaponClass();

	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USphereComponent> PickupArea;

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponClass)
	TSubclassOf<AWDWeapon> WeaponClass;

	/** Server only: the rounds the weapon had. */
	int32 Ammo = 0;
	int32 ReserveAmmo = 0;

	/** Server only: who dropped it does not take it back by walking over it right away. */
	TWeakObjectPtr<const AActor> Dropper;
	double DropTime = 0.0;
};
