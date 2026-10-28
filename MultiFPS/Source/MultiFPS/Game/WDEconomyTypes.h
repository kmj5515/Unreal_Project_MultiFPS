// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDEconomyTypes.generated.h"

/** Why a player was paid; the HUD names it next to the amount. */
UENUM(BlueprintType)
enum class EWDRewardReason : uint8
{
	Kill,
	Revive,
	/** Paid every score tick to each player of the team holding the active zone while they are inside it. */
	ZoneHold,
};
