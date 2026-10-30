// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDWeapon.h"
#include "WDBombWeapon.generated.h"

class UStaticMeshComponent;

/**
 * 라운드의 폭탄을 든 상태. 폭탄 슬롯에 들어간다. AWDBomb이 소지 중에 넣고 떨어뜨리거나 설치하면 뺀다.
 * 들고 발사 입력을 누르고 있으면 폭탄 지점에 설치한다. 자체로 발사하지는 않는다.
 */
UCLASS()
class MULTIFPS_API AWDBombWeapon : public AWDWeapon
{
	GENERATED_BODY()

public:
	AWDBombWeapon();

protected:
	/** 손에 든 폭탄. 스태틱 메시이며 무기 스켈레탈 메시는 비워 두고 여기에 붙인다. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> FirstPersonBombMesh;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> ThirdPersonBombMesh;
};
