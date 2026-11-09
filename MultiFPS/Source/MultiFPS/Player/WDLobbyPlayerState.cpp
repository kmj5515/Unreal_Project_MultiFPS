// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDLobbyPlayerState.h"
#include "Character/WDAgentDefinition.h"
#include "Engine/World.h"
#include "Game/WDLobbyGameState.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDPlayerState.h"

void AWDLobbyPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDLobbyPlayerState, Team);
	DOREPLIFETIME(AWDLobbyPlayerState, Agent);
}

void AWDLobbyPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);

	// 여기서 고른 팀 · 요원으로 매치에 들어간다
	if (AWDPlayerState* MatchPlayer = Cast<AWDPlayerState>(PlayerState); MatchPlayer && Team != INDEX_NONE)
	{
		MatchPlayer->SetGenericTeamId(FGenericTeamId(static_cast<uint8>(Team)));
		MatchPlayer->SetAgent(Agent);
	}
}

void AWDLobbyPlayerState::SetTeam(int32 InTeam)
{
	Team = InTeam;
	OnRep_Team();

	const AWDLobbyGameState* LobbyState = GetWorld()->GetGameState<AWDLobbyGameState>();
	if (Agent && LobbyState && !LobbyState->CanChooseAgent(this, Agent))
	{
		SetAgent(nullptr);
	}
}

void AWDLobbyPlayerState::SetAgent(const UWDAgentDefinition* InAgent)
{
	if (Agent != InAgent)
	{
		Agent = InAgent;
		OnRep_Agent();
	}
}

void AWDLobbyPlayerState::OnRep_PlayerName()
{
	Super::OnRep_PlayerName();
	NotifyLobby();
}

void AWDLobbyPlayerState::OnRep_Team()
{
	NotifyLobby();
}

void AWDLobbyPlayerState::OnRep_Agent()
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
