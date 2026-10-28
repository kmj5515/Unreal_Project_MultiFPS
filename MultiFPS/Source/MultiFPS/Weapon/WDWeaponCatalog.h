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

/**
 * Weapons players can buy in the buy phase (AWDGameMode::BuyWeapon), each in its slot (AWDWeapon::Slot). The game
 * mode names the catalog and shares it with clients through the game state for the buy menu.
 */
UCLASS(BlueprintType, Const)
class MULTIFPS_API UWDWeaponCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	const FWDWeaponShopItem* FindItem(TSubclassOf<AWDWeapon> WeaponClass) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TArray<FWDWeaponShopItem> Items;
};
