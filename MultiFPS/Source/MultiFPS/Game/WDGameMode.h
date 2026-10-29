// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameMode.h"
#include "Game/WDEconomyTypes.h"
#include "GenericTeamAgentInterface.h"
#include "Progression/WDProgressionTypes.h"
#include "WDGameMode.generated.h"

enum class EWDDeathCause : uint8;
enum class EWDRoundEndReason : uint8;
enum class EWDTeamChangeResult : uint8;
enum class EWDWeaponSlot : uint8;

class AWDBomb;
class AWDBotController;
class AWDCharacter;
class AWDGameState;
class AWDPlayerState;
class AWDWeapon;
class APlayerStart;
class UWDAgentDefinition;
class UWDLoadout;
class UWDWeaponCatalog;

/** How long a match runs and how its rounds go. The game mode keeps named sets of these (AWDGameMode::RulesPresets). */
USTRUCT(BlueprintType)
struct FWDRoundRules
{
	GENERATED_BODY()

	/** Round wins that take the match. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "1"))
	int32 RoundsToWin = 13;

	/** Rounds before the teams swap sides. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "1"))
	int32 RoundsPerHalf = 12;

	/**
	 * When both teams are one round from winning, the match goes on until a team leads by two, swapping sides every
	 * round. Off: the first to RoundsToWin wins.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules")
	bool bOvertime = true;

	/** The match ends after this many rounds even when nobody has RoundsToWin, the higher score winning (a draw when level); 0 for no limit. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0"))
	int32 MaxRounds = 0;

	/** A coin toss picks the team that attacks first. Off: the first team does. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules")
	bool bRandomFirstAttackers = false;

	/** Time to pick agents before the first round; 0 skips it and the game mode picks for everyone. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float AgentSelectTime = 30.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float BuyTime = 30.f;

	/** The defenders win when it runs out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "1", Units = "s"))
	float RoundTime = 100.f;

	/** The result shows this long before the next round. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0", Units = "s"))
	float RoundEndTime = 7.f;

	/** Money every player has at the start of each half, and when they join. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0"))
	int32 StartingMoney = 800;

	/** Money every player has at the start of each round of overtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Rules", meta = (ClampMin = "0"))
	int32 OvertimeMoney = 5000;
};

/**
 * Server-only round rules for two teams, one attacking and one defending. Assigns each joining player to the smaller
 * team. After a warmup the rounds start: everyone spawns at their side's PlayerStarts (tagged
 * AWDGameState::AttackStartTag or DefenseStartTag) and is held there for the buy phase, then fights for RoundTime.
 * On a level with bomb sites (AWDBombSite) one attacker gets the bomb (AWDBomb) each round: the attackers win when it
 * goes off, the defenders when they defuse it or the time runs out before a plant. Otherwise a team wins the round
 * when every enemy is dead, except that after a plant the defenders still have to defuse. Nobody respawns within a
 * round; the dead watch living teammates. Survivors keep their weapons into the next round, except when the sides swap. The first team to the
 * score to win takes the match, or the higher score after the rules' MaxRounds (see FWDRoundRules), and
 * PostMatchDuration later everyone goes back to the lobby when the match was started from one (AWDLobbyGameMode),
 * otherwise the level restarts. A match from the lobby keeps its players on one team (AWDLobbyGameMode::PlayersTeam)
 * against bots, and so do players who join it later, up to the team's size.
 *
 * The rules are a preset from RulesPresets: the URL option Rules (e.g. ?Rules=Full), otherwise DefaultRules.
 * Everyone spawns with DefaultLoadout and buys the rest from the weapon catalog in the buy phase (BuyWeapon); what
 * was bought that buy phase can be sold back. Players start each half with the rules' StartingMoney (OvertimeMoney
 * every round of overtime) and are paid for kills and at the end of every round, more after each loss in a row, up to MaxMoney.
 * Teams take MaxTeamSize players each (5 against 5), and the game no more than both teams together. While anyone
 * plays, bots fill every team up to BotFillTeamSize and give their places up to players who join.
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDGameMode : public AGameMode
{
	GENERATED_BODY()

public:
	AWDGameMode();

	/** URL option naming the rules preset. */
	static const TCHAR* RulesOption;

	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
	virtual bool ShouldSpawnAtStartSpot(AController* Player) override;
	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override;
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void SetPlayerDefaults(APawn* PlayerPawn) override;
	virtual void Logout(AController* Exiting) override;

