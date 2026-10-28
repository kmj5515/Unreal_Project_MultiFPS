// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameFramework/SaveGame.h"
#include "WDWeaponCatalog.generated.h"

class AWDWeapon;

/** One weapon the loadout screen offers, with what it costs at each spawn. */
USTRUCT(BlueprintType)
struct FWDWeaponShopItem
{
	GENERATED_BODY()

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TSubclassOf<AWDWeapon> WeaponClass;

	/** Paid every time the player spawns with it; 0 for free weapons. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "0"))
	int32 Price = 0;

	/** The player level that makes it available in the loadout; 1 for everyone. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop", meta = (ClampMin = "1"))
	int32 UnlockLevel = 1;
};

/**
 * Weapons players can pick for their loadout. A loadout is a weapon per slot (AWDWeapon::Slot); its price is paid
 * at each spawn, so what a player carries is lost with them when they die. The game mode names the catalog and
 * shares it with clients through the game state for the loadout screen.
 */
UCLASS(BlueprintType, Const)
class MULTIFPS_API UWDWeaponCatalog : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	const FWDWeaponShopItem* FindItem(TSubclassOf<AWDWeapon> WeaponClass) const;

	/**
	 * Price of Weapons, or INDEX_NONE when one is not for sale or two share a slot. The server spawns a player
	 * only with a loadout this accepts.
	 */
	int32 GetLoadoutPrice(TConstArrayView<TSubclassOf<AWDWeapon>> Weapons) const;

	/** Whether a player of Level has unlocked every weapon of Weapons; false for one not in the catalog. */
	bool AreUnlocked(TConstArrayView<TSubclassOf<AWDWeapon>> Weapons, int32 Level) const;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Shop")
	TArray<FWDWeaponShopItem> Items;
};

/** A loadout kept on the player's machine, by weapon class so it survives changes to the catalog's order. */
USTRUCT()
struct FWDSavedLoadout
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<TSoftClassPtr<AWDWeapon>> Weapons;
};

/**
 * The local player's loadouts: the one picked last, sent to the server on joining, and a few presets. Saved per
 * machine, not per account.
 */
UCLASS()
class MULTIFPS_API UWDLoadoutSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	static constexpr int32 NumPresets = 3;

	/** The saved loadouts, or a new empty save when there is none yet. */
	static UWDLoadoutSaveGame* Load();
	void Save();

	static FWDSavedLoadout ToSaved(TConstArrayView<TSubclassOf<AWDWeapon>> Weapons);
	/** Loads the weapon classes; ones that no longer exist are left out. */
	static TArray<TSubclassOf<AWDWeapon>> FromSaved(const FWDSavedLoadout& Saved);

	UPROPERTY()
	FWDSavedLoadout LastLoadout;

	UPROPERTY()
	TArray<FWDSavedLoadout> Presets;
};
