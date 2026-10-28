// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "WDVehicleShopTypes.generated.h"

class AWDVehiclePawn;

/** One vehicle the shop sells. */
USTRUCT(BlueprintType)
struct FWDVehicleShopItem
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TSubclassOf<AWDVehiclePawn> VehicleClass;

	/** Shown in the shop; the vehicle's own display name when empty. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "0"))
	int32 Price = 0;

	/** Seconds after a purchase before the same team can buy this item again. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "0", Units = "s"))
	float Cooldown = 0.f;

	/** How many of these one team may have at once; 0 for no limit. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "0"))
	int32 MaxPerTeam = 0;

	/** The vehicle appears on a pad of the buyer's team whose type is this tag or one below it. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (Categories = "Vehicle.Pad"))
	FGameplayTag PadType;
};

/**
 * Vehicles for sale. The game mode names the catalog and shares it with clients through the game state; purchases
 * refer to items by index, so server and clients must use the same asset.
 */
UCLASS(BlueprintType, Const)
class MULTIFPS_API UWDVehicleCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	const FWDVehicleShopItem* GetItem(int32 ItemIndex) const { return Items.IsValidIndex(ItemIndex) ? &Items[ItemIndex] : nullptr; }
	int32 GetNumItems() const { return Items.Num(); }

	/** The item's display name, or its vehicle's when it has none. */
	FText GetItemDisplayName(int32 ItemIndex) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TArray<FWDVehicleShopItem> Items;
};

/** What happened to a vehicle purchase. */
UENUM(BlueprintType)
enum class EWDVehiclePurchaseResult : uint8
{
	Purchased,
	/** No match in progress, the buyer has no team or the item does not exist. */
	Unavailable,
	NotEnoughMoney,
	/** The team bought this item too recently. */
	CoolingDown,
	/** The team already has MaxPerTeam of this item. */
	TeamLimitReached,
	/** The team has no pad for the item, or something blocks every one. */
	NoFreePad,
};

/** How many of one catalog item a team has out, and when it can buy the next. */
USTRUCT()
struct FWDVehicleStock
{
	GENERATED_BODY()

	UPROPERTY()
	uint8 Team = 0;

	UPROPERTY()
	int32 ItemIndex = INDEX_NONE;

	/** Bought vehicles of the item the team still has. */
	UPROPERTY()
	int32 ActiveCount = 0;

	/** Server world time the item can be bought again. */
	UPROPERTY()
	double AvailableTime = 0.0;
};
