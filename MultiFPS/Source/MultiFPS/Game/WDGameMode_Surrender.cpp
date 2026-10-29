// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameMode.h"
#include "AI/WDBotController.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "EngineUtils.h"
#include "Game/WDGameState.h"
#include "Game/WDLobbyGameMode.h"
#include "Game/WDMapSettings.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "TimerManager.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUD.h"
#include "MultiFPS.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDLoadout.h"
#include "Weapon/WDWeaponCatalog.h"
#include "Weapon/WDShieldWall.h"
#include "Weapon/WDWeaponPickup.h"
#include "Weapon/WDWeapon.h"

void AWDGameMode::VoteSurrender(AController* Controller)
{
	AWDPlayerState* Voter = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	const AWDGameState* WDGameState = GetWDGameState();
	const int32 Team = Voter ? Voter->GetTeamIndex() : INDEX_NONE;
	if (!WDGameState || !IsMatchInProgress() || Team < 0 || Team >= NumTeams)
	{
		return;
	}

	FSurrenderVote& Vote = SurrenderVotes[Team];
	Vote.Voters.RemoveAll([](const TWeakObjectPtr<AWDPlayerState>& Other) { return !Other.IsValid(); });
	Vote.Voters.AddUnique(Voter);
	if (!GetWorldTimerManager().IsTimerActive(Vote.Timer))
	{
		GetWorldTimerManager().SetTimer(Vote.Timer, FTimerDelegate::CreateUObject(this, &ThisClass::EndSurrenderVote, Team), SurrenderVoteTime, false);
	}

	// Every player on the team, bots aside
	TArray<AWDPlayerController*> Teammates;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWDPlayerController* Teammate = Cast<AWDPlayerController>(It->Get());
		const AWDPlayerState* TeammateState = Teammate ? Teammate->GetPlayerState<AWDPlayerState>() : nullptr;
		if (TeammateState && TeammateState->GetTeamIndex() == Team && !TeammateState->IsABot())
		{
			Teammates.Add(Teammate);
		}
	}
	const int32 Needed = Teammates.Num();
	const int32 Votes = Vote.Voters.Num();
	UE_LOGF(LogMultiFPS, Log, "%ls votes to surrender: %d of %d", *Voter->GetPlayerName(), Votes, Needed);
	for (AWDPlayerController* Teammate : Teammates)
	{
		Teammate->ClientSurrenderVote(static_cast<uint8>(Votes), static_cast<uint8>(Needed));
	}

	if (Votes >= Needed)
	{
		GetWorldTimerManager().ClearTimer(Vote.Timer);
		Vote.Voters.Reset();
		UE_LOGF(LogMultiFPS, Log, "%ls surrenders", *AWDGameState::GetTeamName(Team).ToString());
		FinishMatch(GetOpponent(Team));
	}
}

void AWDGameMode::EndSurrenderVote(int32 Team)
{
	SurrenderVotes[Team].Voters.Reset();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWDPlayerController* Teammate = Cast<AWDPlayerController>(It->Get());
		const AWDPlayerState* TeammateState = Teammate ? Teammate->GetPlayerState<AWDPlayerState>() : nullptr;
		if (TeammateState && TeammateState->GetTeamIndex() == Team)
		{
			Teammate->ClientSurrenderVote(0, 0);
		}
	}
}
