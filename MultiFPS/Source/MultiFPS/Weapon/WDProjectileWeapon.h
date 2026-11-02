// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDWeapon.h"
#include "WDProjectileWeapon.generated.h"

class AWDProjectile;

/**
 * 서버가 스폰하는 투사체를 쏘는 무기(예: 수류탄 투척). UWDGameplayAbility_LaunchProjectile이 발사한다.
 * 눈 앞에서 조준 방향으로 나가며 무기 산포만큼 퍼진다. 투사체는 블루프린트 하위 클래스(Content/Blueprints/Weapons)에서 정한다.
 */
UCLASS()
class MULTIFPS_API AWDProjectileWeapon : public AWDWeapon
{
	GENERATED_BODY()

public:
	AWDProjectileWeapon();

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile")
	TSubclassOf<AWDProjectile> ProjectileClass;

	/** 발사체가 나가는 속도. 발사자 자신의 속도에 더해진다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile", meta = (ClampMin = "0", Units = "cm/s"))
	float LaunchSpeed = 1500.f;

	/** 조준보다 이만큼 위로 발사해, 지평선을 향해 던져도 호를 그린다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile", meta = (Units = "deg"))
	float LaunchLoftAngle = 0.f;

	/** 우클릭으로 가볍게 던질 때의 속도. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile", meta = (ClampMin = "0", Units = "cm/s"))
	float AltLaunchSpeed = 700.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile", meta = (Units = "deg"))
	float AltLaunchLoftAngle = 10.f;

	/** 발사 후 집어넣거나 다시 쓸 수 있을 때까지의 시간. 던진 뒤의 마무리 동작. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Projectile", meta = (ClampMin = "0", Units = "s"))
	float LaunchRecoveryTime = 0.f;
};
