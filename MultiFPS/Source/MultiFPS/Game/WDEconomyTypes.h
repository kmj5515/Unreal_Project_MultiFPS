// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDEconomyTypes.generated.h"

/** Why a player was paid; the HUD names it next to the amount. */
UENUM(BlueprintType)
enum class EWDRewardReason : uint8
{
	Kill,
	/** Their team won the round. */
	RoundWon,
	/** Their team lost the round; more after each loss in a row. */
	RoundLost,
	/** Their team planted the bomb. */
	BombPlanted,
};

/** How a purchase or sale in the buy menu went. */
UENUM(BlueprintType)
enum class EWDBuyResult : uint8
{
	Bought,
	Sold,
	/** Only in the buy phase. */
	NotBuyPhase,
	NotAlive,
	/** Not in the weapon catalog. */
	NotForSale,
	AlreadyOwned,
	NotEnoughMoney,
	/** Nothing in the slot was bought this buy phase. */
	NothingToSell,
};
