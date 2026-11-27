#pragma once

#include "CoreMinimal.h"
#include "Chaos/ChaosEngineInterface.h"
#include "Engine/DeveloperSettings.h"
#include "WDSurfaceSettings.generated.h"

class UPhysicalMaterial;

/** 표면 하나가 탄에 주는 성질. */
USTRUCT(BlueprintType)
struct FWDSurfaceInfo
{
	GENERATED_BODY()

	/**
	 * 탄이 뚫을 때 실제 두께에 곱하는 값. 1이면 기준 재질(보통 콘크리트)과 같고, 0.5면 같은 두께의 절반만큼만 관통력을 쓴다.
	 * 관통 가능 여부와 남는 피해가 모두 이 값을 곱한 두께로 정해진다(WDPenetration).
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Surface", meta = (ClampMin = "0.05"))
	float PenetrationScale = 1.f;
};

/**
 * 표면 종류(물리 재질의 SurfaceType)별 성질. 프로젝트 세팅 > Game > Hit Registration Surfaces에 있고
 * 프로젝트의 DefaultGame.ini에 저장된다. 표면 이름과 값은 프로젝트가 정한다. 목록에 없는 표면(물리 재질이 없는 것 포함)은 Default.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Hit Registration Surfaces"))
class WDHITREGISTRATION_API UWDSurfaceSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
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
	 * 에디터 도구용(파이썬 등): Material의 표면 종류를 SurfaceType<SurfaceIndex>로 둔다.
	 * 파이썬에는 이름 붙인 표면이 숨김 열거 값이라 직접 넣을 수 없다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Surfaces")
	static void SetSurfaceType(UPhysicalMaterial* Material, int32 SurfaceIndex);
#endif
};
