// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Chaos/ChaosEngineInterface.h"
#include "Engine/DeveloperSettings.h"
#include "WDSurfaceSettings.generated.h"

class UPhysicalMaterial;

/**
 * 표면 종류. 이름은 DefaultEngine.ini [/Script/Engine.PhysicsSettings] PhysicalSurfaces와 같게 둔다.
 * 맵의 재질은 물리 재질(/Game/Physics/PM_*, Tools/Physics/make_physical_materials.py)로 이 중 하나가 된다.
 */
namespace WDSurfaces
{
	constexpr EPhysicalSurface Concrete = SurfaceType1;
	constexpr EPhysicalSurface Plaster = SurfaceType2;
	constexpr EPhysicalSurface Wood = SurfaceType3;
	constexpr EPhysicalSurface Metal = SurfaceType4;
	constexpr EPhysicalSurface Sandbag = SurfaceType5;
	constexpr EPhysicalSurface Dirt = SurfaceType6;
}

/** 표면 하나가 게임에 주는 성질. */
USTRUCT(BlueprintType)
struct FWDSurfaceInfo
{
	GENERATED_BODY()

	/**
	 * 탄이 뚫을 때 실제 두께에 곱하는 값. 1이면 콘크리트와 같고, 0.5면 같은 두께의 절반만큼만 관통력을 쓴다.
	 * 관통 가능 여부와 남는 피해가 모두 이 값을 곱한 두께로 정해진다(WDWeaponHits).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Surface", meta = (ClampMin = "0.05"))
	float PenetrationScale = 1.f;
};

/**
 * 표면 종류별 성질. 프로젝트 세팅 > Game > MultiFPS Surfaces에 있고 DefaultGame.ini에 저장된다.
 * 목록에 없는 표면(물리 재질이 없는 것 포함)은 Default 값을 쓴다.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MultiFPS Surfaces"))
class MULTIFPS_API UWDSurfaceSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UWDSurfaceSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** 물리 재질이 없거나 Surfaces에 없는 표면. */
	UPROPERTY(Config, EditAnywhere, Category = "Surfaces")
	FWDSurfaceInfo Default;

	UPROPERTY(Config, EditAnywhere, Category = "Surfaces")
	TMap<TEnumAsByte<EPhysicalSurface>, FWDSurfaceInfo> Surfaces;

	/** Material(없으면 Default)의 표면 성질. */
	static const FWDSurfaceInfo& GetInfo(const UPhysicalMaterial* Material);

#if WITH_EDITOR
	/**
	 * 에디터 도구용(Tools/Physics/make_physical_materials.py): Material의 표면 종류를 SurfaceType<SurfaceIndex>로 둔다.
	 * 파이썬에는 이름 붙인 표면이 숨김 열거 값이라 직접 넣을 수 없다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Surfaces")
	static void SetSurfaceType(UPhysicalMaterial* Material, int32 SurfaceIndex);
#endif
};
