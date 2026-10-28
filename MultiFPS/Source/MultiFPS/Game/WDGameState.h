// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "WDGameState.generated.h"

class AWDBomb;
class AWDGameState;
class AWDPlayerState;
class UWDAgentDefinition;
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
	/** The new team has MaxTeamSize players already. */
	TeamFull,
	/** Changed team too recently. */
	TooSoon,
	MatchOver,
	/** The match keeps the teams picked in the lobby. */
	Locked,
};

/** Where a round is. The match's own states (waiting, in progress, over) are AGameState's MatchState. */
UENUM(BlueprintType)
enum class EWDRoundPhase : uint8
{
	/** No round yet: before the match starts. */
	None,
	/** Before the first round: everyone picks an agent (AWDGameMode::ChooseAgent). Nobody has a soldier. */
	AgentSelect,
	/** Everyone is held at their side's spawn and can buy. */
	Buy,
	Combat,
	/** The round is decided; the result shows until the next round. */
	RoundEnd,
};

/** Why a round ended. */
UENUM(BlueprintType)
enum class EWDRoundEndReason : uint8
{
	None,
	/** Every player of the losing team died. */
	Eliminated,
	/** The round time ran out before a plant; the defenders win. */
	TimeUp,
	/** The planted bomb went off; the attackers win. */
	Detonated,
	/** A defender defused the planted bomb. */
	Defused,
};

/** The current round, replicated as one so its parts always arrive together. */
USTRUCT(BlueprintType)
struct FWDRoundInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Round")
	EWDRoundPhase Phase = EWDRoundPhase::None;

	/** From 1; 0 before the first round. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	int32 Number = 0;

	/** The team attacking this round; the other defends. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	int32 AttackingTeam = 0;

	/** Rounds past regulation, where the sides swap every round and a team has to lead by two. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	bool bOvertime = false;

	/** In Combat: the bomb is planted, and the phase ends when it goes off rather than when the round time runs out. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	bool bBombPlanted = false;

	/** In RoundEnd: who won the round and why. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	int32 Winner = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Round")
	EWDRoundEndReason EndReason = EWDRoundEndReason::None;
};

/** How a past round went, for the round history. */
USTRUCT(BlueprintType)
struct FWDRoundRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Round")
	int32 Winner = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Round")
	EWDRoundEndReason Reason = EWDRoundEndReason::None;
};

/** Match state every player sees: rounds won, the current round and when the current phase ends. */
UCLASS()
class MULTIFPS_API AWDGameState : public AGameState
{
	GENERATED_BODY()

public:

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void HandleMatchHasEnded() override;
	virtual void OnRep_MatchState() override;
	virtual void AddPlayerState(APlayerState* PlayerState) override;
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

	static FText GetTeamName(int32 Team);

	/** PlayerStartTag of the attacking team's spawns, and of the defending team's. */
	static const FName AttackStartTag;
	static const FName DefenseStartTag;

	int32 GetNumTeams() const { return TeamScores.Num(); }
	/** Rounds Team has won. */
	int32 GetTeamScore(int32 Team) const { return TeamScores.IsValidIndex(Team) ? TeamScores[Team] : 0; }
	/** Rounds a team needs to win the match; goes up in overtime so the winner leads by two. */
	int32 GetScoreToWin() const { return ScoreToWin; }
	int32 GetWinningTeam() const { return WinningTeam; }

	const FWDRoundInfo& GetRound() const { return Round; }
	/** The rounds played so far, first first. */
	const TArray<FWDRoundRecord>& GetRoundHistory() const { return RoundHistory; }
	bool IsAttacking(int32 Team) const { return Team != INDEX_NONE && Team == Round.AttackingTeam; }
	/** In the buy phase everyone stays in their spawn area and holds fire. */
	bool IsBuyPhase() const { return IsMatchInProgress() && Round.Phase == EWDRoundPhase::Buy; }
	bool IsAgentSelectPhase() const { return IsMatchInProgress() && Round.Phase == EWDRoundPhase::AgentSelect; }

	/** The agents to pick from; empty until they arrive. */
	TConstArrayView<TObjectPtr<const UWDAgentDefinition>> GetAgents() const { return Agents; }
	/**
	 * Whether Player may play Agent: one of GetAgents that no teammate plays, or, once teammates play them all, as
	 * few play as any other. Every machine can tell, from the players' agents.
	 */
	bool CanChooseAgent(const AWDPlayerState* Player, const UWDAgentDefinition* Agent) const;

	/**
	 * Where Team may walk in the buy phase: around its side's spawns (PlayerStarts tagged with its start tag),
	 * SpawnAreaMargin out on the ground plane. False when the level has none for it.
	 */
	bool GetSpawnArea(int32 Team, FBox& OutArea) const;

	/** Seconds left in the warmup, the round phase or the post-match, or a negative value when there is no limit. */
	float GetPhaseTimeRemaining() const;

