// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDLobbyPlayerState.h"
#include "Engine/World.h"
#include "Game/WDLobbyGameState.h"
#include "Net/UnrealNetwork.h"

void AWDLobbyPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDLobbyPlayerState, bReady);
}

void AWDLobbyPlayerState::SetReady(bool bInReady)
{
	bReady = bInReady;
	OnRep_Ready();
}

void AWDLobbyPlayerState::OnRep_PlayerName()
{
	Super::OnRep_PlayerName();
	NotifyLobby();
}

void AWDLobbyPlayerState::OnRep_Ready()
{
	NotifyLobby();
}

void AWDLobbyPlayerState::NotifyLobby() const
{
	if (AWDLobbyGameState* LobbyState = GetWorld()->GetGameState<AWDLobbyGameState>())
	{
		LobbyState->NotifyLobbyChanged();
	}
}
