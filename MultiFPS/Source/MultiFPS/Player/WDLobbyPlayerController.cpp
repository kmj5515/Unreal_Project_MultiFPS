// Copyright Epic Games, Inc. All Rights Reserved.

#include "Player/WDLobbyPlayerController.h"
#include "Engine/World.h"
#include "Game/WDLobbyGameMode.h"
#include "GameFramework/PlayerState.h"
#include "Progression/WDProfileSubsystem.h"

void AWDLobbyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// A listen server's PlayerState is there from the start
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

void AWDLobbyPlayerController::ServerSetReady_Implementation(bool bReady)
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->SetPlayerReady(this, bReady);
	}
}

void AWDLobbyPlayerController::ServerSwitchTeam_Implementation()
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->SwitchTeam(this);
	}
}

void AWDLobbyPlayerController::ServerSelectMap_Implementation(int32 Index)
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->SelectMap(this, Index);
	}
}

void AWDLobbyPlayerController::ServerStartMatch_Implementation()
{
	if (AWDLobbyGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDLobbyGameMode>())
	{
		GameMode->StartMatch(this);
	}
}
