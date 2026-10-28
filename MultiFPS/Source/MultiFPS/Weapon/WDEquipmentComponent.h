// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WDEquipmentComponent.generated.h"

class AWDCharacter;
class AWDWeapon;
class UWDLoadout;

DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnWeaponChanged, AWDWeapon* /*NewWeapon*/, AWDWeapon* /*OldWeapon*/);

/**
 * A character's weapon slots. The server spawns the loadout it is given and owns which weapon is held; the owning
 * client switches immediately and tells the server.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDEquipmentComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDEquipmentComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Server: replaces whatever is carried with Loadout's weapons and holds the first that can be held. */
	void GiveLoadout(const UWDLoadout* Loadout);

	/** Server: replaces whatever is carried with Weapons, one per slot, and holds the first that can be held. */
	void GiveWeapons(TConstArrayView<TSubclassOf<AWDWeapon>> WeaponClasses);

	/** Owning client or server: holds the weapon in Slot (an EWDWeaponSlot). Ignored if the slot is empty, out of ammo or already held. */
	void EquipSlot(int32 Slot);

	/** Owning client or server: holds the next (+1) or previous (-1) weapon that can be held, wrapping around. */
	void CycleWeapon(int32 Direction);

	/** Owning client or server: goes back to the weapon held before this one, or the first one that can be held. */
	void EquipPreviousWeapon();

	AWDWeapon* GetCurrentWeapon() const { return CurrentWeapon; }
	const TArray<TObjectPtr<AWDWeapon>>& GetWeapons() const { return Weapons; }

	FWDOnWeaponChanged OnWeaponChanged;

protected:
	UFUNCTION(Server, Reliable)
	void ServerEquipSlot(int32 Slot);

	UFUNCTION()
	void OnRep_Weapons();

	UFUNCTION()
	void OnRep_CurrentWeapon(AWDWeapon* OldWeapon);

	void SetCurrentWeapon(AWDWeapon* NewWeapon);

	/** Shows the held weapon, hides the rest and stops a reload of the old one. Runs on every machine. */
	void ApplyCurrentWeapon(AWDWeapon* OldWeapon);

	AWDCharacter* GetCharacter() const;

	/** True if Slot holds a weapon other than the current one that has ammo left. */
	bool CanEquip(int32 Slot) const;

	/** One entry per EWDWeaponSlot, null where nothing is carried. */
	UPROPERTY(ReplicatedUsing = OnRep_Weapons)
	TArray<TObjectPtr<AWDWeapon>> Weapons;

	/** The weapon held before the current one, on this machine. */
	TWeakObjectPtr<AWDWeapon> PreviousWeapon;

	UPROPERTY(ReplicatedUsing = OnRep_CurrentWeapon)
	TObjectPtr<AWDWeapon> CurrentWeapon;
};
