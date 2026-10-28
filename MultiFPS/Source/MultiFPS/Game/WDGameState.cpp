// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameState.h"
#include "Engine/World.h"
#include "Game/WDControlZone.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDPlayerState.h"
#include "Squad/WDSquadComponent.h"
#include "Weapon/WDWeaponCatalog.h"

AWDGameState::AWDGameState()
{
	SquadComponent = CreateDefaultSubobject<UWDSquadComponent>(TEXT("Squads"));
}

void AWDGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDGameState, TeamScores);
	DOREPLIFETIME(AWDGameState, ScoreToWin);
	DOREPLIFETIME(AWDGameState, ActiveZone);
	DOREPLIFETIME(AWDGameState, ZoneMoveTime);
	DOREPLIFETIME(AWDGameState, PhaseEndTime);
	DOREPLIFETIME(AWDGameState, WinningTeam);
	DOREPLIFETIME(AWDGameState, VehicleCatalog);
	DOREPLIFETIME(AWDGameState, WeaponCatalog);
	DOREPLIFETIME(AWDGameState, TeamStartTagPrefix);
	DOREPLIFETIME(AWDGameState, MaxTeamImbalance);
	DOREPLIFETIME(AWDGameState, VehicleStock);
}

void AWDGameState::HandleMatchHasEnded()
{
	Super::HandleMatchHasEnded();

	// Runs on every machine through the match state's rep notify. Input is local, so stop the local players here.
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PlayerController = It->Get();
		if (PlayerController && PlayerController->IsLocalController())
		{
			if (APawn* Pawn = PlayerController->GetPawn())
			{
				Pawn->DisableInput(PlayerController);
			}
		}
	}
}

void AWDGameState::OnRep_MatchState()
{
	Super::OnRep_MatchState();
	OnPhaseChanged.Broadcast(this);
}

void AWDGameState::AddPlayerState(APlayerState* PlayerState)
{
	Super::AddPlayerState(PlayerState);
	if (HasAuthority())
	{
		SquadComponent->AddPlayer(Cast<AWDPlayerState>(PlayerState));
	}
	OnPlayersChanged.Broadcast(this);
}

void AWDGameState::RemovePlayerState(APlayerState* PlayerState)
{
	Super::RemovePlayerState(PlayerState);
	if (HasAuthority())
	{
		SquadComponent->RemovePlayer(Cast<AWDPlayerState>(PlayerState));
	}
	OnPlayersChanged.Broadcast(this);
}

int32 AWDGameState::GetLocalTeam() const
{
	const UWorld* World = GetWorld();
	const APlayerController* LocalController = World ? World->GetFirstPlayerController() : nullptr;
	const AWDPlayerState* LocalState = LocalController ? LocalController->GetPlayerState<AWDPlayerState>() : nullptr;
	return LocalState ? LocalState->GetTeamIndex() : INDEX_NONE;
}

void AWDGameState::NotifyLocalTeamChanged()
{
	OnLocalTeamChanged.Broadcast(this);
}

void AWDGameState::NotifyPlayerTeamChanged()
{
	OnPlayersChanged.Broadcast(this);
}

TArray<int32> AWDGameState::GetTeamPlayerCounts() const
{
	TArray<int32> Counts;
	Counts.SetNumZeroed(GetNumTeams());
	for (const APlayerState* Player : PlayerArray)
	{
		const AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
		if (WDPlayer && !WDPlayer->IsABot() && !WDPlayer->IsOnlyASpectator() && Counts.IsValidIndex(WDPlayer->GetTeamIndex()))
		{
			++Counts[WDPlayer->GetTeamIndex()];
		}
	}
	return Counts;
}

EWDTeamChangeResult AWDGameState::CheckTeamChange(const AWDPlayerState* Player, int32 Team) const
{
	if (HasMatchEnded())
	{
		return EWDTeamChangeResult::MatchOver;
	}
	if (!Player || Player->IsABot() || Team < 0 || Team >= GetNumTeams())
	{
		return EWDTeamChangeResult::NoSuchTeam;
	}
	const int32 OldTeam = Player->GetTeamIndex();
	if (Team == OldTeam)
	{
		return EWDTeamChangeResult::SameTeam;
	}

	// Judged on the teams as they would be, so a move that evens them out is fine even while they are uneven
	TArray<int32> Counts = GetTeamPlayerCounts();
	if (Counts.IsValidIndex(OldTeam))
	{
		--Counts[OldTeam];
	}
	++Counts[Team];
	return Counts[Team] - FMath::Min(Counts) > MaxTeamImbalance ? EWDTeamChangeResult::Unbalanced : EWDTeamChangeResult::Changed;
}

