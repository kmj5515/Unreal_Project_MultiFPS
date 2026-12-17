// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDProjectileWeapon.h"
#include "WDWeapon_Grenade.generated.h"

class UStaticMeshComponent;

/** 손수류탄. 던질 때마다 하나를 소모한다. 탄창이 지닌 개수이고 재장전은 없다. */
UCLASS()
class MULTIFPS_API AWDWeapon_Grenade : public AWDProjectileWeapon
{
	GENERATED_BODY()

public:
	AWDWeapon_Grenade();

protected:
	virtual UStaticMeshComponent* GetFirstPersonHeldMesh() const override { return FirstPersonGrenadeMesh; }

	/** 손에 든 수류탄. 스태틱 메시이며 무기 스켈레탈 메시는 비워 두고 여기에 붙인다. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> FirstPersonGrenadeMesh;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> ThirdPersonGrenadeMesh;
};
