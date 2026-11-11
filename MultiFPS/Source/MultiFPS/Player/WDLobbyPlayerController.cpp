// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDLobbyPlayerController.h"
#include "Engine/World.h"
#include "Game/WDLobbyGameMode.h"
#include "GameFramework/PlayerState.h"
#include "Progression/WDProfileSubsystem.h"

void AWDLobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// 리슨 서버는 PlayerState가 처음부터 있다
	SendProfileName();
}

void AWDLobbyPlayerController::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	SendProfileName();
}

void AWDLobbyPlayerController::SendProfileName()
{
	if (bSentProfileName || !IsLocalController() || !PlayerState)
	{
		return;
	}
	bSentProfileName = true;

	const UWDProfileSubsystem* Profiles = UWDProfileSubsystem::Get(this);
	if (Profiles && !Profiles->GetProfile().DisplayName.IsEmpty())
	{
		ServerSetPlayerName(Profiles->GetProfile().DisplayName);
	}
}

void AWDLobbyPlayerController::ServerSetPlayerName_Implementation(const FString& Name)
{
	const FString CleanName = WDProgression::SanitizeName(Name);
	AGameModeBase* GameMode = GetWorld()->GetAuthGameMode();
	if (GameMode && PlayerState && !CleanName.IsEmpty() && CleanName != PlayerState->GetPlayerName())
	{
		GameMode->ChangeName(this, CleanName, false);
	}
}

void AWDLobbyPlayerController::ServerSelectMap_Implementation(int32 Index)
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->SelectMap(this, Index);
	}
}

void AWDLobbyPlayerController::ServerSelectBotSkill_Implementation(int32 Index)
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->SelectBotSkill(this, Index);
	}
}

void AWDLobbyPlayerController::ServerChangeTeam_Implementation(int32 Team)
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->ChangeTeam(this, Team);
	}
}

void AWDLobbyPlayerController::ServerChooseAgent_Implementation(const UWDAgentDefinition* Agent)
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->ChooseAgent(this, Agent);
	}
}

void AWDLobbyPlayerController::ServerChangeBots_Implementation(int32 Team, int32 Delta)
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->ChangeBots(this, Team, Delta);
	}
}

void AWDLobbyPlayerController::ServerStartMatch_Implementation()
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->StartMatch(this);
	}
}
