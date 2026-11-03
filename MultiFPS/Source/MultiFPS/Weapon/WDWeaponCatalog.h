// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WDWeaponCatalog.generated.h"

class AWDWeapon;
class UTexture2D;

/** 구매 메뉴가 제시하는 무기 하나와 가격. */
USTRUCT(BlueprintType)
struct FWDWeaponShopItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop")
	TSubclassOf<AWDWeapon> WeaponClass;

	/** 무료 무기는 0. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "0"))
	int32 Price = 0;
};

/** 구매 메뉴가 제시하는 방어구 하나. 사면 구매자의 방어구가 Armor(UWDAttributeSet::Armor)가 된다. */
USTRUCT(BlueprintType)
struct FWDArmorShopItem
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "1"))
	float Armor = 25.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "0"))
	int32 Price = 0;

	/** 구매 메뉴 버튼 그림(흰 실루엣, 투명 바탕). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Shop")
	TSoftObjectPtr<UTexture2D> Icon;
};

/**
 * 구매 단계에 살 수 있는 것: 슬롯(AWDWeapon::Slot)별 무기(AWDGameMode::BuyWeapon)와 방어구(AWDGameMode::BuyArmor).
 * 게임 모드가 카탈로그를 지정하고, 구매 메뉴를 위해 게임 스테이트로 클라이언트와 공유한다.
 */
UCLASS(BlueprintType, Const)
class MULTIFPS_API UWDWeaponCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	const FWDWeaponShopItem* FindItem(TSubclassOf<AWDWeapon> WeaponClass) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TArray<FWDWeaponShopItem> Items;

	/** 방어구가 가장 적은 것부터 많은 순. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TArray<FWDArmorShopItem> Armors;
};
