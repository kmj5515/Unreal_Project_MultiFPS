// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "GenericTeamAgentInterface.h"
#include "Progression/WDProgressionTypes.h"
#include "WDPlayerState.generated.h"

class UAbilitySystemComponent;
class UWDAgentDefinition;
class UWDAttributeSet;
class UWDEquipmentComponent;
enum class EWDWeaponSlot : uint8;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FWDOnTeamChanged, AWDPlayerState*, PlayerState, FGenericTeamId, NewTeamId);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnPlayerInfoChanged, AWDPlayerState* /*PlayerState*/);

/**
 * Owns the player's AbilitySystemComponent so abilities and attributes survive pawn death and respawn.
 */
UCLASS()
class MULTIFPS_API AWDPlayerState : public APlayerState, public IAbilitySystemInterface, public IGenericTeamAgentInterface
{
	GENERATED_BODY()

public:
	AWDPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;
	virtual void OnRep_PlayerName() override;

	// IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	// IGenericTeamAgentInterface
	virtual void SetGenericTeamId(const FGenericTeamId& NewTeamId) override;
	virtual FGenericTeamId GetGenericTeamId() const override { return TeamId; }

	UWDAttributeSet* GetAttributeSet() const { return AttributeSet; }

	UFUNCTION(BlueprintPure, Category = "Team")
	int32 GetTeamIndex() const { return TeamId == FGenericTeamId::NoTeam ? INDEX_NONE : TeamId.GetId(); }

	UPROPERTY(BlueprintAssignable, Category = "Team")
	FWDOnTeamChanged OnTeamChanged;

	/** Server: refills health for a new round. Armor stays. */
	void ResetVitals();

	/** Server: sets armor to Amount, out of MaxAmount: the armor bought. */
	void SetArmor(float Amount, float MaxAmount);
	float GetArmor() const;
	float GetMaxArmor() const;

	/**
	 * Server: the catalog's Armors[Index] was bought this buy phase over the armor there was, which selling it gives
	 * back (UndoArmorPurchase). INDEX_NONE once it can no longer be sold.
	 */
	void SetArmorPurchase(int32 Index, float ArmorBefore = 0.f, float MaxArmorBefore = 0.f);
	/** The catalog armor bought this buy phase, INDEX_NONE for none. Known to the owner. */
	int32 GetPurchasedArmorIndex() const { return PurchasedArmorIndex; }
	/** Server: gives back the armor there was before the purchase this buy phase, which is then over. */
	void UndoArmorPurchase();

	/** The armor bought this buy phase changed. Fires on the server and the owning client. */
	FWDOnPlayerInfoChanged OnArmorPurchaseChanged;

	/** Whether the player has a living soldier. Known to everyone, unlike the soldier, who may be out of reach. */
	bool IsAlive() const { return bAlive; }
	/** Server: the player's soldier spawned (true) or died (false). */
	void SetAlive(bool bNewAlive);

	/** IsAlive changed. Fires on every machine. */
	FWDOnPlayerInfoChanged OnAliveChanged;

	/** The name, kills, deaths or assists changed. Fires on every machine. */
	FWDOnPlayerInfoChanged OnInfoChanged;

	/** Server: match stats. Not carried over by seamless travel. */
	void AddKill(bool bHeadshot = false);
	void AddDeath();
	void AddAssist();

	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetKills() const { return Kills; }

	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetDeaths() const { return Deaths; }

	/** Kills of someone else's that the player had hurt the victim for. */
	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetAssists() const { return Assists; }

	/** Kills whose last hit was a headshot. */
	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetHeadshotKills() const { return HeadshotKills; }

	/** Server: the experience the owning player's profile had on joining (UWDProfileSubsystem). */
	void SetProfileExperience(int32 Experience);

	/** Server: adds what the player earned; the level follows the experience. */
	void AddMatchProgress(const FWDMatchProgress& Gained);

	/** This match's experience and counts so far. Only known to the server and the owning player. */
	const FWDMatchProgress& GetMatchProgress() const { return MatchProgress; }

	/** From the profile's experience and this match's. Known to everyone. */
	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetPlayerLevel() const { return PlayerLevel; }

	/** Server: the profile's experience and this match's. */
	int32 GetTotalExperience() const { return ProfileExperience + MatchProgress.Experience; }

	/** Server: sets the balance, never below 0. The game mode decides the amounts and the cap. */
	void SetMoney(int32 NewMoney);

