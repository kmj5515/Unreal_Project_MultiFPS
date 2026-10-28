// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GenericTeamAgentInterface.h"
#include "Squad/WDSquadTypes.h"
#include "WDSquadComponent.generated.h"

class AWDPlayerState;
class UWDSquadComponent;

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnSquadsChanged, UWDSquadComponent* /*Squads*/);

/**
 * Every team's squads, on AWDGameState so every machine sees them. The squad list is the only record of who is in
 * which squad: a player is in at most one, and their team's squads only.
 *
 * The server changes squads through the functions below, which check the rules and say why a request fails. A
 * squad goes away with its last member; when the leader leaves, the next member to have joined leads.
 * Players always go ahead of bots, so a player joining a squad of bots takes the lead and a bot leads only bots.
 *
 * The game state hands every player to AddPlayer and RemovePlayer as they come and go. From then on the component
 * follows their team: a player who changes team leaves their squad, and one who gets a team is put in a squad of
 * it if bAutoAssignSquads is set.
 *
 * OnSquadsChanged fires on every machine, the server included, after any change.
 */
UCLASS(Config = Game, ClassGroup = (MultiFPS))
class MULTIFPS_API UWDSquadComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDSquadComponent();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** The squads of the world's game state, or null. */
	static UWDSquadComponent* Get(const UObject* WorldContextObject);

	const TArray<FWDSquad>& GetSquads() const { return Squads; }
	const FWDSquad* FindSquad(int32 SquadId) const;
	/** Player's squad, or null when they are in none. */
	const FWDSquad* FindSquadOf(const AWDPlayerState* Player) const;
	/** Team's squads in name order. */
	TArray<const FWDSquad*> GetTeamSquads(int32 Team) const;
	bool AreSquadmates(const AWDPlayerState* A, const AWDPlayerState* B) const;
	bool IsSquadLeader(const AWDPlayerState* Player) const;

	FText GetSquadName(const FWDSquad& Squad) const;
	int32 GetMaxSquadSize() const { return MaxSquadSize; }

	/** Whether Player may join Squad, as far as this machine knows. The server checks again. */
	EWDSquadResult CanJoin(const AWDPlayerState* Player, const FWDSquad& Squad) const;

	// Server

	/** Makes a squad led by Player, taking them out of their current one. */
	EWDSquadResult CreateSquad(AWDPlayerState* Player);
	/** Moves Player into squad SquadId. */
	EWDSquadResult JoinSquad(AWDPlayerState* Player, int32 SquadId);
	EWDSquadResult LeaveSquad(AWDPlayerState* Player);
	/** Leader takes Member out of their squad. */
	EWDSquadResult KickMember(AWDPlayerState* Leader, AWDPlayerState* Member);
	/** Leader hands the lead to Member. */
	EWDSquadResult PromoteMember(AWDPlayerState* Leader, AWDPlayerState* Member);
	/** Leader opens or closes their squad to new members. */
	EWDSquadResult SetSquadLocked(AWDPlayerState* Leader, bool bLocked);

	/** Puts a squadless Player in the fullest open squad of their team with room, or a new one, if bAutoAssignSquads. */
	void AutoAssign(AWDPlayerState* Player);
	/** Starts following Player's team, for a player joining the match. */
	void AddPlayer(AWDPlayerState* Player);
	/** Takes Player out of any squad and stops following them, for a player leaving the match. */
	void RemovePlayer(AWDPlayerState* Player);

	FWDOnSquadsChanged OnSquadsChanged;

private:
	UFUNCTION()
	void OnRep_Squads();

	UFUNCTION()
	void HandlePlayerTeamChanged(AWDPlayerState* Player, FGenericTeamId NewTeamId);

	/** Sends the change out and tells the server's listeners. */
	void SquadsChanged();

	FWDSquad* FindMutableSquadOf(const AWDPlayerState* Player);
	/** Takes Player out of their squad without announcing it; false when they were in none. */
	bool RemoveFromSquad(AWDPlayerState* Player);
	/** Lowest squad name index no squad of Team has. */
	int32 FindFreeNumber(uint8 Team) const;

	UPROPERTY(ReplicatedUsing = OnRep_Squads)
	TArray<FWDSquad> Squads;

	/** Members a squad may have, the leader included. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Squad", meta = (ClampMin = "1"))
	int32 MaxSquadSize = 6;

	/** Joining players go into a squad without asking. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Squad")
	bool bAutoAssignSquads = true;

	/** Squad names in the order squads take them; past the end squads are numbered. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Squad")
	TArray<FText> SquadNames;

	/** Server: the id the next squad gets. */
	int32 NextSquadId = 1;
};
