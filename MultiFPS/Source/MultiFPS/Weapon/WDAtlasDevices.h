// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDDeviceWeapon.h"
#include "WDAtlasDevices.generated.h"

class AWDFogZone;
class AWDSmokeProjectile;
class UParticleSystem;
class USoundBase;

/**
 * 안개 걸음(아틀라스 C): 내 연막 안에 서서 조준선 가까이 보이는 다른 내 연막을 겨누고, 시전(CastTime) 뒤 그
 * 연막 바닥으로 순간이동한다. 시전을 시작할 때 고른 연막에 붙고, 끝날 때 그 연막이 남아 있어야 한다.
 * 시전 중과 도착 때 양쪽 자리에서 효과 · 소리가 나서 상대도 알 수 있다. 이동은 서버가 하고 클라이언트는 보정받는다.
 */
UCLASS()
class MULTIFPS_API AWDFogStepDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDFogStepDevice();

	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;
	virtual void BeginCast(AWDCharacter& User) override;
	virtual bool CanFinishCast(const AWDCharacter& User, bool bAlternate) const override;

	/** 지금 쓰면 갈 연막. 사용자가 자기 연막 안에 있어야 하고, Range 안 · 조준선에서 TargetConeAngle 안의 다른 자기 연막 중 조준선에 가장 가까운 것. */
	AWDSmokeProjectile* FindDestination(const AWDCharacter& User) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float Range = 4000.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "deg"))
	float TargetConeAngle = 10.f;

	/** 시전을 시작할 때 출발 · 도착 자리에 나는 효과와 소리. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TObjectPtr<UParticleSystem> StepEffect;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TObjectPtr<USoundBase> StepSound;

private:
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastStepEffects(FVector_NetQuantize From, FVector_NetQuantize To);

	/** 연막 바닥에서 캐릭터가 설 자리. */
	bool FindLanding(const AWDCharacter& User, const AWDSmokeProjectile& Cloud, FVector& OutLocation) const;

	TWeakObjectPtr<AWDSmokeProjectile> CastDestination;
};

/**
 * 안개 구체(아틀라스 E): 키를 누르면 지도가 열리고, 고른 곳(사용자에서 MapRange 안)의 바닥에 SmokeClass 연막이 바로
 * 퍼진다. 라운드마다 무료 충전만 쓰고 재충전은 없다(요원 데이터).
 */
UCLASS()
class MULTIFPS_API AWDFogOrbDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	virtual bool UsesMapTarget() const override { return true; }
	virtual float GetMapTargetRange() const override { return MapRange; }
	virtual bool UseAtMapTarget(AWDCharacter& User, const FVector2D& Target) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDSmokeProjectile> SmokeClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float MapRange = 6000.f;
};

/** 짙은 안개(아틀라스 X): 조준한 바닥(PlaceRange 안)에 AWDFogZone을 편다. */
UCLASS()
class MULTIFPS_API AWDFogZoneDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	virtual bool CanUse(const AWDCharacter& User) const override;
	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	/** 안개가 깔릴 바닥. 못 찾으면 false. */
	bool GetPlacement(const AWDCharacter& User, FVector& OutLocation) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device")
	TSubclassOf<AWDFogZone> ZoneClass;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0", Units = "cm"))
	float PlaceRange = 3000.f;
};
