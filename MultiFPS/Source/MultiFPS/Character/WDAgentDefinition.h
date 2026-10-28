// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Weapon/WDWeapon.h"
#include "WDAgentDefinition.generated.h"

/** One of an agent's abilities: a weapon carried in an ability slot whose magazine counts the charges. */
USTRUCT(BlueprintType)
struct FWDAgentAbility
{
	GENERATED_BODY()

	/** Used from its slot (AWDWeapon::Slot, one of the ability slots). Its MagazineSize is the most charges carried. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ability")
	TSubclassOf<AWDWeapon> WeaponClass;

	/** Charges every living agent has at least of when a round starts. Abilities are never bought. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0"))
	int32 ChargesPerRound = 1;
};

/**
 * A playable agent: a name and the abilities carried in the ability slots. Each round tops the charges up to
 * ChargesPerRound; charges left over carry into the next round, through death too. The game mode gives every
 * soldier its player's agent (AWDPlayerState::GetAgent).
 */
UCLASS(BlueprintType)
class MULTIFPS_API UWDAgentDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	FText DisplayName;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	TArray<FWDAgentAbility> Abilities;

	/** The ability carried in Slot; null when the agent has none there. */
	const FWDAgentAbility* FindAbility(EWDWeaponSlot Slot) const;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