	/**
	 * Moves Controller's player to Team if the game state allows it (AWDGameState::CheckTeamChange) and they did not
	 * change team in the last TeamChangeCooldown. Their soldier, if alive, leaves the game without a death; they
	 * play again from the next round.
	 */
	EWDTeamChangeResult RequestTeamChange(AController* Controller, int32 Team);

	/**
	 * Puts Controller's player on Team: takes their soldier out if it is alive, moves anyone watching them on,
	 * refills the teams with bots and tells them. bBalancing when the server moves them. Checks nothing;
	 * RequestTeamChange and BalanceTeams decide who moves.
	 */
	void MoveToTeam(AController& Controller, int32 Team, bool bBalancing);
	virtual void GetSeamlessTravelActorList(bool bToTransition, TArray<AActor*>& ActorList) override;

	/**
	 * Called by the character when its health reaches 0. DamageInstigator is the killer's PlayerState for players,
	 * DamageCauser the killer's pawn for weapons or the grenade.
	 */
	void CharacterDied(AWDCharacter* Victim, AActor* DamageInstigator, AActor* DamageCauser);

	/** Pays Player the reward for Reason, capped at MaxMoney, counts it with its experience for the match, and tells them. */
	void RewardPlayer(AWDPlayerState* Player, EWDRewardReason Reason);

	/** As RewardPlayer, paying Amount in place of what Reason pays. */
	void PayPlayer(AWDPlayerState* Player, EWDRewardReason Reason, int32 Amount);

	/**
	 * The character's player buys a new WeaponClass from the weapon catalog, held at once, in place of what was in
	 * its slot. Only in the buy phase. A weapon bought this buy phase that it replaces is paid back first.
	 */
	EWDBuyResult BuyWeapon(AWDCharacter& Character, TSubclassOf<AWDWeapon> WeaponClass);

	/** Sells back the weapon in Slot bought this buy phase for what it cost, giving back what it replaced. */
	EWDBuyResult SellWeapon(AWDCharacter& Character, EWDWeaponSlot Slot);

	/**
	 * The character's player buys the catalog's Armors[Index], in place of the armor they have, unless that is as
	 * much. Only in the buy phase. Armor bought this buy phase that it replaces is paid back first.
	 */
	EWDBuyResult BuyArmor(AWDCharacter& Character, int32 Index);

	/** Sells back the armor bought this buy phase for what it cost, giving back the armor there was. */
	EWDBuyResult SellArmor(AWDCharacter& Character);

	/** What Reason pays; 0 for none. */
	int32 GetReward(EWDRewardReason Reason) const;

	/** What Reason adds to the match's progress: its experience and count. */
	FWDMatchProgress GetRewardProgress(EWDRewardReason Reason) const;

	/** Ends the match in progress for WinningTeam, INDEX_NONE for a draw. */
	void FinishMatch(int32 WinningTeam);

	/**
	 * Controller's player votes for their team to give the match up. The first vote opens a vote that lasts
	 * SurrenderVoteTime; once every player on the team has voted (bots go along), the other team wins. The team hears
	 * of each vote and of a vote that runs out.
	 */
	void VoteSurrender(AController* Controller);

	/** Ends the round in combat for Winner. */
	void EndRound(int32 Winner, EWDRoundEndReason Reason);

	/** Called by the bomb: the fuse replaces the round time, and the attackers are paid for the plant. */
	void HandleBombPlanted(AWDBomb& Bomb, AWDCharacter& Planter);
	void HandleBombDefused(AWDBomb& Bomb, AWDCharacter& Defuser);
	void HandleBombDetonated(AWDBomb& Bomb);

	/** Player picks Agent in the agent select phase, if the game state allows it (AWDGameState::CanChooseAgent). */
	bool ChooseAgent(AWDPlayerState& Player, const UWDAgentDefinition* Agent);

	/** Makes Agent the one Player plays at any time, its abilities on the living soldier at once, without charges. */
	void ChangeAgent(AWDPlayerState& Player, const UWDAgentDefinition* Agent);

protected:
	virtual bool ReadyToStartMatch_Implementation() override;
	virtual void HandleMatchIsWaitingToStart() override;
	virtual void HandleMatchHasStarted() override;
	virtual void HandleMatchHasEnded() override;

