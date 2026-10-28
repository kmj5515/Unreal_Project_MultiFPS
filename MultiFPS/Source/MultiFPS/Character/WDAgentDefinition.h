// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Weapon/WDWeapon.h"
#include "WDAgentDefinition.generated.h"

class UTexture2D;

/** What an agent is for in a team. */
UENUM(BlueprintType)
enum class EWDAgentRole : uint8
{
	/** First through the door: moves fast and fights up close. */
	Entry,
	/** Finds the enemy before the team walks into them. */
	Recon,
	/** Cuts the map up with smoke and flashes for the team to take ground. */
	Strategist,
	/** Holds ground and keeps the team standing. */
	Guardian,
};

/** One of an agent's abilities: a weapon carried in an ability slot whose magazine counts the charges. */
USTRUCT(BlueprintType)
struct FWDAgentAbility
{
	GENERATED_BODY()

	/** Used from its slot (AWDWeapon::Slot, one of the ability slots). Its MagazineSize is the most charges carried. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability")
	TSubclassOf<AWDWeapon> WeaponClass;

	/** Charges every living agent has at least of when a round starts. Abilities are never bought. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0"))
	int32 ChargesPerRound = 1;

	/** Seconds for a spent charge to come back during the round, up to ChargesPerRound. 0 waits for the next round. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0", Units = "s"))
	float RechargeTime = 0.f;

	/**
	 * Ultimate points it takes (AWDPlayerState::GetUltimatePoints): the ability charges when the player has this
	 * many, rather than each round, and using it spends them all. 0 for an ordinary ability.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ability", meta = (ClampMin = "0"))
	int32 UltimateCost = 0;
};

/**
 * A playable agent: a name, a role and the abilities carried in the ability slots. Each round tops the charges up
 * to ChargesPerRound; charges left over carry into the next round, through death too. The ultimate charges from
 * ultimate points instead. The game mode gives every soldier its player's agent (AWDPlayerState::GetAgent).
 */
UCLASS(BlueprintType)
class MULTIFPS_API UWDAgentDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	FText DisplayName;

	/** A line on how the agent plays, for the agent select screen. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	FText Description;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	EWDAgentRole Role = EWDAgentRole::Strategist;

	/** Square picture for the agent select screen and the scoreboard. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	TSoftObjectPtr<UTexture2D> Portrait;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Agent")
	TArray<FWDAgentAbility> Abilities;

	/** The ability carried in Slot; null when the agent has none there. */
	const FWDAgentAbility* FindAbility(EWDWeaponSlot Slot) const;

	/** The ultimate's points to charge; 0 without one. */
	int32 GetUltimateCost() const;

	static FText GetRoleName(EWDAgentRole Role);

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
};
