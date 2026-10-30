// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDDeviceWeapon.h"
#include "WDAgentDevices.generated.h"

class AWDProjectile;
class AWDShieldWall;

/** 이동 중인 방향으로, 서 있으면 앞으로 사용자를 짧게 던진다. */
UCLASS()
class MULTIFPS_API AWDDashDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDDashDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm/s"))
	float DashSpeed = 1800.f;

	/** 대시가 바닥 요철에 걸리지 않도록 더하는 위쪽 속도. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm/s"))
	float DashLift = 250.f;
};

/** Duration 동안 사용자를 빠르게 한다(UWDCharacterMovementComponent::StartSpeedBoost). 즉시 사용. */
UCLASS()
class MULTIFPS_API AWDBoostDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDBoostDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "1"))
	float SpeedScale = 1.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Duration = 4.f;
};

/** 사용자와, Radius 안 시야에 있는 살아 있는 팀원을 치료한다. 방어구도 채울 수 있다. */
UCLASS()
class MULTIFPS_API AWDHealDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDHealDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0"))
	float HealAmount = 60.f;

	/** 이 거리 안이고 시야에 있는 팀원을 함께 치료한다. 0이면 사용자만. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 0.f;

	/** 치료 후 각자 최소한 갖게 되는 방어구. 0이면 건드리지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0"))
	float ArmorAmount = 0.f;

protected:
	/** 서버에서 실행. */
	void Heal(AWDCharacter& Target) const;
};

/** 사용자 앞 바닥에 사용자를 향해 벽(AWDShieldWall)을 Lifetime 동안 세운다. */
UCLASS()
class MULTIFPS_API AWDShieldDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDShieldDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDShieldWall> WallClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float PlaceDistance = 250.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Lifetime = 20.f;
};

/**
 * 사용자 팀의 미니맵에 적을 표시한다(AWDCharacter::Reveal). Radius 안의 적 또는 전부를,
 * 벽 너머까지, 한 번 또는 여러 번 펄스로 보여 준다.
 */
UCLASS()
class MULTIFPS_API AWDScanDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDScanDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	/** 이 거리 안의 적을 찾는다. 0이면 맵 어디든 찾는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 3000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float RevealDuration = 3.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "1"))
	int32 Pulses = 1;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float PulseInterval = 2.f;

protected:
	/** 서버: User 주변 펄스 한 번. */
	void Pulse(AWDCharacter& User) const;

	void OnPulseTimer();

	TWeakObjectPtr<AWDCharacter> PulsingUser;
	int32 PulsesLeft = 0;
	FTimerHandle PulseTimer;
};

/**
 * 사용자가 조준한 곳에 Delay 뒤, SpreadRadius 안에 흩어지게 포탄(ShellClass, 충돌 시 폭발하도록 설정)을 떨어뜨린다.
 * DropHeight 위에서, 지붕이 있으면 그 아래에서 떨어진다.
 */
UCLASS()
class MULTIFPS_API AWDBarrageDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDBarrageDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDProjectile> ShellClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Range = 6000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "1"))
	int32 Shells = 3;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float SpreadRadius = 350.f;

	/** 호출부터 폭발까지의 시간. 아래에 있는 사람이 피할 여유. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Delay = 1.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float DropHeight = 2500.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm/s"))
	float ShellSpeed = 4000.f;

protected:
	/** 서버: Target 위로 포탄을 떨어뜨린다. */
	void DropShells(FVector Target);

	TWeakObjectPtr<AWDCharacter> Caller;
	FTimerHandle DropTimer;
};
