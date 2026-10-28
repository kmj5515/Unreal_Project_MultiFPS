// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDLobbyGameMode.h"
#include "Engine/World.h"
#include "Game/WDLobbyGameState.h"
#include "Game/WDMapSettings.h"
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

void AWDLobbyGameMode::GenericPlayerInitialization(AController* Controller)
{
	// Joining players and those back from a match alike
	Super::GenericPlayerInitialization(Controller);

	// Back from a match, nobody is ready for the next one yet
	if (AWDLobbyPlayerState* LobbyPlayer = Controller ? Controller->GetPlayerState<AWDLobbyPlayerState>() : nullptr)
	{
		LobbyPlayer->SetReady(false);
	}
	UpdateLeader();
}

void AWDLobbyGameMode::Logout(AController* Exiting)
{
	const APlayerState* Leaving = Exiting ? Exiting->PlayerState.Get() : nullptr;
	Super::Logout(Exiting);
	UpdateLeader(Leaving);
}

void AWDLobbyGameMode::SetPlayerReady(AController* Player, bool bReady)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (AWDLobbyPlayerState* LobbyPlayer = Player && LobbyState && !LobbyState->IsStarting() ? Player->GetPlayerState<AWDLobbyPlayerState>() : nullptr)
	{
		LobbyPlayer->SetReady(bReady);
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
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (!LobbyState || LobbyState->IsStarting() || !IsLeader(Player) || !LobbyState->AreAllReady())
	{
		return;
	}
	const TArray<FWDMatchMap>& Maps = GetDefault<UWDMapSettings>()->MatchMaps;
	const FString MapName = Maps.IsValidIndex(LobbyState->GetSelectedMap()) ? UWDMapSettings::GetMapName(Maps[LobbyState->GetSelectedMap()].Map) : FString();
	if (MapName.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Error, "The lobby has no match map; set Match Maps in Project Settings > Game > MultiFPS Maps");
		return;
	}

	LobbyState->SetStarting();
	UE_LOGF(LogMultiFPS, Log, "Starting the match on %ls", *MapName);
	GetWorld()->ServerTravel(FString::Printf(TEXT("%s?listen?%s"), *MapName, FromLobbyOption));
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
