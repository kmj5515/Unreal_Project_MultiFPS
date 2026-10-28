// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WDLoadout.generated.h"

class AWDWeapon;

/**
 * The weapons a character spawns with. Each goes in its own slot (AWDWeapon::Slot); a second weapon for a slot
 * already filled is left out. The game mode hands one to every character it spawns.
 */
UCLASS(BlueprintType)
class MULTIFPS_API UWDLoadout : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loadout")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Loadout")
	TArray<TSubclassOf<AWDWeapon>> Weapons;
};
