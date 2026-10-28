// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDWeapon.h"
#include "WDBombWeapon.generated.h"

class UStaticMeshComponent;

/**
 * The round's bomb in its carrier's hands, in the bomb slot. AWDBomb puts it there while carried and takes it away
 * when dropped or planted. Holding the fire input with it out plants the bomb at a bomb site; it fires nothing itself.
 */
UCLASS()
class MULTIFPS_API AWDBombWeapon : public AWDWeapon
{
	GENERATED_BODY()

public:
	AWDBombWeapon();

protected:
	/** The bomb in hand. A static mesh, carried by the weapon's skeletal meshes, which are left empty. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> FirstPersonBombMesh;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> ThirdPersonBombMesh;
};
