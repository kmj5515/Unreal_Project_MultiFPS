// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "AbilitySystemInterface.h"
#include "GenericTeamAgentInterface.h"
#include "Progression/WDProgressionTypes.h"
#include "WDPlayerState.generated.h"

class UAbilitySystemComponent;
class APlayerStart;
class AWDWeapon;
class UWDAttributeSet;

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

	/**
	 * Owning client: bullet Bullet of shot ShotId hit something (UWDBallistics). Sent here, on the ability
	 * system's actor, so it arrives after the shot itself, which goes as the fire ability's target data.
	 */
	UFUNCTION(Server, Reliable)
	void ServerReportBulletHit(uint32 ShotId, uint8 Bullet, const FHitResult& Hit);

	UFUNCTION(BlueprintPure, Category = "Team")
	int32 GetTeamIndex() const { return TeamId == FGenericTeamId::NoTeam ? INDEX_NONE : TeamId.GetId(); }

	UPROPERTY(BlueprintAssignable, Category = "Team")
	FWDOnTeamChanged OnTeamChanged;

	/** Server: refills health and stamina for a new life. */
	void ResetVitals();

	/** The name, kills or deaths changed. Fires on every machine. */
	FWDOnPlayerInfoChanged OnInfoChanged;

	/** Server: match stats. Not carried over by seamless travel. */
	void AddKill();
	void AddDeath();

	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetKills() const { return Kills; }

	UFUNCTION(BlueprintPure, Category = "Stats")
	int32 GetDeaths() const { return Deaths; }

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

	/** Only known to the server and the owning player. */
	UFUNCTION(BlueprintPure, Category = "Economy")
	int32 GetMoney() const { return Money; }

	/** The balance changed. Fires on the server and the owning client. */
	FWDOnPlayerInfoChanged OnMoneyChanged;

	/** Server: the weapons this player wants at the next spawn, already checked against the weapon catalog. */
	void SetLoadoutSelection(const TArray<TSubclassOf<AWDWeapon>>& Weapons);

	/** Empty for the game mode's default loadout. Only known to the server and the owning player. */
	const TArray<TSubclassOf<AWDWeapon>>& GetLoadoutSelection() const { return LoadoutSelection; }

	/** GetLoadoutSelection changed. Fires on the server and the owning client. */
	FWDOnPlayerInfoChanged OnLoadoutSelectionChanged;

	// Where to spawn next: one team spawn, one squadmate or the active zone, each pick clearing the others; none for
	// any team spawn

	/** Server: the team spawn to use at the next respawn, already checked against the team; null for any. */
	void SetSelectedSpawn(APlayerStart* Start);
	APlayerStart* GetSelectedSpawn() const { return SelectedSpawn; }

	/** Server: the squadmate to spawn beside at the next respawn, already checked to be one. */
	void SetSelectedSquadmate(AWDPlayerState* Squadmate);
	AWDPlayerState* GetSelectedSquadmate() const { return SelectedSquadmate; }

	/** Server: spawn around the active zone, whichever it is then, while the team holds it. */
	void SetZoneSpawnSelected();
	bool IsZoneSpawnSelected() const { return bZoneSpawnSelected; }

	/** Server: when the dead player respawns, in server world time; negative while alive. */
	void SetRespawnTime(double Time);
	double GetRespawnTime() const { return RespawnTime; }

	/** The selected spawn or squadmate or the respawn time changed. Fires on the server and the owning client. */
	FWDOnPlayerInfoChanged OnSpawnInfoChanged;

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
	void OnRep_LoadoutSelection();

	UFUNCTION()
	void OnRep_SpawnInfo();

	UPROPERTY(ReplicatedUsing = OnRep_SpawnInfo)
	TObjectPtr<APlayerStart> SelectedSpawn;

	UPROPERTY(ReplicatedUsing = OnRep_SpawnInfo)
	TObjectPtr<AWDPlayerState> SelectedSquadmate;

	UPROPERTY(ReplicatedUsing = OnRep_SpawnInfo)
	bool bZoneSpawnSelected = false;

	UPROPERTY(ReplicatedUsing = OnRep_SpawnInfo)
	double RespawnTime = -1.0;

	double TeamChangeTime = -1.0;

	/** Carried over by seamless travel. */
	UPROPERTY(ReplicatedUsing = OnRep_LoadoutSelection)
	TArray<TSubclassOf<AWDWeapon>> LoadoutSelection;

	/** Not carried over by seamless travel; the game mode hands out starting money to every arriving player. */
	UPROPERTY(ReplicatedUsing = OnRep_Money)
	int32 Money = 0;
};