	/** Server: takes Cost from the balance if the player can afford it. */
	bool TrySpendMoney(int32 Cost);

	/** Known to everyone, for the scoreboard, which shows only teammates'. */
	UFUNCTION(BlueprintPure, Category = "Economy")
	int32 GetMoney() const { return Money; }

	/** The balance changed. Fires on every machine. */
	FWDOnPlayerInfoChanged OnMoneyChanged;

	/** Points toward the agent's ultimate (FWDAgentAbility::UltimateCost), from kills, deaths and the bomb. Everyone sees them. */
	int32 GetUltimatePoints() const { return UltimatePoints; }
	/** Server: the game mode decides the amounts and the cap. */
	void SetUltimatePoints(int32 Points);

	/** The ultimate points changed. Fires on every machine. */
	FWDOnPlayerInfoChanged OnUltimatePointsChanged;

	/** The agent this player plays; null until they choose one or the game mode picks one. Known to everyone. */
	const UWDAgentDefinition* GetAgent() const { return Agent; }
	/** Server. */
	void SetAgent(const UWDAgentDefinition* NewAgent);

	/** Server: the ability charges a soldier of this player had when it died, for the next one. 0 for slots without. */
	int32 GetSavedAbilityCharges(EWDWeaponSlot Slot) const;
	/** Server: keeps the charges of the abilities Equipment carries. */
	void SaveAbilityCharges(const UWDEquipmentComponent& Equipment);
	/** Server: forgets all charges, for a new half. */
	void ResetAbilityCharges() { SavedAbilityCharges.Reset(); }

	/** Server: world time of the player's last team change of their own, for the game mode's cooldown; negative before any. */
	void SetTeamChangeTime(double Time) { TeamChangeTime = Time; }
	double GetTeamChangeTime() const { return TeamChangeTime; }

protected:
	UFUNCTION()
	void OnRep_TeamId(FGenericTeamId OldTeamId);

	UFUNCTION()
	void OnRep_Stats();

	UPROPERTY(VisibleAnywhere, Category = "Abilities")
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY()
	TObjectPtr<UWDAttributeSet> AttributeSet;

	UPROPERTY(ReplicatedUsing = OnRep_TeamId)
	FGenericTeamId TeamId = FGenericTeamId::NoTeam;

	UPROPERTY(ReplicatedUsing = OnRep_Stats)
	int32 Kills = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Stats)
	int32 Deaths = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Stats)
	int32 Assists = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Stats)
	int32 HeadshotKills = 0;

	UFUNCTION()
	void OnRep_PlayerLevel();

	UFUNCTION()
	void OnRep_MatchProgress();

	/** Owning client: hands the progress to the profile and tells the player about a new level. */
	void RecordLocalProgress();

	void UpdateLevel();

	/** Server only. Carried over by seamless travel with this match's experience added. */
	int32 ProfileExperience = 0;

	UPROPERTY(ReplicatedUsing = OnRep_PlayerLevel)
	int32 PlayerLevel = 1;

	/** Not carried over by seamless travel. */
	UPROPERTY(ReplicatedUsing = OnRep_MatchProgress)
	FWDMatchProgress MatchProgress;

	UFUNCTION()
	void OnRep_Money();

	UFUNCTION()
	void OnRep_UltimatePoints();

	double TeamChangeTime = -1.0;

	/** Not carried over by seamless travel; the game mode hands out starting money to every arriving player. */
	UPROPERTY(ReplicatedUsing = OnRep_Money)
	int32 Money = 0;

	UPROPERTY(ReplicatedUsing = OnRep_UltimatePoints)
	int32 UltimatePoints = 0;

	UFUNCTION()
	void OnRep_Agent();

	UPROPERTY(ReplicatedUsing = OnRep_Agent)
	TObjectPtr<const UWDAgentDefinition> Agent;

	UFUNCTION()
	void OnRep_PurchasedArmorIndex();

	UFUNCTION()
	void OnRep_Alive();

	UPROPERTY(ReplicatedUsing = OnRep_Alive)
	bool bAlive = false;

	UPROPERTY(ReplicatedUsing = OnRep_PurchasedArmorIndex)
	int32 PurchasedArmorIndex = INDEX_NONE;

	/** Server only: the armor there was before PurchasedArmorIndex was bought. */
	float ArmorBeforePurchase = 0.f;
	float MaxArmorBeforePurchase = 0.f;

	/** Server only. */
	TMap<EWDWeaponSlot, int32> SavedAbilityCharges;
};
