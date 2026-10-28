// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDLobbyPlayerState.h"
#include "Engine/World.h"
#include "Game/WDLobbyGameState.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDPlayerState.h"

void AWDLobbyPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDLobbyPlayerState, bReady);
	DOREPLIFETIME(AWDLobbyPlayerState, Team);
}

void AWDLobbyPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	// Into the match on the team picked here
	if (AWDPlayerState* MatchPlayer = Cast<AWDPlayerState>(PlayerState); MatchPlayer && Team != INDEX_NONE)
	{
		MatchPlayer->SetGenericTeamId(FGenericTeamId(static_cast<uint8>(Team)));
	}
}

void AWDLobbyPlayerState::SetTeam(int32 InTeam)
{
	Team = InTeam;
	OnRep_Ready();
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