	/** After the result: back to the lobby the match came from, or the level again. */
	void FinishMatch();

	AWDGameState* GetWDGameState() const;

	/**
	 * Starts the next round in its buy phase: clears the bodies, puts survivors back at their side's spawn with full
	 * health and their weapons, and spawns everyone else. On a side swap everyone starts afresh.
	 */
	void StartRound();
	/** Before the first round: everyone picks an agent for AgentSelectTime, then the first round starts. */
	void StartAgentSelect();
	void EndAgentSelect();
	/** Server: a random agent for every player on a team who has none, as CanChooseAgent allows. */
	void AssignAgents();
	/** A random agent Player may choose; DefaultAgent without a roster. */
	const UWDAgentDefinition* PickAgentFor(const AWDPlayerState& Player) const;

	/** The buy phase is over. */
	void BeginCombat();
	void HandleRoundTimeUp();
	/** The result has shown: the next round, or the end of the match. */
	void HandleRoundEndOver();

	/** The team attacking in round Number, from 1: FirstAttackers, then the sides swap after each half and every round of overtime. */
	int32 GetAttackingTeam(int32 Number) const;
	/** The team defending this round. */
	int32 GetDefendingTeam() const;
	/** The other side from Team. */
	static int32 GetOpponent(int32 Team) { return (Team + 1) % NumTeams; }

	/** Why Character cannot buy or sell now, unset when it can; OutTrader is its PlayerState. */
	TOptional<EWDBuyResult> CheckTrader(const AWDCharacter& Character, AWDPlayerState*& OutTrader) const;

	/** Ends the round when a team has players but none of them alive. Safe to call any time. */
	void CheckElimination();

	/** A new bomb for the round, carried by a random living attacker. */
	void SpawnBomb();

	/** Server: puts the abilities of the player's agent in Character's ability slots, with the charges kept from before. */
	void GiveAbilities(AWDCharacter& Character);

	/** Server: tops up the living soldier's abilities to their charges per round for a new round. */
	void GrantRoundAbilityCharges(AWDCharacter& Character);

	/** Server: Player earns Points toward their agent's ultimate, up to its cost; reaching the cost charges it. */
	void AddUltimatePoints(AWDPlayerState* Player, int32 Points);
	/** Server: gives the ultimate of Player's living soldier its charge once Player has the points for it. */
	void ChargeUltimate(AWDPlayerState& Player);

	/** Pays every player their team's round win or loss and keeps count of each team's losses in a row. */
	void PayRoundIncome(int32 Winner);

	/** Picks the team with the fewest players, bots aside as they make room; ties go to the lowest team index. */
	uint8 ChooseTeamFor(const AWDPlayerState* PlayerState) const;

	/**
	 * While a team has more than MaxTeamImbalance players more than another, moves players from the largest team to
	 * the smallest: only ones without a soldier alive, so nobody is taken out of a fight; the rest move as they die.
	 * Among them, Preferred first, then the latest to join.
	 */
	void BalanceTeams(const AController* Preferred = nullptr);

	/** Adds or removes bots so each team has BotFillTeamSize, or none while no player plays. Leaving no longer counts. */
	void UpdateBots(const AController* Leaving = nullptr);
	void AddBot(uint8 Team);
	void RemoveBot(AWDBotController* Bot);

	/** What killed with DamageCauser, and the weapon's name when it was a weapon. */
	static EWDDeathCause ClassifyDamageCauser(const AActor* DamageCauser, FText& OutWeaponName);

	/** Players watching LostPlayer move on to another teammate. */
	void NotifySpectatorsOfLoss(const AWDPlayerState* LostPlayer);

	/** Hands the weapon catalog to the game state. */
	void LoadWeaponCatalog();
	void LoadAgents();

	/** Two sides, attack and defense. */
	static constexpr int32 NumTeams = 2;

