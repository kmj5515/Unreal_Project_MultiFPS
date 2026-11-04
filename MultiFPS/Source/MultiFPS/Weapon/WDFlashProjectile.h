// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDProjectile.h"
#include "WDFlashProjectile.generated.h"

/**
 * 섬광탄. 터지면 서버가 FlashRadius 안에서 직선 시야가 있는 모든 캐릭터(투척자와 팀원 포함)를 실명시킨다.
 * 가까울수록, 섬광을 더 정면으로 볼수록 길다(AWDCharacter::Blind).
 */
UCLASS()
class MULTIFPS_API AWDFlashProjectile : public AWDProjectile
{
	GENERATED_BODY()

public:
	AWDFlashProjectile();

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", Units = "cm"))
	float FlashRadius = 1500.f;

	/** 바로 옆에서 정면으로 볼 때의 실명 시간. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", Units = "s"))
	float MaxBlindTime = 5.f;

	/** FlashRadius 가장자리에 남는 실명 비율. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float MinDistanceFraction = 0.3f;

	/** 정반대를 볼 때의 실명 비율. 시선에서 60° 이내면 전부. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float LookingAwayFraction = 0.25f;

	/** 이보다 짧은 실명은 적용하지 않는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", Units = "s"))
	float MinBlindTime = 0.5f;

	/** 봇이 폭발음을 듣고 살피러 오는 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", Units = "cm"))
	float NoiseRange = 10000.f;

protected:
	virtual void Detonate() override;
};
