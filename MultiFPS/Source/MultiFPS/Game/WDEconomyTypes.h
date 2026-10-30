// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDEconomyTypes.generated.h"

/** 돈을 받은 이유. HUD가 금액 옆에 표시한다. */
UENUM(BlueprintType)
enum class EWDRewardReason : uint8
{
	Kill,
	RoundWon,
	/** 라운드에서 졌다. 연패할수록 더 받는다. */
	RoundLost,
	BombPlanted,
};

/** 구매 메뉴에서 구매·판매가 어떻게 끝났는지. */
UENUM(BlueprintType)
enum class EWDBuyResult : uint8
{
	Bought,
	Sold,
	/** 구매 단계에서만 가능하다. */
	NotBuyPhase,
	NotAlive,
	/** 상점 목록에 없다. */
	NotForSale,
	AlreadyOwned,
	NotEnoughMoney,
	/** 이번 구매 단계에 산 것이 없다. */
	NothingToSell,
};
