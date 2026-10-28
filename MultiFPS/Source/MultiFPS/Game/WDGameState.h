// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "Game/WDVehicleShopTypes.h"
#include "WDGameState.generated.h"

class AWDControlZone;
class AWDGameState;
class AWDPlayerState;
class APlayerStart;
class UWDSquadComponent;
class UWDWeaponCatalog;

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnGameStateChanged, AWDGameState* /*GameState*/);

/** How a team change went. */
UENUM(BlueprintType)
enum class EWDTeamChangeResult : uint8
{
	/** Moved, as asked. */
	Changed,
	/** Moved by the server to even the teams. */
	Balanced,
	SameTeam,
	NoSuchTeam,
	/** The new team would have too many players more than the smallest one. */
	Unbalanced,
	/** Changed team too recently. */
	TooSoon,
	MatchOver,
};

/** Control zone match state every player sees: team scores, the active zone and when the current phase ends. */
UCLASS()
class MULTIFPS_API AWDGameState : public AGameState
{
	GENERATED_BODY()

public:
	AWDGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void HandleMatchHasEnded() override;
	virtual void OnRep_MatchState() override;
	virtual void AddPlayerState(APlayerState* PlayerState) override;
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

	static FText GetTeamName(int32 Team);

	int32 GetNumTeams() const { return TeamScores.Num(); }
	int32 GetTeamScore(int32 Team) const { return TeamScores.IsValidIndex(Team) ? TeamScores[Team] : 0; }
	int32 GetScoreToWin() const { return ScoreToWin; }
	AWDControlZone* GetActiveZone() const { return ActiveZone; }
	int32 GetWinningTeam() const { return WinningTeam; }

	/** Seconds left in the warmup, the match or the post-match, or a negative value when there is no limit. */
	float GetPhaseTimeRemaining() const;
	/** Seconds until the active zone moves, or a negative value when it stays. */
	float GetZoneMoveTimeRemaining() const;

	/** Every team's squads. */
	UWDSquadComponent* GetSquadComponent() const { return SquadComponent; }

	/** Vehicles for sale; null until it arrives or when the game mode sells none. */
	const UWDVehicleCatalog* GetVehicleCatalog() const { return VehicleCatalog; }
	/** Whether Start is one of Team's spawns, by its PlayerStartTag. */
	bool IsTeamStart(const APlayerStart* Start, int32 Team) const;

	/** Players on each team; bots, which only fill the teams, and spectators do not count. */
	TArray<int32> GetTeamPlayerCounts() const;
	/** A team may have this many players more than the smallest team after a change. */
	int32 GetMaxTeamImbalance() const { return MaxTeamImbalance; }
	/**
	 * Whether Player may move to Team now: Changed when they may. Every machine can tell, as it only looks at the
	 * teams; the server also holds players to a cooldown between changes.
	 */
	EWDTeamChangeResult CheckTeamChange(const AWDPlayerState* Player, int32 Team) const;

	/** Weapons for the loadout screen; null until it arrives or when the game mode offers none. */
	const UWDWeaponCatalog* GetWeaponCatalog() const { return WeaponCatalog; }

	/** Team's stock of catalog item ItemIndex; empty when the team has bought none. */
	FWDVehicleStock GetVehicleStock(int32 Team, int32 ItemIndex) const;
	/** Seconds until Team can buy ItemIndex again; 0 when it can now. */
	float GetVehicleCooldownRemaining(int32 Team, int32 ItemIndex) const;

	// Server
	void ResetScores(int32 NumTeams, int32 InScoreToWin);
	void AddTeamScore(int32 Team, int32 Points);
	void SetActiveZone(AWDControlZone* Zone, double MoveTime);
	void SetPhaseEndTime(double Time);
	void SetWinningTeam(int32 Team);
	void SetVehicleCatalog(UWDVehicleCatalog* Catalog);
	void SetWeaponCatalog(UWDWeaponCatalog* Catalog);
	void SetTeamStartTagPrefix(const FString& Prefix) { TeamStartTagPrefix = Prefix; }
	void SetMaxTeamImbalance(int32 Imbalance) { MaxTeamImbalance = Imbalance; }
	void SetVehicleStock(const FWDVehicleStock& Stock);

	/** The local player's team, or INDEX_NONE without a local player or before its team arrives. */
	int32 GetLocalTeam() const;
	/** Called when the local player's PlayerState or its team arrives or changes. */
	void NotifyLocalTeamChanged();
	/** Called when any player's team arrives or changes. */
	void NotifyPlayerTeamChanged();

	/** Every event fires on every machine, the server included. */

	/** A team score or the score to win changed. */
	FWDOnGameStateChanged OnScoresChanged;
	/** The active zone or when it moves changed. */
	FWDOnGameStateChanged OnZoneChanged;
	/** The match state, when it ends or the winner changed. */
	FWDOnGameStateChanged OnPhaseChanged;
	/** A player joined, left or changed team. */
	FWDOnGameStateChanged OnPlayersChanged;
	/** The vehicle catalog arrived or a team's vehicle stock changed. */
	FWDOnGameStateChanged OnVehicleShopChanged;
	/** The weapon catalog arrived. */
	FWDOnGameStateChanged OnWeaponCatalogChanged;
	/** The local player's team changed, or became known. Fires only where a local player plays. */
	FWDOnGameStateChanged OnLocalTeamChanged;

private:
	UFUNCTION()
	void OnRep_Scores();
	UFUNCTION()
	void OnRep_Zone();
	UFUNCTION()
	void OnRep_Phase();
	UFUNCTION()
	void OnRep_VehicleShop();
	UFUNCTION()
	void OnRep_WeaponCatalog();

	UPROPERTY(VisibleAnywhere, Category = "Squad")
	TObjectPtr<UWDSquadComponent> SquadComponent;

	UPROPERTY(ReplicatedUsing = OnRep_Scores)
	TArray<int32> TeamScores;

	UPROPERTY(ReplicatedUsing = OnRep_Scores)
	int32 ScoreToWin = 100;

	UPROPERTY(ReplicatedUsing = OnRep_Zone)
	TObjectPtr<AWDControlZone> ActiveZone;

	/** Server world time the active zone moves at. */
	UPROPERTY(ReplicatedUsing = OnRep_Zone)
	double ZoneMoveTime = -1.0;

	/** Server world time the current match state ends at. */
	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	double PhaseEndTime = -1.0;

	/** INDEX_NONE after a draw. */
	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	int32 WinningTeam = INDEX_NONE;

	UPROPERTY(ReplicatedUsing = OnRep_VehicleShop)
	TObjectPtr<UWDVehicleCatalog> VehicleCatalog;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponCatalog)
	TObjectPtr<UWDWeaponCatalog> WeaponCatalog;

	/** The game mode's team spawn tag prefix, so clients can tell their team's spawns apart on the map. */
	UPROPERTY(Replicated)
	FString TeamStartTagPrefix = TEXT("Team");

	/** The game mode's, so clients can tell which team changes it allows. */
	UPROPERTY(Replicated)
	int32 MaxTeamImbalance = 1;

	/** One entry per team and item bought at least once. */
	UPROPERTY(ReplicatedUsing = OnRep_VehicleShop)
	TArray<FWDVehicleStock> VehicleStock;
};
