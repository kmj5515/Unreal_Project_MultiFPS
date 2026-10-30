// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDExplosion.h"
#include "Weapon/WDProjectile.h"
#include "WDExplosiveProjectile.generated.h"

/**
 * 프래그 수류탄이나 로켓. 터지면 서버가 범위 안 시야에 있는 어빌리티 시스템 보유 대상 모두에게
 * 발사자의 어빌리티 시스템에서 UWDGameplayEffect_Damage로 거리에 따라 줄어드는 피해를 준다.
 */
UCLASS()
class MULTIFPS_API AWDExplosiveProjectile : public AWDProjectile
{
	GENERATED_BODY()

public:
	/** 폭발 중심에서의 피해량. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion", meta = (ClampMin = "0"))
	float ExplosionDamage = 150.f;

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion", meta = (ClampMin = "0", Units = "cm"))
	float ExplosionRadius = 600.f;

	/** 반경 가장자리에 남는 피해 비율. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion", meta = (ClampMin = "0", ClampMax = "1"))
	float MinDamageFraction = 0.1f;

	/** 발사자의 팀원도 피해를 입힌다. 발사자 본인은 항상 입는다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Explosion")
	bool bFriendlyFire = false;

	/** ExplosionRadius에 이 값을 곱한 거리보다 가까운 로컬 플레이어는 화면이 흔들리며, 가까울수록 크다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "0"))
	float ViewShakeRadiusScale = 3.f;

	/** 중심에서 래그돌 같은 느슨한 물리 바디에 주는 속도. 가장자리로 갈수록 줄고 무거울수록 덜 움직인다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float BlastSpeed = 500.f;

	/** 이보다 무거운 바디는 비례해서 속도를 덜 받아, 무거운 것은 던지지 않고 살짝 민다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "1", Units = "kg"))
	float BlastFullSpeedMass = 150.f;

	/** 열린 곳에 있는 살아 있는 캐릭터가 중심에서 밀려나는 속도. 가장자리로 갈수록 줄어든다. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Effects", meta = (ClampMin = "0", Units = "cm/s"))
	float CharacterBlastSpeed = 800.f;

protected:
	virtual void Detonate() override;
	virtual void PlayDetonationEffects(const FVector& Origin) override;

	FWDExplosionParams GetExplosionParams() const;
};
