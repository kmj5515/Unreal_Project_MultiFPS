// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WDWeaponCatalog.generated.h"

class AWDWeapon;

/** One weapon the buy menu offers, with what it costs. */
USTRUCT(BlueprintType)
struct FWDWeaponShopItem
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TSubclassOf<AWDWeapon> WeaponClass;

	/** 0 for free weapons. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "0"))
	int32 Price = 0;
};

/** One armor the buy menu offers. Buying it sets the buyer's armor to Armor (UWDAttributeSet::Armor). */
USTRUCT(BlueprintType)
struct FWDArmorShopItem
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "1"))
	float Armor = 25.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "0"))
	int32 Price = 0;
};

/**
 * What players can buy in the buy phase: weapons (AWDGameMode::BuyWeapon), each in its slot (AWDWeapon::Slot), and
 * armor (AWDGameMode::BuyArmor). The game mode names the catalog and shares it with clients through the game state
 * for the buy menu.
 */
UCLASS(BlueprintType, Const)
class MULTIFPS_API UWDWeaponCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	const FWDWeaponShopItem* FindItem(TSubclassOf<AWDWeapon> WeaponClass) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TArray<FWDWeaponShopItem> Items;

	/** From the least armor to the most. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TArray<FWDArmorShopItem> Armors;
};
