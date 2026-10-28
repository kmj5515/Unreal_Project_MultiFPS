// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "Game/WDEconomyTypes.h"
#include "Game/WDVehicleShopTypes.h"
#include "GenericTeamAgentInterface.h"
#include "Progression/WDProgressionTypes.h"
#include "WDGameMode.generated.h"

enum class EWDDeathCause : uint8;
enum class EWDTeamChangeResult : uint8;

class AWDBotController;
class AWDCharacter;
class AWDControlZone;
class AWDGameState;
class AWDPlayerState;
class UWDLoadout;
class UWDWeaponCatalog;

/**
 * Server-only control zone rules. Assigns each joining player to the smallest of NumTeams teams, spawns them
 * at their team's base, and respawns dead players when they deploy once RespawnDelay is over (bots by themselves). After a warmup one of the level's
 * control zones becomes active; every ScoreInterval the team with the most living players in it scores a point,
 * and the zone moves to another one every ZoneMoveInterval. The first team to ScoreToWin wins, or the highest
 * score when TimeLimit runs out. PostMatchDuration later everyone goes back to the lobby when the match was started
 * from one (AWDLobbyGameMode), otherwise the level restarts.
 * Players start with StartingMoney and are paid for kills, revives, holding the zone and wrecking enemy vehicles,
 * up to MaxMoney. They spend it on vehicles from VehicleCatalog, which appear on a free AWDVehiclePad of their
 * team; a bought vehicle is not replaced when wrecked and is removed after sitting empty for AbandonedVehicleLifeSpan.
 * While anyone plays, bots fill every team up to BotFillTeamSize and give their places up to players who join.
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWDGameMode();

	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;
	virtual void Logout(AController* Exiting) override;

	/**
	 * Moves Controller's player to Team if the game state allows it (AWDGameState::CheckTeamChange) and they did not
	 * change team in the last TeamChangeCooldown. Their soldier, if up, leaves the game without a death, and they
	 * deploy again from the new team's map.
	 */
	EWDTeamChangeResult RequestTeamChange(AController* Controller, int32 Team);

	/**
	 * Puts Controller's player on Team: takes their soldier out if it is up, drops their spawn pick, moves anyone
	 * watching them on, refills the teams with bots and tells them. bBalancing when the server moves them. Checks nothing;
	 * RequestTeamChange and BalanceTeams decide who moves.
	 */
	void MoveToTeam(AController& Controller, int32 Team, bool bBalancing);
	virtual void GetSeamlessTravelActorList(bool bToTransition, TArray<AActor*>& ActorList) override;

	/**
	 * Called by the character when its health reaches 0. DamageInstigator is the killer's PlayerState for players,
	 * DamageCauser the killer's pawn for weapons or the grenade.
	 */
	void CharacterDied(AWDCharacter* Victim, AActor* DamageInstigator, AActor* DamageCauser);

	/**
	 * A dead player wants back in: respawns them now, or once their respawn delay is over. False when they cannot
	 * deploy, e.g. alive or the match not on.
	 */
	bool RequestDeploy(AController* Controller);

	/**
	 * Called by a vehicle's health component when it is wrecked. DamageInstigator is the destroyer's PlayerState,
	 * VehicleTeam whose the vehicle was. Pays the destroyer for an enemy vehicle; a placed vehicle is replaced at Home
	 * after VehicleRespawnDelay, a bought one is not.
	 */
	void VehicleDestroyed(AActor* Vehicle, const FTransform& Home, AActor* DamageInstigator, FGenericTeamId VehicleTeam);

	/** Sells Buyer catalog item ItemIndex and spawns it on one of their team's pads. */
	EWDVehiclePurchaseResult PurchaseVehicle(AWDPlayerState* Buyer, int32 ItemIndex);

	/** Called by a downed character once Reviver has brought it back up. */
	void CharacterRevived(AWDCharacter* Revived, AWDCharacter* Reviver);

	/**
	 * Called by a vehicle's seats when Passenger gets out of a passenger seat, Distance from where they took it.
	 * Pays Driver for carrying a living teammate at least TransportMinDistance.
	 */
	void PassengerDelivered(AWDCharacter* Passenger, AWDCharacter* Driver, float Distance);

	/** Pays Player the reward for Reason, capped at MaxMoney, counts it with its experience for the match, and tells them. */
	void RewardPlayer(AWDPlayerState* Player, EWDRewardReason Reason);

	/** What Reason pays; 0 for none. */
	int32 GetReward(EWDRewardReason Reason) const;

	/** What Reason adds to the match's progress: its experience and count. */
	FWDMatchProgress GetRewardProgress(EWDRewardReason Reason) const;

	/** Ends the match in progress for WinningTeam, INDEX_NONE for a draw. */
	void FinishMatch(int32 WinningTeam);

