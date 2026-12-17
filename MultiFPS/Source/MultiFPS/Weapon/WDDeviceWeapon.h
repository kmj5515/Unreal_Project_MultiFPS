// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayAbilitySpecHandle.h"
#include "Weapon/WDWeapon.h"
#include "WDDeviceWeapon.generated.h"

class AWDCharacter;
class AWDDeviceWeapon;
class UAudioComponent;
class UStaticMeshComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnDeviceAimTargetChanged, AWDDeviceWeapon* /*Device*/);

/**
 * 발사 대신 사용하는 즉시 효과를 내는 요원 능력(대시, 치료, 방어벽, 스캔 등). UWDGameplayAbility_UseDevice가 사용하며,
 * 탄창이 충전 횟수를 센다. 하위 클래스는 Use에서 동작하고, 슬롯 · 이름 · 수치는
 * 블루프린트 하위 클래스(Content/Blueprints/Abilities)에서 정한다.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDDeviceWeapon : public AWDWeapon
{
	GENERATED_BODY()

public:
	AWDDeviceWeapon();

	/** User가 지금 쓸 수 있는지. 소유 클라이언트와 서버에서 각각 확인한다. */
	virtual bool CanUse(const AWDCharacter& User) const { return true; }

	/**
	 * 충전을 소모한 뒤 실제 효과를 낸다. 소유 클라이언트에서는 bAuthority false로 호출해 자기 이동처럼
	 * 예측 가능한 것을 바로 보여 주고, 서버에서는 bAuthority true로 호출한다.
	 * 리슨 서버의 자기 플레이어는 뒤의 호출만 받는다.
	 */
	virtual void Use(AWDCharacter& User, bool bAuthority) {}

	/**
	 * 키를 누르면 꺼내지 않고 지도를 열어, 플레이어가 고른 지점에 쓴다(AWDPlayerController::ServerUseMapTarget).
	 * 봇은 지점을 정해 서버에서 바로 UseAtMapTarget을 부른다.
	 */
	virtual bool UsesMapTarget() const { return false; }

	/** 지도에서 고를 수 있는 사용자 둘레 거리(수평). 0이면 제한 없음. */
	virtual float GetMapTargetRange() const { return 0.f; }

	/** 서버: 지도에서 고른 월드 XY에 쓰고 충전 하나를 쓴다. 쓸 수 없으면 false. */
	virtual bool UseAtMapTarget(AWDCharacter& User, const FVector2D& Target) { return false; }

	/** 우클릭 사용(UWDGameplayAbility_UseDeviceAlt). 쓰는 장치는 AltFireAbility를 정하고 둘 다 덮어쓴다. */
	virtual bool CanUseAlternate(const AWDCharacter& User) const { return false; }
	virtual void UseAlternate(AWDCharacter& User, bool bAuthority) {}

	/**
	 * 조준으로 대상을 고르는 장치(조준 치유 · 부활)가 덮어쓴다: 지금 쓰면 효과를 받을 캐릭터, 없으면 null.
	 * 소유 클라이언트가 들고 있는 동안 AimTargetCheckInterval마다 물어 대상을 표시한다(GetShownAimTarget).
	 */
	virtual AWDCharacter* FindAimTarget(const AWDCharacter& User) const { return nullptr; }
	virtual bool UsesAimTarget() const { return false; }

	/** 대상 표시에 덧붙일 짧은 정보(예: 남은 체력). 비어 있으면 이름만. */
	virtual FText GetAimTargetDetail(const AWDCharacter& Target) const { return FText::GetEmpty(); }

	/** 소유 클라이언트가 들고 있는 동안 표시 중인 대상. */
	AWDCharacter* GetShownAimTarget() const { return ShownAimTarget.Get(); }

	/** 표시 대상이 바뀌었다. 소유 클라이언트에서만. */
	FWDOnDeviceAimTargetChanged OnAimTargetChanged;

	virtual void SetEquipped(bool bEquipped) override;

	/** 시전 시작(CastTime). 시전 동안 대상을 붙잡아 두는 장치가 덮어쓴다. 소유 클라이언트와 서버에서 각각. */
	virtual void BeginCast(AWDCharacter& User) {}

	/** 시전이 끝났을 때 아직 쓸 수 있는지. 아니면 충전을 쓰지 않고 끝난다. */
	virtual bool CanFinishCast(const AWDCharacter& User, bool bAlternate) const { return bAlternate ? CanUseAlternate(User) : CanUse(User); }

	/**
	 * 0보다 크면 이만큼 시전한 뒤 쓴다. 충전은 끝날 때 쓰고, 그동안 무기를 바꾸거나 쏘지 못하며
	 * CastMoveSpeedScale로 느려진다. 죽으면 취소된다. 조준을 떼거나 맞아도 이어진다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float CastTime = 0.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", ClampMax = "1"))
	float CastMoveSpeedScale = 0.4f;

	/** 시전 동안 사용자에게 붙어 나는 소리(제세동기 충전 등). 사용 순간의 소리는 FireSound. */
	UPROPERTY(EditDefaultsOnly, Category = "Weapon|Device")
	TObjectPtr<USoundBase> CastSound;

	/** 시전 소리를 켜거나 끈다. 소유 클라이언트와 서버가 각각 부르고, 서버가 다른 머신에 알린다. */
	void SetCastSoundPlaying(bool bPlaying);

	/** 사용 후 집어넣거나 다시 쓸 수 있을 때까지의 시간. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "s"))
	float UseRecoveryTime = 0.3f;

	/**
	 * 키를 누르는 즉시 사용하고 손에 들지 않는다. 들고 있던 무기가 유지된다(AWDCharacter::UseDeviceAtOnce).
	 * 조준이 필요 없는 속도 증가나 대시 같은 것.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	bool bUseAtOnce = false;

protected:
	/** 서버: 즉시 사용형은 존재하는 동안 소유자에게 사용 어빌리티(UWDGameplayAbility_UseDeviceAtOnce)를 준다. */
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual UStaticMeshComponent* GetFirstPersonHeldMesh() const override { return FirstPersonDeviceMesh; }

	/** 서버 조준이 User의 눈에서 Range 안에 세계와 만나는 지점, 없으면 Range만큼 간 지점에서 약간 띄운 곳. */
	FVector TraceAim(const AWDCharacter& User, float Range) const;

	/** 손에 든 장치. 임시 모양이며 무기 스켈레탈 메시는 비워 두고 여기에 붙인다. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> FirstPersonDeviceMesh;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> ThirdPersonDeviceMesh;

	/** 서버: BeginPlay가 준 어빌리티. EndPlay에서 회수한다. */
	FGameplayAbilitySpecHandle AtOnceAbility;

private:
	void UpdateAimTarget();
	void SetShownAimTarget(AWDCharacter* Target);

	UFUNCTION(NetMulticast, Unreliable)
	void MulticastCastSound(bool bPlaying);
	void PlayCastSound(bool bPlaying);

	TWeakObjectPtr<AWDCharacter> ShownAimTarget;
	TWeakObjectPtr<UAudioComponent> CastAudio;
	FTimerHandle AimTargetTimer;
};
