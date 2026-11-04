// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDDeviceWeapon.h"
#include "WDAtlasDevices.generated.h"

class AWDFogZone;
class AWDSmokeProjectile;

/**
 * 연막 잠행(아틀라스 C, 즉시 사용): Duration 동안 자기 연막 안에 있으면 최고 속도 ×MoveSpeedScale이고 발소리가 나지 않는다
 * (AWDCharacter::StartSmokeStealth). 연막 밖에서는 효과가 없다.
 */
UCLASS()
class MULTIFPS_API AWDSmokeStealthDevice : public AWDDeviceWeapon
{
	GENERATED_BODY()

public:
	AWDSmokeStealthDevice();

	virtual void Use(AWDCharacter& User, bool bAuthority) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "0.1", Units = "s"))
	float Duration = 12.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Weapon|Device", meta = (ClampMin = "1", ClampMax = "2"))
	float MoveSpeedScale = 1.2f;
};

/**
 * 연막 투하(아틀라스 E): 키를 누르면 지도가 열리고, 고른 곳(사용자에서 MapRange 안)의 바닥에 SmokeClass 연막이 바로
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

/** 전파 방해기(아틀라스 X): 조준한 바닥(PlaceRange 안)에 방해 지역 AWDFogZone을 놓는다. */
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