FText AWDGameState::GetTeamName(int32 Team)
{
	// Static FTexts follow a culture change, as they look their string up when shown
	static const FText Names[] = { NSLOCTEXT("WDTeam", "Alpha", "Alpha"), NSLOCTEXT("WDTeam", "Bravo", "Bravo"), NSLOCTEXT("WDTeam", "Charlie", "Charlie") };
	if (Team >= 0 && Team < UE_ARRAY_COUNT(Names))
	{
		return Names[Team];
	}
	return FText::Format(NSLOCTEXT("WDTeam", "Numbered", "Team {0}"), FText::AsNumber(Team + 1));
}

float AWDGameState::GetPhaseTimeRemaining() const
{
	return PhaseEndTime < 0.0 ? -1.f : FMath::Max(0.f, static_cast<float>(PhaseEndTime - GetServerWorldTimeSeconds()));
}

float AWDGameState::GetZoneMoveTimeRemaining() const
{
	return ZoneMoveTime < 0.0 ? -1.f : FMath::Max(0.f, static_cast<float>(ZoneMoveTime - GetServerWorldTimeSeconds()));
}

FWDVehicleStock AWDGameState::GetVehicleStock(int32 Team, int32 ItemIndex) const
{
	const FWDVehicleStock* Found = VehicleStock.FindByPredicate([Team, ItemIndex](const FWDVehicleStock& Stock)
	{
		return Stock.Team == Team && Stock.ItemIndex == ItemIndex;
	});
	if (Found)
	{
		return *Found;
	}

	FWDVehicleStock Empty;
	Empty.Team = static_cast<uint8>(Team);
	Empty.ItemIndex = ItemIndex;
	return Empty;
}

float AWDGameState::GetVehicleCooldownRemaining(int32 Team, int32 ItemIndex) const
{
	return FMath::Max(0.f, static_cast<float>(GetVehicleStock(Team, ItemIndex).AvailableTime - GetServerWorldTimeSeconds()));
}

void AWDGameState::SetVehicleCatalog(UWDVehicleCatalog* Catalog)
{
	VehicleCatalog = Catalog;
	OnRep_VehicleShop();
}

bool AWDGameState::IsTeamStart(const APlayerStart* Start, int32 Team) const
{
	return Start && Team != INDEX_NONE && Start->PlayerStartTag == FName(*FString::Printf(TEXT("%s%d"), *TeamStartTagPrefix, Team));
}

void AWDGameState::SetWeaponCatalog(UWDWeaponCatalog* Catalog)
{
	WeaponCatalog = Catalog;
	OnRep_WeaponCatalog();
}

void AWDGameState::SetVehicleStock(const FWDVehicleStock& Stock)
{
	FWDVehicleStock* Found = VehicleStock.FindByPredicate([&Stock](const FWDVehicleStock& Existing)
	{
		return Existing.Team == Stock.Team && Existing.ItemIndex == Stock.ItemIndex;
	});
	if (Found)
	{
		*Found = Stock;
	}
	else
	{
		VehicleStock.Add(Stock);
	}
	ForceNetUpdate();
	OnRep_VehicleShop();
}

void AWDGameState::ResetScores(int32 NumTeams, int32 InScoreToWin)
{
	TeamScores.Init(0, NumTeams);
	ScoreToWin = InScoreToWin;
	OnRep_Scores();
	SetWinningTeam(INDEX_NONE);
}

void AWDGameState::AddTeamScore(int32 Team, int32 Points)
{
	if (TeamScores.IsValidIndex(Team))
	{
		const int32 NewScore = FMath::Min(TeamScores[Team] + Points, ScoreToWin);
		if (NewScore != TeamScores[Team])
		{
			TeamScores[Team] = NewScore;
			OnRep_Scores();
		}
	}
}

void AWDGameState::SetActiveZone(AWDControlZone* Zone, double MoveTime)
{
	ActiveZone = Zone;
	ZoneMoveTime = MoveTime;
	OnRep_Zone();
}

void AWDGameState::SetPhaseEndTime(double Time)
{
	PhaseEndTime = Time;
	OnRep_Phase();
}

void AWDGameState::SetWinningTeam(int32 Team)
{
	WinningTeam = Team;
	OnRep_Phase();
}

void AWDGameState::OnRep_Scores()
{
	OnScoresChanged.Broadcast(this);
}

void AWDGameState::OnRep_Zone()
{
	OnZoneChanged.Broadcast(this);
}

void AWDGameState::OnRep_Phase()
{
	OnPhaseChanged.Broadcast(this);
}

void AWDGameState::OnRep_VehicleShop()
{
	OnVehicleShopChanged.Broadcast(this);
}

void AWDGameState::OnRep_WeaponCatalog()
{
	OnWeaponCatalogChanged.Broadcast(this);
}
