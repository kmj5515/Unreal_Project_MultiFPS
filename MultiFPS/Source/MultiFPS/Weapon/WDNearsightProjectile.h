// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDFlashProjectile.h"
#include "WDNearsightProjectile.generated.h"

/**
 * 가림 구체(아틀라스 Q). 섬광처럼 던지고 터지지만(봇도 섬광처럼 던진다) 실명 대신 NearsightRadius 안에서 직선 시야가
 * 있는 적의 시야를 NearsightTime 동안 좁힌다(AWDCharacter::Nearsight). 바라보는 방향과 상관없고 던진 팀은 안전하다.
 */
UCLASS()
class MULTIFPS_API AWDNearsightProjectile : public AWDFlashProjectile
{
	GENERATED_BODY()

public:
	AWDNearsightProjectile();

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight", meta = (ClampMin = "0", Units = "cm"))
	float NearsightRadius = 700.f;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Nearsight", meta = (ClampMin = "0", Units = "s"))
	float NearsightTime = 4.f;

protected:
	virtual void Detonate() override;
};
