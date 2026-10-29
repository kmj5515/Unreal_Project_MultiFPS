// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameMode.h"
#include "AI/WDBotController.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "EngineUtils.h"
#include "Game/WDGameState.h"
#include "Game/WDLobbyGameMode.h"
#include "Game/WDMapSettings.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "TimerManager.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUD.h"
#include "MultiFPS.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDLoadout.h"
#include "Weapon/WDWeaponCatalog.h"
#include "Weapon/WDShieldWall.h"
#include "Weapon/WDWeaponPickup.h"
#include "Weapon/WDWeapon.h"

uint8 AWDGameMode::ChooseTeamFor(const AWDPlayerState* PlayerState) const
{
	// Joining a match from the lobby means joining its players against the bots
	if (bFromLobby)
	{
		return static_cast<uint8>(AWDLobbyGameMode::PlayersTeam);
	}

	TArray<int32> TeamCounts;
	TeamCounts.SetNumZeroed(NumTeams);

	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AWDPlayerState* OtherWD = Cast<AWDPlayerState>(Other);
		if (!OtherWD || OtherWD == PlayerState || OtherWD->IsABot())
		{
			continue;
		}

		const int32 OtherTeam = OtherWD->GetTeamIndex();
		if (TeamCounts.IsValidIndex(OtherTeam))
		{
			++TeamCounts[OtherTeam];
		}
	}

	int32 BestTeam = 0;
	for (int32 Team = 1; Team < NumTeams; ++Team)
	{
		if (TeamCounts[Team] < TeamCounts[BestTeam])
		{
			BestTeam = Team;
		}
	}
	return static_cast<uint8>(BestTeam);
}

void AWDGameMode::UpdateBots(const AController* Leaving)
{
	if (HasMatchEnded() || !GameState)
	{
		return;
	}

	const APlayerState* LeavingState = Leaving ? Leaving->PlayerState.Get() : nullptr;
	TArray<int32> PlayerCounts;
	PlayerCounts.SetNumZeroed(NumTeams);
	bool bAnyPlayer = false;
	for (const APlayerState* Other : GameState->PlayerArray)
	{
		const AWDPlayerState* OtherWD = Cast<AWDPlayerState>(Other);
		if (!OtherWD || OtherWD->IsABot() || OtherWD == LeavingState || OtherWD->IsOnlyASpectator())
		{
			continue;
		}
		bAnyPlayer = true;
		if (PlayerCounts.IsValidIndex(OtherWD->GetTeamIndex()))
		{
			++PlayerCounts[OtherWD->GetTeamIndex()];
		}
	}

	TArray<TArray<AWDBotController*>> TeamBots;
	TeamBots.SetNum(NumTeams);
	TArray<AWDBotController*> Strays;
	for (AWDBotController* Bot : Bots)
	{
		const AWDPlayerState* BotState = Bot ? Bot->GetPlayerState<AWDPlayerState>() : nullptr;
		const int32 Team = BotState ? BotState->GetTeamIndex() : INDEX_NONE;
		if (TeamBots.IsValidIndex(Team))
		{
			TeamBots[Team].Add(Bot);
		}
		else
		{
			Strays.Add(Bot);
		}
	}
	for (AWDBotController* Stray : Strays)
	{
		RemoveBot(Stray);
	}

	// Bots keep players company; with nobody playing they would only hold the match open
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		const int32 Wanted = bAnyPlayer ? FMath::Max(0, FMath::Min(BotFillTeamSize, MaxTeamSize) - PlayerCounts[Team]) : 0;
		TArray<AWDBotController*>& Current = TeamBots[Team];
		while (Current.Num() > Wanted)
		{
			RemoveBot(Current.Pop());
		}
		for (int32 Missing = Wanted - Current.Num(); Missing > 0; --Missing)
		{
			AddBot(static_cast<uint8>(Team));
		}
	}

	// A bot that left may have been its team's last one alive
	CheckElimination();
}

void AWDGameMode::AddBot(uint8 Team)
{
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.ObjectFlags |= RF_Transient;
	UClass* ControllerClass = BotControllerClass ? BotControllerClass.Get() : AWDBotController::StaticClass();
	AWDBotController* Bot = GetWorld()->SpawnActor<AWDBotController>(ControllerClass, SpawnParams);
	AWDPlayerState* BotState = Bot ? Bot->GetPlayerState<AWDPlayerState>() : nullptr;
	if (!BotState)
	{
		UE_LOGF(LogMultiFPS, Warning, "Could not add a bot to team %d", Team);
		if (Bot)
		{
			Bot->Destroy();
		}
		return;
	}
	Bots.Add(Bot);

	ChangeName(Bot, FString::Printf(TEXT("Bot %d"), NextBotNumber++), false);
	BotState->SetMoney(Rules.StartingMoney);
	BotState->SetGenericTeamId(FGenericTeamId(Team));
	UE_LOGF(LogMultiFPS, Log, "Added %ls to team %d", *BotState->GetPlayerName(), Team);

	// Like a player, it joins in a buy phase or waits for the next round
	if (const AWDGameState* WDGameState = GetWDGameState(); WDGameState && WDGameState->IsBuyPhase())
	{
		RestartPlayer(Bot);
	}
}

void AWDGameMode::RemoveBot(AWDBotController* Bot)
{
	if (!Bot)
	{
		return;
	}
	Bots.Remove(Bot);

	if (APawn* BotPawn = Bot->GetPawn())
	{
		Bot->UnPossess();
		BotPawn->Destroy();
	}
	// Logs the bot out, which takes it out of the game state
	Bot->Destroy();
}
