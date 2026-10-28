// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDProjectileWeapon.h"
#include "WDWeapon_Grenade.generated.h"

class UStaticMeshComponent;

/** Hand grenades. Each throw spends one; the magazine is the number carried and there is no reload. */
UCLASS()
class MULTIFPS_API AWDWeapon_Grenade : public AWDProjectileWeapon
{
	GENERATED_BODY()

public:
	AWDWeapon_Grenade();

protected:
	/** The grenade in hand. A static mesh, carried by the weapon's skeletal meshes, which are left empty. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> FirstPersonGrenadeMesh;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> ThirdPersonGrenadeMesh;
};
