// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDLobbyGameState.h"
#include "Character/WDAgentSettings.h"
#include "Net/UnrealNetwork.h"
#include "Player/WDLobbyPlayerState.h"

void AWDLobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDLobbyGameState, Leader);
	DOREPLIFETIME(AWDLobbyGameState, SelectedMap);
	DOREPLIFETIME(AWDLobbyGameState, Mode);
	DOREPLIFETIME(AWDLobbyGameState, TeamBots);
	DOREPLIFETIME(AWDLobbyGameState, BotSkill);
	DOREPLIFETIME(AWDLobbyGameState, CountdownEndTime);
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

void AWDLobbyGameState::SetMode(EWDMatchMode InMode)
{
	Mode = InMode;
	NotifyLobbyChanged();
}

void AWDLobbyGameState::SetTeamBots(int32 Team, int32 Count)
{
	if (Team < 0)
	{
		return;
	}
	if (!TeamBots.IsValidIndex(Team))
	{
		TeamBots.SetNumZeroed(Team + 1);
	}
	if (TeamBots[Team] != Count)
	{
		TeamBots[Team] = Count;
		NotifyLobbyChanged();
	}
}

void AWDLobbyGameState::SetBotSkill(EWDBotSkill Skill)
{
	BotSkill = Skill;
	NotifyLobbyChanged();
}

void AWDLobbyGameState::SetCountdownEndTime(double EndTime)
{
	CountdownEndTime = EndTime;
	NotifyLobbyChanged();
}

bool AWDLobbyGameState::CanChooseAgent(const AWDLobbyPlayerState* Player, const UWDAgentDefinition* Agent) const
{
	const TArray<const UWDAgentDefinition*> Agents = GetDefault<UWDAgentSettings>()->LoadAgents();
	const int32 AgentIndex = Agents.IndexOfByKey(Agent);
	if (!Player || AgentIndex == INDEX_NONE)
	{
		return false;
	}

	// 같은 팀 사람들이 각 요원을 몇 명 골랐는지
	TArray<int32> Picks;
	Picks.Init(0, Agents.Num());
	for (const APlayerState* Other : PlayerArray)
	{
		const AWDLobbyPlayerState* Teammate = Cast<AWDLobbyPlayerState>(Other);
		if (Teammate && Teammate != Player && !Teammate->IsOnlyASpectator() && Teammate->GetTeam() == Player->GetTeam())
		{
			const int32 Index = Agents.IndexOfByKey(Teammate->GetAgent());
			if (Index != INDEX_NONE)
			{
				++Picks[Index];
			}
		}
	}
	return Picks[AgentIndex] <= FMath::Min(Picks);
}
