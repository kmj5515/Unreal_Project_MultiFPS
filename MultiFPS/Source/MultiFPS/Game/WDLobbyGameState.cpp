// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDLobbyGameState.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDLobbyPlayerState.h"

void AWDLobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDLobbyGameState, Leader);
	DOREPLIFETIME(AWDLobbyGameState, SelectedMap);
	DOREPLIFETIME(AWDLobbyGameState, bStarting);
}

void AWDLobbyGameState::AddPlayerState(APlayerState* PlayerState)
{
	Super::AddPlayerState(PlayerState);
	NotifyLobbyChanged();
}

void AWDLobbyGameState::RemovePlayerState(APlayerState* PlayerState)
{
	Super::RemovePlayerState(PlayerState);
	NotifyLobbyChanged();
}

bool AWDLobbyGameState::AreAllReady() const
{
	for (const APlayerState* PlayerState : PlayerArray)
	{
		const AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState);
		if (LobbyPlayer && LobbyPlayer != Leader && !LobbyPlayer->IsOnlyASpectator() && !LobbyPlayer->IsReady())
		{
			return false;
		}
	}
	return true;
}

void AWDLobbyGameState::SetLeader(APlayerState* NewLeader)
{
	Leader = NewLeader;
	NotifyLobbyChanged();
}

void AWDLobbyGameState::SetSelectedMap(int32 Index)
{
	SelectedMap = Index;
	NotifyLobbyChanged();
}

void AWDLobbyGameState::SetStarting()
{
	bStarting = true;
	NotifyLobbyChanged();
}
