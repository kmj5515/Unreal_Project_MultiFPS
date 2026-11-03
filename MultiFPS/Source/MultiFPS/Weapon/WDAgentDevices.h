// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDDeviceWeapon.h"
#include "WDAgentDevices.generated.h"

class AWDLaunchPad;
class AWDProjectile;
class AWDRevealTrail;
class AWDShieldWall;
class UMaterialInterface;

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

	/** 있으면 지나간 바닥에 흔적을 남긴다(서버). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDRevealTrail> TrailClass;
};

/** 조준한 바닥(PlaceRange 안)에 발판(AWDLaunchPad)을 깐다. */
UCLASS()
class MULTIFPS_API AWDLaunchPadDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDLaunchPadDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	/** 발판이 놓일 바닥. 못 찾으면 false. */
	bool GetPlacement(const AWDCharacter& User, FVector& OutLocation) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDLaunchPad> PadClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float PlaceRange = 800.f;

	/** 0이면 발판 기본 수명. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Lifetime = 15.f;
};

/** 전류 폭주(AWDCharacter::StartSurge). 즉시 사용. */
UCLASS()
class MULTIFPS_API AWDSurgeDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDSurgeDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Duration = 8.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "1"))
	float MoveSpeedScale = 1.15f;

	/** 재장전 시간 배율. 작을수록 빠르다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0.1", ClampMax = "1"))
	float ReloadTimeScale = 0.6f;

	/** 폭주 중 처치마다 늘어나는 시간. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float KillExtension = 3.f;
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

/**
 * 치료. TargetRange가 0이면 사용자와 Radius 안 시야에 있는 살아 있는 팀원을 치료한다(방어구도 채울 수 있다).
 * TargetRange가 있으면 좌클릭은 조준한 팀원(다쳤을 때만, 가득 차면 충전을 쓰지 않음), 우클릭은 자기 자신을 SelfHealAmount만큼 치료한다.
 * 체력은 HealTime에 걸쳐 오른다(0이면 즉시). 방어구는 즉시.
 */
UCLASS()
class MULTIFPS_API AWDHealDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDHealDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;
	virtual bool CanUseAlternate(const AWDCharacter& User) const override;
	virtual void UseAlternate(AWDCharacter& User, bool bAuthority) override;

	/** 조준선(TargetConeAngle 안)에 있고 TargetRange 안이며 보이는 팀원. 가장 조준선에 가까운 하나. 체력이 가득해도 고른다(누구에게 쓸지 보이게). */
	AWDCharacter* FindTarget(const AWDCharacter& User) const;

	virtual bool UsesAimTarget() const override { return TargetRange > 0.f; }
	virtual AWDCharacter* FindAimTarget(const AWDCharacter& User) const override { return FindTarget(User); }
	virtual FText GetAimTargetDetail(const AWDCharacter& Target) const override;

	/** 0보다 크면 좌클릭은 조준한 팀원 치료. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float TargetRange = 0.f;

	/** 조준선에서 이 각도 안이면 조준한 것으로 본다. 멀수록 몸이 작아 보이므로 넉넉하게. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "deg"))
	float TargetConeAngle = 6.f;

	/** 0보다 크면 우클릭으로 자기 치유. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0"))
	float SelfHealAmount = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0"))
	float HealAmount = 60.f;

	/** 치료량이 다 들어가기까지의 시간. 0이면 즉시. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float HealTime = 4.f;

	/** 이 거리 안이고 시야에 있는 팀원을 함께 치료한다. 0이면 사용자만. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Radius = 0.f;

	/** 치료 후 각자 최소한 갖게 되는 방어구. 0이면 건드리지 않는다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0"))
	float ArmorAmount = 0.f;

protected:
	/** 서버에서 실행. */
	void Heal(AWDCharacter& Target, float Amount) const;
};

/**
 * 벽(AWDShieldWall)을 Lifetime 동안 세운다. PlaceRange가 0이면 사용자 앞 PlaceDistance 바닥에 사용자를 향해,
 * 있으면 조준한 바닥에 세운다: 들고 있는 동안 소유 클라이언트에 미리보기가 따라다니고 우클릭으로 90도 돌린다.
 */
UCLASS()
class MULTIFPS_API AWDShieldDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDShieldDevice();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetEquipped(bool bEquipped) override;
	virtual bool HandleAltInput(AWDCharacter& User) override;
	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	/** 벽이 설 바닥 위치와 방향. 조준해 세우는 장치에서 바닥을 못 찾으면 false. */
	bool GetPlacement(const AWDCharacter& User, FVector& OutLocation, FRotator& OutRotation) const;

	/** 0보다 크면 이 거리 안에서 조준한 바닥에 세운다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float PlaceRange = 0.f;

	/** 미리보기 재질. 반투명을 권장. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TObjectPtr<UMaterialInterface> PreviewMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDShieldWall> WallClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float PlaceDistance = 250.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float Lifetime = 20.f;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION(Server, Reliable)
	void ServerSetRotated(bool bInRotated);

	void DestroyPreview();

	/** 기본은 벽이 시선을 가로지르고, 돌리면 시선을 따라 선다. 서버는 소유 클라이언트에게 받는다. */
	UPROPERTY(Replicated)
	bool bRotated = false;

	UPROPERTY(Transient)
	TObjectPtr<AWDShieldWall> Preview;
};

/** 조준한 죽은 팀원을 시전(CastTime) 뒤 그 자리에 되살린다(AWDGameMode::Revive). 시전을 시작할 때 고른 시체에 붙는다. 대개 궁극기. */
UCLASS()
class MULTIFPS_API AWDReviveDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDReviveDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;
	virtual void BeginCast(AWDCharacter& User) override;
	virtual bool CanFinishCast(const AWDCharacter& User, bool bAlternate) const override;
	virtual bool UsesAimTarget() const override { return true; }
	virtual AWDCharacter* FindAimTarget(const AWDCharacter& User) const override { return FindTarget(User); }

	/** Range 안, 조준선에서 TargetConeAngle 안의 보이는 팀원 시체 중 조준선에 가장 가까운 것. 이미 되살린 시체는 제외. */
	AWDCharacter* FindTarget(const AWDCharacter& User) const;

protected:
	/** 아직 되살릴 수 있는 시체인지(죽었고 플레이어가 붙어 있음). */
	static bool IsRevivable(const AWDCharacter* Body);

	/** BeginCast가 고른 시체. */
	TWeakObjectPtr<AWDCharacter> CastTarget;

public:

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Range = 1000.f;

	/** 쓰러진 몸은 낮게 깔려 있으니 넉넉하게. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "deg"))
	float TargetConeAngle = 12.f;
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