	/** Named rule sets; the match uses the one the URL option Rules names, otherwise DefaultRules. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Rules")
	TMap<FName, FWDRoundRules> RulesPresets;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Rules")
	FName DefaultRules = TEXT("Test");

	/** The most players a team takes, bots included. The game takes as many players as all teams together. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "1"))
	int32 MaxTeamSize = 5;

	/** Bots top every team up to this many members, at most MaxTeamSize; 0 for no bots. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Bots", meta = (ClampMin = "0"))
	int32 BotFillTeamSize = 5;

	/** A team may have this many players more than the smallest; bots do not count. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "1"))
	int32 MaxTeamImbalance = 1;

	/** Seconds a player waits between team changes of their own. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "0", Units = "s"))
	float TeamChangeCooldown = 30.f;

	/** Seconds a team's surrender vote stays open. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "1", Units = "s"))
	float SurrenderVoteTime = 30.f;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Bots")
	TSubclassOf<AWDBotController> BotControllerClass;

	/** Weapons every character spawns with, free. The rest is bought (BuyWeapon). */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Loadout")
	TSoftObjectPtr<UWDLoadout> DefaultLoadout;

	/** The agent players get when there are no Agents to pick from. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Loadout")
	TSoftObjectPtr<UWDAgentDefinition> DefaultAgent;

	/** The agents players pick from, handed to the game state. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Loadout")
	TArray<TSoftObjectPtr<UWDAgentDefinition>> Agents;

	/** Ultimate points for a kill, for dying, and for planting or defusing the bomb. */
	UPROPERTY(EditDefaultsOnly, Category = "Agents", meta = (ClampMin = "0"))
	int32 UltimatePointsPerKill = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Agents", meta = (ClampMin = "0"))
	int32 UltimatePointsPerDeath = 1;

	UPROPERTY(EditDefaultsOnly, Category = "Agents", meta = (ClampMin = "0"))
	int32 UltimatePointsPerBombObjective = 1;

	/** Weapons for sale in the buy phase. Shared with clients through the game state for the buy menu. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Loadout")
	TSoftObjectPtr<UWDWeaponCatalog> WeaponCatalog;

	/** The match waits for this many players before the warmup starts. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "1"))
	int32 MinPlayersToStart = 1;

	/** Seconds between enough players joining and the match starting. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float WarmupTime = 5.f;

	/** Seconds the result stays on screen before the level restarts. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Match", meta = (ClampMin = "0", Units = "s"))
	float PostMatchDuration = 10.f;

	/** A start counts as taken while a living pawn stands this close to it. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Team", meta = (ClampMin = "0", Units = "cm"))
	float SpawnClearRadius = 150.f;

	/** Rewards stop adding up past this. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 MaxMoney = 9000;

	/** Paid to everyone on the team that wins a round. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 RoundWinReward = 3000;

	/** Paid to everyone on the team that loses a round, plus LossStreakBonus for each loss in a row before it. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 RoundLossReward = 1900;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 LossStreakBonus = 500;

	/** Losses in a row past this add nothing more. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 MaxLossStreakBonuses = 2;

	/** Paid for killing an enemy; teamkills and suicides pay nothing. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 KillReward = 200;

	/** Paid to every attacker when the bomb is planted. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Economy", meta = (ClampMin = "0"))
	int32 BombPlantReward = 300;

	UPROPERTY(EditDefaultsOnly, Category = "Bomb")
	TSubclassOf<AWDBomb> BombClass;

	// Experience, earned for the same things as money and kept in the player's profile

	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 KillExperience = 100;

	/** For everyone on a team when the match ends, win or lose. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 MatchExperience = 200;

	/** On top of MatchExperience for the winning team. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Progression", meta = (ClampMin = "0"))
	int32 VictoryExperience = 300;

private:
	/** The preset this match plays by. */
	FWDRoundRules Rules;

	FTimerHandle RoundTimer;

	/** A team's open surrender vote: who has voted, and the timer that ends it. */
	struct FSurrenderVote
	{
		TArray<TWeakObjectPtr<AWDPlayerState>> Voters;
		FTimerHandle Timer;
	};
	FSurrenderVote SurrenderVotes[NumTeams];
	void EndSurrenderVote(int32 Team);
	FTimerHandle RestartTimer;
	/** Started from the lobby (its FromLobby URL option), so the players go back there after. */
	bool bFromLobby = false;

	/** World time the warmup ends at, or negative while waiting for players. */
	double WarmupEndTime = -1.0;

	UPROPERTY(Transient)
	TArray<TObjectPtr<AWDBotController>> Bots;

	/** The number the next bot's name gets. */
	int32 NextBotNumber = 1;

	/** Rounds each team has lost in a row this half. */
	int32 LossStreaks[NumTeams] = {};

	/** The team attacking in the first round, picked as the match starts. */
	int32 FirstAttackers = 0;
};
