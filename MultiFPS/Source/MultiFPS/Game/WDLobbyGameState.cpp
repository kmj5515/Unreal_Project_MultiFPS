// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDLobbyGameState.h"
#include "Net/UnrealNetwork.h"

void AWDLobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDLobbyGameState, Leader);
	DOREPLIFETIME(AWDLobbyGameState, SelectedMap);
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

void AWDLobbyGameState::SetCountdownEndTime(double EndTime)
{
	CountdownEndTime = EndTime;
	NotifyLobbyChanged();
}
