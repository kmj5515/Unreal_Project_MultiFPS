// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDProjectile.h"
#include "WDSlowProjectile.generated.h"

class AWDSlowZone;

/**
 * 냉기 구체. 처음 닿은 곳에서 깨져 그 아래 바닥에 둔화 지역(ZoneClass)을 깐다.
 * 벽에 맞으면 벽 앞 바닥에, 바닥을 못 찾으면 맞은 자리에 깐다.
 */
UCLASS()
class MULTIFPS_API AWDSlowProjectile : public AWDProjectile
{
	GENERATED_BODY()

public:
	AWDSlowProjectile();

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Slow")
	TSubclassOf<AWDSlowZone> ZoneClass;

	/** 맞은 곳에서 아래로 바닥을 찾는 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Slow", meta = (ClampMin = "0", Units = "cm"))
	float MaxFloorDistance = 1000.f;

protected:
	virtual void Detonate() override;
};
