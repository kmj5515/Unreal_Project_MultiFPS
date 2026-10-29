// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDLobbyGameMode.h"
#include "Engine/World.h"
#include "Game/WDGameMode.h"
#include "Game/WDLobbyGameState.h"
#include "Game/WDMapSettings.h"
#include "GameFramework/GameSession.h"
#include "Online/WDSessionSubsystem.h"
#include "TimerManager.h"
#include "Player/WDLobbyPlayerController.h"
#include "Player/WDLobbyPlayerState.h"
#include "UI/WDMenuHUD.h"
#include "MultiFPS.h"

const TCHAR* AWDLobbyGameMode::FromLobbyOption = TEXT("FromLobby");

AWDLobbyGameMode::AWDLobbyGameMode()
{
	GameStateClass = AWDLobbyGameState::StaticClass();
	PlayerStateClass = AWDLobbyPlayerState::StaticClass();
	PlayerControllerClass = AWDLobbyPlayerController::StaticClass();
	HUDClass = AWDLobbyHUD::StaticClass();
	DefaultPawnClass = nullptr;
	bUseSeamlessTravel = true;
}

void AWDLobbyGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// Whatever the URL asks for, no more than the team takes; the main menu hosts with the match's MaxPlayers
	if (GameSession)
	{
		GameSession->MaxPlayers = FMath::Min(GameSession->MaxPlayers, MaxTeamSize);
	}
}

void AWDLobbyGameMode::BeginPlay()
{
	Super::BeginPlay();

	// Found on the local network from the main menu while the lobby is up; the match it starts hides it again
	if (GetNetMode() == NM_ListenServer || GetNetMode() == NM_DedicatedServer)
	{
		if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
		{
			Sessions->AdvertiseGame(GameSession ? GameSession->MaxPlayers : GetDefault<UWDMapSettings>()->MaxPlayers);
		}
	}
}

void AWDLobbyGameMode::GenericPlayerInitialization(AController* Controller)
{
	// Joining players and those back from a match alike
	Super::GenericPlayerInitialization(Controller);

	// Those back from a match are on the team already, and wait for the leader rather than counting down again
	AWDLobbyPlayerState* LobbyPlayer = Controller ? Controller->GetPlayerState<AWDLobbyPlayerState>() : nullptr;
	const bool bNewcomer = LobbyPlayer && LobbyPlayer->GetTeam() == INDEX_NONE;
	if (LobbyPlayer)
	{
		LobbyPlayer->SetTeam(PlayersTeam);
	}
	UpdateLeader();

	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (bNewcomer && LobbyState && !LobbyState->IsStarting() && !LobbyState->IsCountingDown() && CountPlayers() >= MaxTeamSize)
	{
		LobbyState->SetCountdownEndTime(LobbyState->GetServerWorldTimeSeconds() + FullCountdown);
		GetWorldTimerManager().SetTimer(CountdownTimer, this, &ThisClass::TravelToMatch, FMath::Max(FullCountdown, KINDA_SMALL_NUMBER), false);
		UE_LOGF(LogMultiFPS, Log, "The team is full; the match starts in %.0f s", FullCountdown);
	}
}

void AWDLobbyGameMode::Logout(AController* Exiting)
{
	const APlayerState* Leaving = Exiting ? Exiting->PlayerState.Get() : nullptr;
	Super::Logout(Exiting);
	UpdateLeader(Leaving);
	CancelCountdownIfNotFull(Leaving);
}

int32 AWDLobbyGameMode::CountPlayers(const APlayerState* Except) const
{
	int32 Count = 0;
	const AWDLobbyGameState* LobbyState = GetLobbyState();
	for (const APlayerState* PlayerState : LobbyState ? LobbyState->PlayerArray : TArray<TObjectPtr<APlayerState>>())
	{
		Count += PlayerState && PlayerState != Except && !PlayerState->IsOnlyASpectator() ? 1 : 0;
	}
	return Count;
}

void AWDLobbyGameMode::CancelCountdownIfNotFull(const APlayerState* Leaving)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (LobbyState && LobbyState->IsCountingDown() && !LobbyState->IsStarting() && CountPlayers(Leaving) < MaxTeamSize)
	{
		GetWorldTimerManager().ClearTimer(CountdownTimer);
		LobbyState->SetCountdownEndTime(-1.0);
		UE_LOGF(LogMultiFPS, Log, "A player left; the countdown stops");
	}
}

void AWDLobbyGameMode::SelectMap(AController* Player, int32 Index)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (LobbyState && !LobbyState->IsStarting() && IsLeader(Player) && GetDefault<UWDMapSettings>()->MatchMaps.IsValidIndex(Index))
	{
		LobbyState->SetSelectedMap(Index);
	}
}

void AWDLobbyGameMode::StartMatch(AController* Player)
{
	if (IsLeader(Player))
	{
		TravelToMatch();
	}
}

void AWDLobbyGameMode::TravelToMatch()
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (!LobbyState || LobbyState->IsStarting())
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(CountdownTimer);
	LobbyState->SetCountdownEndTime(-1.0);

	const TArray<FWDMatchMap>& Maps = GetDefault<UWDMapSettings>()->MatchMaps;
	const FString MapName = Maps.IsValidIndex(LobbyState->GetSelectedMap()) ? UWDMapSettings::GetMapName(Maps[LobbyState->GetSelectedMap()].Map) : FString();
	if (MapName.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Error, "The lobby has no match map; set Match Maps in Project Settings > Game > MultiFPS Maps");
		return;
	}

	LobbyState->SetStarting();
	UE_LOGF(LogMultiFPS, Log, "Starting the match on %ls, rules %ls", *MapName, *MatchRules.ToString());
	GetWorld()->ServerTravel(FString::Printf(TEXT("%s?listen?%s?%s=%s"), *MapName, FromLobbyOption, AWDGameMode::RulesOption, *MatchRules.ToString()));
}

AWDLobbyGameState* AWDLobbyGameMode::GetLobbyState() const
{
	return GetGameState<AWDLobbyGameState>();
}

bool AWDLobbyGameMode::IsLeader(const AController* Player) const
{
	const AWDLobbyGameState* LobbyState = GetLobbyState();
	return Player && LobbyState && Player->PlayerState && LobbyState->GetLeader() == Player->PlayerState;
}

void AWDLobbyGameMode::UpdateLeader(const APlayerState* Leaving)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (!LobbyState)
	{
		return;
	}
	const APlayerState* Leader = LobbyState->GetLeader();
	if (IsValid(Leader) && Leader != Leaving && LobbyState->PlayerArray.Contains(Leader))
	{
		return;
	}

	// PlayerArray keeps arrival order; a listen server's host arrives first
	APlayerState* NewLeader = nullptr;
	for (APlayerState* PlayerState : LobbyState->PlayerArray)
	{
		if (PlayerState && PlayerState != Leaving && !PlayerState->IsOnlyASpectator())
		{
			NewLeader = PlayerState;
			break;
		}
	}
	LobbyState->SetLeader(NewLeader);
	if (NewLeader)
	{
		UE_LOGF(LogMultiFPS, Log, "%ls leads the lobby", *NewLeader->GetPlayerName());
	}
}
