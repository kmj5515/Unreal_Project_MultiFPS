// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDLobbyGameMode.h"
#include "Engine/World.h"
#include "Game/WDGameMode.h"
#include "Game/WDLobbyGameState.h"
#include "Game/WDMapSettings.h"
#include "GameFramework/GameSession.h"
#include "Online/WDSessionSubsystem.h"
#include "TimerManager.h"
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

void AWDLobbyGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	// URL이 요청한 값이되 팀 정원을 넘지 않게 한다. 메인 메뉴는 매치의 MaxPlayers로 호스팅한다
	if (GameSession)
	{
		GameSession->MaxPlayers = FMath::Min(GameSession->MaxPlayers, MaxTeamSize);
	}
}

void AWDLobbyGameMode::BeginPlay()
{
	Super::BeginPlay();

	// 로비가 열려 있는 동안 메인 메뉴에서 로컬 네트워크로 찾을 수 있다. 매치를 시작하면 다시 숨긴다
	if (GetNetMode() == NM_ListenServer || GetNetMode() == NM_DedicatedServer)
	{
		if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
		{
			Sessions->AdvertiseGame(GameSession ? GameSession->MaxPlayers : GetDefault<UWDMapSettings>()->MaxPlayers);
		}
	}
}

void AWDLobbyGameMode::GenericPlayerInitialization(AController* Controller)
{
	// 새로 들어온 플레이어와 매치에서 돌아온 플레이어 모두
	Super::GenericPlayerInitialization(Controller);

	// 매치에서 돌아온 플레이어는 이미 팀이 있고, 카운트다운 대신 방장을 기다린다
	AWDLobbyPlayerState* LobbyPlayer = Controller ? Controller->GetPlayerState<AWDLobbyPlayerState>() : nullptr;
	const bool bNewcomer = LobbyPlayer && LobbyPlayer->GetTeam() == INDEX_NONE;
	if (LobbyPlayer)
	{
		LobbyPlayer->SetTeam(PlayersTeam);
	}
	UpdateLeader();

	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (bNewcomer && LobbyState && !LobbyState->IsStarting() && !LobbyState->IsCountingDown() && CountPlayers() >= MaxTeamSize)
	{
		LobbyState->SetCountdownEndTime(LobbyState->GetServerWorldTimeSeconds() + FullCountdown);
		GetWorldTimerManager().SetTimer(CountdownTimer, this, &ThisClass::TravelToMatch, FMath::Max(FullCountdown, KINDA_SMALL_NUMBER), false);
		UE_LOGF(LogMultiFPS, Log, "The team is full; the match starts in %.0f s", FullCountdown);
	}
}

void AWDLobbyGameMode::Logout(AController* Exiting)
{
	const APlayerState* Leaving = Exiting ? Exiting->PlayerState.Get() : nullptr;
	Super::Logout(Exiting);
	UpdateLeader(Leaving);
	CancelCountdownIfNotFull(Leaving);
}

int32 AWDLobbyGameMode::CountPlayers(const APlayerState* Except) const
{
	int32 Count = 0;
	const AWDLobbyGameState* LobbyState = GetLobbyState();
	for (const APlayerState* PlayerState : LobbyState ? LobbyState->PlayerArray : TArray<TObjectPtr<APlayerState>>())
	{
		Count += PlayerState && PlayerState != Except && !PlayerState->IsOnlyASpectator() ? 1 : 0;
	}
	return Count;
}

void AWDLobbyGameMode::CancelCountdownIfNotFull(const APlayerState* Leaving)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (LobbyState && LobbyState->IsCountingDown() && !LobbyState->IsStarting() && CountPlayers(Leaving) < MaxTeamSize)
	{
		GetWorldTimerManager().ClearTimer(CountdownTimer);
		LobbyState->SetCountdownEndTime(-1.0);
		UE_LOGF(LogMultiFPS, Log, "A player left; the countdown stops");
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
	if (IsLeader(Player))
	{
		TravelToMatch();
	}
}

void AWDLobbyGameMode::TravelToMatch()
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (!LobbyState || LobbyState->IsStarting())
	{
		return;
	}
	GetWorldTimerManager().ClearTimer(CountdownTimer);
	LobbyState->SetCountdownEndTime(-1.0);

	const TArray<FWDMatchMap>& Maps = GetDefault<UWDMapSettings>()->MatchMaps;
	const FString MapName = Maps.IsValidIndex(LobbyState->GetSelectedMap()) ? UWDMapSettings::GetMapName(Maps[LobbyState->GetSelectedMap()].Map) : FString();
	if (MapName.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Error, "The lobby has no match map; set Match Maps in Project Settings > Game > MultiFPS Maps");
		return;
	}

	LobbyState->SetStarting();
	UE_LOGF(LogMultiFPS, Log, "Starting the match on %ls, rules %ls", *MapName, *MatchRules.ToString());
	GetWorld()->ServerTravel(FString::Printf(TEXT("%s?listen?%s?%s=%s"), *MapName, FromLobbyOption, AWDGameMode::RulesOption, *MatchRules.ToString()));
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

	// PlayerArray는 도착 순서를 유지한다. 리슨 서버의 호스트가 먼저 도착한다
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