protected:
	virtual bool ReadyToStartMatch_Implementation() override;
	virtual void HandleMatchIsWaitingToStart() override;
	virtual void HandleMatchHasStarted() override;
	virtual void HandleMatchHasEnded() override;

	/** Counts the players in the active zone, scores the team holding it and ends the match on a win. */
	void ScoreZone();
	/** Activates a random zone other than the current one. */
	void MoveZone();
	/** After the result: back to the lobby the match came from, or the level again. */
	void FinishMatch();
	/** The time limit ran out: the highest score wins, a tie is a draw. */
	void OnTimeLimitReached();

	AWDGameState* GetWDGameState() const;

	/** Leaves the dead pawn as a corpse and spawns a fresh one with full health. */
	void RespawnPlayer(AController* Controller);

	/** Where Controller's player spawns away from their base, as they picked: beside a squadmate or around the active zone. False for the base. */
	bool FindForwardSpawn(AController& Controller, FTransform& OutTransform);

	/**
	 * Where Controller's player can spawn beside the squadmate they picked: a clear spot next to them, in their line
	 * of sight. False when there is no squadmate picked, or they cannot be spawned on: no longer in the squad, down
	 * or dead, in a vehicle, or with a living enemy within SquadSpawnEnemyRadius.
	 */
	bool FindSquadSpawn(AController& Controller, FTransform& OutTransform);

	/**
	 * Where Controller's player can spawn around the active zone, having picked it: a clear spot ZoneSpawnDistance
	 * outside its edge, facing it, the one furthest from enemies. False unless the team holds the zone alone, or
	 * when every spot has a living enemy within ZoneSpawnEnemyRadius.
	 */
	bool FindZoneSpawn(AController& Controller, FTransform& OutTransform);

	/**
	 * Where Controller's pawn would stand at Location: on the ground found between SearchUp above and SearchDown
	 * below, with room for its capsule. Ignored is left out of both tests.
	 */
	bool FindStandingSpot(AController& Controller, const FVector& Location, float SearchUp, float SearchDown, const AActor* Ignored, FVector& OutSpot);

	/** The living player not on Team closest to Location, and how far; null, with OutDistance unset, when there is none. */
	const AWDPlayerState* FindNearestEnemy(const FVector& Location, int32 Team, float& OutDistance) const;

	/** Picks the team with the fewest players, bots aside as they make room; ties go to the lowest team index. */
	uint8 ChooseTeamFor(const AWDPlayerState* PlayerState) const;


	/**
	 * While a team has more than MaxTeamImbalance players more than another, moves players from the largest team to
	 * the smallest: only ones without a soldier up, so nobody is taken out of a fight; the rest move as they die.
	 * Among them, Preferred first, then players who lead no squad, then the latest to join.
	 */
	void BalanceTeams(const AController* Preferred = nullptr);

	/** Adds or removes bots so each team has BotFillTeamSize, or none while no player plays. Leaving no longer counts. */
	void UpdateBots(const AController* Leaving = nullptr);
	void AddBot(uint8 Team);
	void RemoveBot(AWDBotController* Bot);

	/** What killed with DamageCauser, and the weapon's name when it was a weapon. */
	static EWDDeathCause ClassifyDamageCauser(const AActor* DamageCauser, FText& OutWeaponName);

	/** Clears the wreck if it still burns, then spawns a VehicleClass of Team at Home, or tries again later while something blocks the spot. */
	/** Respawns Controller after Delay, replacing a respawn it already waits for. */
	void ScheduleRespawn(AController* Controller, float Delay);
	/** Players watching LostPlayer move on to another teammate. */
	void NotifySpectatorsOfLoss(const AWDPlayerState* LostPlayer);

	void RespawnVehicle(TWeakObjectPtr<AActor> Wreck, TSubclassOf<AActor> VehicleClass, FTransform Home, FGenericTeamId Team, int32 Attempt);
	void ScheduleVehicleRespawn(TWeakObjectPtr<AActor> Wreck, TSubclassOf<AActor> VehicleClass, const FTransform& Home, FGenericTeamId Team, int32 Attempt, float Delay);

	/** Hands the weapon catalog to the game state. */
	void LoadWeaponCatalog();

	/** A bought vehicle was wrecked or removed: its team may have one more of it. */
	void ReleasePurchasedVehicle(AActor* Vehicle);

	UFUNCTION()
	void HandlePurchasedVehicleDestroyed(AActor* Vehicle);

	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "1", ClampMax = "254"))
	int32 NumTeams = 3;

	/** Bots top every team up to this many members; 0 for no bots. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bots", meta = (ClampMin = "0"))
	int32 BotFillTeamSize = 4;

	/** A team may have this many players more than the smallest; bots do not count. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "1"))
	int32 MaxTeamImbalance = 1;

	/** Seconds a player waits between team changes of their own. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "0", Units = "s"))
	float TeamChangeCooldown = 30.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bots")
	TSubclassOf<AWDBotController> BotControllerClass;

	/** Seconds between death and respawn. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Respawn", meta = (ClampMin = "0"))
	float RespawnDelay = 5.f;

	/** Seconds between a vehicle being wrecked and its replacement appearing where it started. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Respawn", meta = (ClampMin = "0"))
	float VehicleRespawnDelay = 30.f;

	/** Tries at spawning a replacement vehicle whose spot stays blocked before it is given up. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Respawn", meta = (ClampMin = "1"))
	int32 MaxVehicleRespawnAttempts = 20;

	/** Weapons a character spawns with when its player picked none or cannot pay for their pick. Free. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Loadout")
	TSoftObjectPtr<UWDLoadout> DefaultLoadout;

	/** Weapons players can pick for their loadout, paid at each spawn. Shared with clients through the game state. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Loadout")
	TSoftObjectPtr<UWDWeaponCatalog> WeaponCatalog;

	/** Vehicles players can buy, shared with clients through the game state. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Vehicles")
	TSoftObjectPtr<UWDVehicleCatalog> VehicleCatalog;

	/** Seconds a bought vehicle may sit empty before it is removed; 0 to keep it. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Vehicles", meta = (ClampMin = "0", Units = "s"))
	float AbandonedVehicleLifeSpan = 90.f;

	/** Seconds a corpse stays after its player respawns. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Respawn", meta = (ClampMin = "0"))
	float CorpseLifeSpan = 15.f;

	/** The match waits for this many players before the warmup starts. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "1"))
	int32 MinPlayersToStart = 1;

	/** Seconds between enough players joining and the match starting. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float WarmupTime = 5.f;

	/** Match length; 0 for no limit. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float TimeLimit = 900.f;

	/** Seconds the result stays on screen before the level restarts. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float PostMatchDuration = 10.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Zone", meta = (ClampMin = "1"))
	int32 ScoreToWin = 100;

	/** Seconds between points for holding the zone. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Zone", meta = (ClampMin = "0.1", Units = "s"))
	float ScoreInterval = 1.f;

	/** Seconds before the active zone moves; 0 to keep it. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Zone", meta = (ClampMin = "0", Units = "s"))
	float ZoneMoveInterval = 120.f;

	/** Team spawns are PlayerStarts tagged with this followed by the team index, e.g. Team0. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team")
	FString TeamStartTagPrefix = TEXT("Team");

	/** A team start counts as taken while a living pawn stands this close to it. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "0", Units = "cm"))
	float SpawnClearRadius = 150.f;

	/** No spawning on a squadmate with a living enemy this close to them. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "0", Units = "cm"))
	float SquadSpawnEnemyRadius = 3000.f;

	/** How far from the squadmate a squad spawn puts the player. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "50", Units = "cm"))
	float SquadSpawnDistance = 150.f;

	/** How far outside the active zone's edge a zone spawn puts the player, so they walk in rather than appear inside. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Zone", meta = (ClampMin = "0", Units = "cm"))
	float ZoneSpawnDistance = 1500.f;

	/** No zone spawn spot with a living enemy this close to it. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Zone", meta = (ClampMin = "0", Units = "cm"))
	float ZoneSpawnEnemyRadius = 3000.f;

	/** Spots tried evenly around the zone, from a random one. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Zone", meta = (ClampMin = "1"))
	int32 ZoneSpawnDirections = 12;

	/** Money every player has when they join or arrive with the next match. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 StartingMoney = 1000;

	/** Rewards stop adding up past this. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 MaxMoney = 20000;

	/** Paid for killing an enemy; teamkills and suicides pay nothing. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 KillReward = 200;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 ReviveReward = 100;

	/** Paid every ScoreInterval to each living player of the holding team inside the active zone. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 ZoneHoldReward = 5;

	/** Paid for wrecking a vehicle of another team. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 VehicleDestroyReward = 300;

	/** Paid to the driver per teammate carried at least TransportMinDistance. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 TransportReward = 50;

	/** Straight-line distance from boarding to getting out that counts as a transport, so driving in circles pays nothing. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0", Units = "cm"))
	float TransportMinDistance = 30000.f;

	// Experience, earned for the same things as money and kept in the player's profile; levels unlock weapons

	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 KillExperience = 100;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 ReviveExperience = 50;

	/** Every ScoreInterval, like ZoneHoldReward. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 ZoneHoldExperience = 2;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 VehicleDestroyExperience = 150;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 TransportExperience = 25;

	/** For everyone on a team when the match ends, win or lose. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 MatchExperience = 200;

	/** On top of MatchExperience for the winning team. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 VictoryExperience = 300;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<AWDControlZone>> Zones;

	FTimerHandle ScoreTimer;
	FTimerHandle ZoneMoveTimer;
	FTimerHandle TimeLimitTimer;
	FTimerHandle RestartTimer;
	/** Started from the lobby (its FromLobby URL option), so the players go back there after. */
	bool bFromLobby = false;

	/** One pending respawn per controller, so a second death or a logout can replace or cancel it. */
	TMap<TObjectKey<AController>, FTimerHandle> RespawnTimers;
	/** Pending vehicle replacements, cancelled when the match ends. */
	TArray<FTimerHandle> VehicleRespawnTimers;

	/** The catalog item each bought vehicle still out was bought as. */
	struct FPurchasedVehicle
	{
		uint8 Team = 0;
		int32 ItemIndex = INDEX_NONE;
	};
	TMap<TObjectKey<AActor>, FPurchasedVehicle> PurchasedVehicles;

	/** World time the warmup ends at, or negative while waiting for players. */
	double WarmupEndTime = -1.0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AWDBotController>> Bots;

	/** The number the next bot's name gets. */
	int32 NextBotNumber = 1;
};
