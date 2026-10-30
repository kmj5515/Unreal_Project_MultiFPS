// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDShieldWall.generated.h"

class UStaticMeshComponent;

/**
 * 요원이 세우는 벽(AWDShieldDevice). 수명이 다할 때까지 모든 이동과 총알(WDWeaponHits::ImpenetrableTag)을 막는다.
 * 서버가 스폰해 복제하며, 다음 라운드에 정리된다.
 */
UCLASS()
class MULTIFPS_API AWDShieldWall : public AActor
{
	GENERATED_BODY()

public:
	AWDShieldWall();

	/** 액터 앞 방향 두께, 폭, 높이. 액터 위치(바닥)에 선다. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield", meta = (Units = "cm"))
	FVector Size = FVector(20.f, 300.f, 200.f);

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Shield")
	TObjectPtr<UStaticMeshComponent> Mesh;
};
