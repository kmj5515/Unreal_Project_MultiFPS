// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDWeapon.h"
#include "WDDeviceWeapon.generated.h"

class AWDCharacter;
class UStaticMeshComponent;

/**
 * An agent ability that does its work the moment it is used rather than firing rounds: a dash, a heal, a shield
 * wall, a scan. Used by UWDGameplayAbility_UseDevice; the magazine counts the charges. Subclasses do the work in Use;
 * Blueprint subclasses (Content/Blueprints/Abilities) pick the slot, the name and the numbers.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDDeviceWeapon : public AWDWeapon
{
	GENERATED_BODY()

public:
	AWDDeviceWeapon();

	/** Whether User can use it now. Checked on the owning client and again on the server. */
	virtual bool CanUse(const AWDCharacter& User) const { return true; }

	/**
	 * Does what the device does, once a charge is spent. Called on the owning client with bAuthority false, to show
	 * at once what it can predict, such as its own movement, and on the server with bAuthority true. A listen server's
	 * own player gets only the second call.
	 */
	virtual void Use(AWDCharacter& User, bool bAuthority) {}

	/** Time after a use before the device can be put away or used again. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float UseRecoveryTime = 0.3f;

protected:
	/** Just off where the server's aim from User's eye meets the world within Range, or Range along it. */
	FVector TraceAim(const AWDCharacter& User, float Range) const;

	/** The device in hand. A stand-in shape, carried by the weapon's skeletal meshes, which are left empty. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> FirstPersonDeviceMesh;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> ThirdPersonDeviceMesh;
};
