// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WDLoadout.generated.h"

class AWDWeapon;

/**
 * 캐릭터가 스폰 때 갖는 무기. 각각 자기 슬롯(AWDWeapon::Slot)에 들어가며, 이미 찬 슬롯의 두 번째 무기는 제외한다.
 * 게임 모드가 스폰하는 모든 캐릭터에게 하나씩 준다.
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
