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

	/** 설치하는 동안 3인칭 폭탄을 손에서 떼어 놓일 자리 바닥에 실제 크기로 둔다: 두 손이 그 위를 누른다. 끝나면 손으로 되돌린다. */
	virtual void HandleBombActionChanged(EWDBombAction Action) override;

protected:
	/** 손에 든 폭탄. 스태틱 메시이며 무기 스켈레탈 메시는 비워 두고 여기에 붙인다. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> FirstPersonBombMesh;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> ThirdPersonBombMesh;

private:
	/** 손에 붙어 있을 때의 상대 배치. 바닥에 내려놓았다 되돌릴 때 쓴다. */
	FTransform ThirdPersonBombInHand;
};