	/** Players on each team; bots, which only fill the teams, and spectators do not count. */
	TArray<int32> GetTeamPlayerCounts() const;
	/** A team may have this many players more than the smallest team after a change. */
	int32 GetMaxTeamImbalance() const { return MaxTeamImbalance; }
	/** The most players a team takes, bots included: they give their places up to players. */
	int32 GetMaxTeamSize() const { return MaxTeamSize; }
	/**
	 * Whether Player may move to Team now: Changed when they may. Every machine can tell, as it only looks at the
	 * teams; the server also holds players to a cooldown between changes.
	 */
	EWDTeamChangeResult CheckTeamChange(const AWDPlayerState* Player, int32 Team) const;

	/** Weapons for the buy menu; null until it arrives or when the game mode offers none. */
	const UWDWeaponCatalog* GetWeaponCatalog() const { return WeaponCatalog; }

	/** The round's bomb; null on a level without bomb sites, and until it arrives. */
	AWDBomb* GetBomb() const { return Bomb; }

	// Server
	void ResetScores(int32 NumTeams, int32 InScoreToWin);
	void AddTeamScore(int32 Team, int32 Points);
	void AddRoundRecord(const FWDRoundRecord& Record);
	void SetScoreToWin(int32 InScoreToWin);
	/** Sets the round and when its phase ends. */
	void SetRound(const FWDRoundInfo& NewRound, double InPhaseEndTime);
	void SetPhaseEndTime(double Time);
	void SetWinningTeam(int32 Team);
	void SetWeaponCatalog(UWDWeaponCatalog* Catalog);
	void SetAgents(TArray<TObjectPtr<const UWDAgentDefinition>> InAgents);
	void SetBomb(AWDBomb* NewBomb);
	void SetMaxTeamImbalance(int32 Imbalance) { MaxTeamImbalance = Imbalance; }
	void SetMaxTeamSize(int32 Size) { MaxTeamSize = Size; }

	/** The local player's team, or INDEX_NONE without a local player or before its team arrives. */
	int32 GetLocalTeam() const;
	/** Called when the local player's PlayerState or its team arrives or changes. */
	void NotifyLocalTeamChanged();
	/** Called when any player's team arrives or changes. */
	void NotifyPlayerTeamChanged();
	/** Called when any player's agent arrives or changes. */
	void NotifyPlayerAgentChanged();

	/** Every event fires on every machine, the server included. */

	/** A team score or the score to win changed. */
	FWDOnGameStateChanged OnScoresChanged;
	/** The match state, the round, when the phase ends or the winner changed. */
	FWDOnGameStateChanged OnPhaseChanged;
	/** A player joined, left or changed team. */
	FWDOnGameStateChanged OnPlayersChanged;
	/** The weapon catalog arrived. */
	FWDOnGameStateChanged OnWeaponCatalogChanged;
	/** The agents to pick from arrived, or a player's agent arrived or changed. */
	FWDOnGameStateChanged OnAgentsChanged;
	/** The round's bomb arrived, or changed hands or state. */
	FWDOnGameStateChanged OnBombChanged;
	/** The local player's team changed, or became known. Fires only where a local player plays. */
	FWDOnGameStateChanged OnLocalTeamChanged;

private:
	UFUNCTION()
	void OnRep_Scores();
	UFUNCTION()
	void OnRep_Phase();
	UFUNCTION()
	void OnRep_WeaponCatalog();
	UFUNCTION()
	void OnRep_Bomb();
	UFUNCTION()
	void OnRep_Agents();

	UPROPERTY(ReplicatedUsing = OnRep_Scores)
	TArray<int32> TeamScores;

	UPROPERTY(ReplicatedUsing = OnRep_Scores)
	int32 ScoreToWin = 100;

	UPROPERTY(ReplicatedUsing = OnRep_Scores)
	TArray<FWDRoundRecord> RoundHistory;

	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	FWDRoundInfo Round;

	/** Server world time the current match state or round phase ends at. */
	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	double PhaseEndTime = -1.0;

	/** INDEX_NONE after a draw. */
	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	int32 WinningTeam = INDEX_NONE;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponCatalog)
	TObjectPtr<UWDWeaponCatalog> WeaponCatalog;

	UPROPERTY(ReplicatedUsing = OnRep_Agents)
	TArray<TObjectPtr<const UWDAgentDefinition>> Agents;

	UPROPERTY(ReplicatedUsing = OnRep_Bomb)
	TObjectPtr<AWDBomb> Bomb;

	/** The game mode's, so clients can tell which team changes it allows. */
	UPROPERTY(Replicated)
	int32 MaxTeamImbalance = 1;

	/** The game mode's, so clients can tell a full team. */
	UPROPERTY(Replicated)
	int32 MaxTeamSize = 5;

	/** How far past its outermost spawns a side's spawn area reaches. */
	UPROPERTY(EditDefaultsOnly, Category = "Round", meta = (ClampMin = "0", Units = "cm"))
	float SpawnAreaMargin = 600.f;

	/** Each side's spawn area, found once: the attack side's, then the defence side's. Invalid while not found. */
	mutable FBox SpawnAreas[2] = { FBox(ForceInit), FBox(ForceInit) };
};
