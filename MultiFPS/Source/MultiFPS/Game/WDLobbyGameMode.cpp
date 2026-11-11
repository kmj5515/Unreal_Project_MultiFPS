// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDLobbyGameMode.h"
#include "Engine/World.h"
#include "Game/WDGameMode.h"
#include "Game/WDLobbyGameState.h"
#include "Game/WDMapSettings.h"
#include "GameFramework/GameSession.h"
#include "Kismet/GameplayStatics.h"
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

	Mode = WDMatchMode::Parse(UGameplayStatics::ParseOption(Options, WDMatchMode::Option));
	InitialBotSkill = WDBotSkill::Parse(UGameplayStatics::ParseOption(Options, WDBotSkill::Option), GetDefault<UWDBotSkillSettings>()->DefaultSkill);
	InitialTeamBots.SetNumZeroed(NumTeams);
	for (int32 Team = 0; Mode == EWDMatchMode::Normal && Team < NumTeams; ++Team)
	{
		InitialTeamBots[Team] = FMath::Clamp(UGameplayStatics::GetIntOption(Options, FString::Printf(TEXT("%s%d"), WDMatchMode::TeamBotsOption, Team), 0), 0, MaxTeamSize);
	}

	// URL이 요청한 값이되 모드 정원을 넘지 않게 한다
	if (GameSession)
	{
		GameSession->MaxPlayers = FMath::Min(GameSession->MaxPlayers, GetCapacity(Mode));
	}
}

void AWDLobbyGameMode::InitGameState()
{
	Super::InitGameState();

	if (AWDLobbyGameState* LobbyState = GetLobbyState())
	{
		LobbyState->SetMode(Mode);
		LobbyState->SetBotSkill(InitialBotSkill);
		for (int32 Team = 0; Team < NumTeams; ++Team)
		{
			LobbyState->SetTeamBots(Team, InitialTeamBots[Team]);
		}
	}
	UpdateBots();
}

void AWDLobbyGameMode::BeginPlay()
{
	Super::BeginPlay();

	// 로비가 열려 있는 동안 메인 메뉴의 매칭 · 검색에 보인다. 매치를 시작하면 다시 숨긴다
	if (GetNetMode() == NM_ListenServer || GetNetMode() == NM_DedicatedServer)
	{
		if (UWDSessionSubsystem* Sessions = UWDSessionSubsystem::Get(this))
		{
			Sessions->AdvertiseGame(GameSession ? GameSession->MaxPlayers : GetCapacity(Mode), Mode);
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
	if (LobbyPlayer && (bNewcomer || Mode == EWDMatchMode::Bots || LobbyPlayer->GetTeam() >= NumTeams))
	{
		LobbyPlayer->SetTeam(ChooseTeam());
	}
	UpdateBots();
	UpdateLeader();

	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (bNewcomer && LobbyState && !LobbyState->IsStarting() && !LobbyState->IsCountingDown() && CountPlayers() >= GetCapacity(Mode))
	{
		LobbyState->SetCountdownEndTime(LobbyState->GetServerWorldTimeSeconds() + FullCountdown);
		GetWorldTimerManager().SetTimer(CountdownTimer, this, &ThisClass::TravelToMatch, FMath::Max(FullCountdown, KINDA_SMALL_NUMBER), false);
		UE_LOGF(LogMultiFPS, Log, "The lobby is full; the match starts in %.0f s", FullCountdown);
	}
}

void AWDLobbyGameMode::Logout(AController* Exiting)
{
	const APlayerState* Leaving = Exiting ? Exiting->PlayerState.Get() : nullptr;
	Super::Logout(Exiting);
	UpdateLeader(Leaving);
	UpdateBots(Leaving);
	CancelCountdownIfNotFull(Leaving);
}

int32 AWDLobbyGameMode::CountPlayers(const APlayerState* Except, int32 Team) const
{
	int32 Count = 0;
	const AWDLobbyGameState* LobbyState = GetLobbyState();
	for (const APlayerState* PlayerState : LobbyState ? LobbyState->PlayerArray : TArray<TObjectPtr<APlayerState>>())
	{
		const AWDLobbyPlayerState* LobbyPlayer = Cast<AWDLobbyPlayerState>(PlayerState);
		if (LobbyPlayer && LobbyPlayer != Except && !LobbyPlayer->IsOnlyASpectator() && (Team == INDEX_NONE || LobbyPlayer->GetTeam() == Team))
		{
			++Count;
		}
	}
	return Count;
}

int32 AWDLobbyGameMode::GetFreeSeats(int32 Team, const APlayerState* Except) const
{
	const AWDLobbyGameState* LobbyState = GetLobbyState();
	return MaxTeamSize - CountPlayers(Except, Team) - (LobbyState ? LobbyState->GetTeamBots(Team) : 0);
}

int32 AWDLobbyGameMode::ChooseTeam()
{
	if (Mode == EWDMatchMode::Bots)
	{
		return PlayersTeam;
	}

	// 빈자리가 많은 팀, 같으면 사람이 적은 팀. 아직 팀이 없는 새 플레이어는 어느 팀에도 세지 않는다
	int32 Best = 0;
	for (int32 Team = 1; Team < NumTeams; ++Team)
	{
		const int32 Free = GetFreeSeats(Team);
		const int32 BestFree = GetFreeSeats(Best);
		if (Free > BestFree || (Free == BestFree && CountPlayers(nullptr, Team) < CountPlayers(nullptr, Best)))
		{
			Best = Team;
		}
	}

	// 빈자리가 없으면 봇이 가장 많은 팀에서 하나 빼고 그 자리에 앉힌다
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (GetFreeSeats(Best) <= 0 && LobbyState)
	{
		int32 MostBots = 0;
		for (int32 Team = 1; Team < NumTeams; ++Team)
		{
			MostBots = LobbyState->GetTeamBots(Team) > LobbyState->GetTeamBots(MostBots) ? Team : MostBots;
		}
		if (LobbyState->GetTeamBots(MostBots) > 0)
		{
			LobbyState->SetTeamBots(MostBots, LobbyState->GetTeamBots(MostBots) - 1);
			Best = MostBots;
		}
	}
	return Best;
}

void AWDLobbyGameMode::UpdateBots(const APlayerState* Leaving)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (!LobbyState)
	{
		return;
	}
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		const int32 Players = CountPlayers(Leaving, Team);
		const int32 Bots = Mode == EWDMatchMode::Bots ? MaxTeamSize - Players : FMath::Min(LobbyState->GetTeamBots(Team), MaxTeamSize - Players);
		LobbyState->SetTeamBots(Team, FMath::Max(Bots, 0));
	}
}

void AWDLobbyGameMode::CancelCountdownIfNotFull(const APlayerState* Leaving)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (LobbyState && LobbyState->IsCountingDown() && !LobbyState->IsStarting() && CountPlayers(Leaving) < GetCapacity(Mode))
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

void AWDLobbyGameMode::SelectBotSkill(AController* Player, int32 Index)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (LobbyState && !LobbyState->IsStarting() && IsLeader(Player) && Index >= 0 && Index < WDBotSkill::Num)
	{
		LobbyState->SetBotSkill(static_cast<EWDBotSkill>(Index));
	}
}

void AWDLobbyGameMode::StartMatch(AController* Player)
{
	if (IsLeader(Player))
	{
		TravelToMatch();
	}
}

void AWDLobbyGameMode::ChangeTeam(AController* Player, int32 Team)
{
	const AWDLobbyGameState* LobbyState = GetLobbyState();
	AWDLobbyPlayerState* LobbyPlayer = Player ? Player->GetPlayerState<AWDLobbyPlayerState>() : nullptr;
	if (Mode != EWDMatchMode::Normal || !LobbyState || LobbyState->IsStarting() || !LobbyPlayer || Team < 0 || Team >= NumTeams
		|| LobbyPlayer->GetTeam() == Team || GetFreeSeats(Team) <= 0)
	{
		return;
	}
	LobbyPlayer->SetTeam(Team);
	UE_LOGF(LogMultiFPS, Log, "%ls moves to team %d", *LobbyPlayer->GetPlayerName(), Team);
}

void AWDLobbyGameMode::ChangeBots(AController* Player, int32 Team, int32 Delta)
{
	AWDLobbyGameState* LobbyState = GetLobbyState();
	if (Mode != EWDMatchMode::Normal || !LobbyState || LobbyState->IsStarting() || !IsLeader(Player) || Team < 0 || Team >= NumTeams)
	{
		return;
	}
	const int32 Current = LobbyState->GetTeamBots(Team);
	LobbyState->SetTeamBots(Team, FMath::Clamp(Current + Delta, 0, Current + FMath::Max(GetFreeSeats(Team), 0)));
}

void AWDLobbyGameMode::ChooseAgent(AController* Player, const UWDAgentDefinition* Agent)
{
	const AWDLobbyGameState* LobbyState = GetLobbyState();
	AWDLobbyPlayerState* LobbyPlayer = Player ? Player->GetPlayerState<AWDLobbyPlayerState>() : nullptr;
	if (!LobbyState || LobbyState->IsStarting() || !LobbyPlayer || LobbyPlayer->GetTeam() == INDEX_NONE || !LobbyState->CanChooseAgent(LobbyPlayer, Agent))
	{
		return;
	}
	LobbyPlayer->SetAgent(Agent);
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

	// 사람도 봇도 없는 팀이 있으면 라운드가 바로 끝난다
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		if (CountPlayers(nullptr, Team) + LobbyState->GetTeamBots(Team) <= 0)
		{
			UE_LOGF(LogMultiFPS, Warning, "Team %d is empty; add a bot or a player before starting", Team);
			return;
		}
	}

	const TArray<FWDMatchMap>& Maps = GetDefault<UWDMapSettings>()->MatchMaps;
	const FString MapName = Maps.IsValidIndex(LobbyState->GetSelectedMap()) ? UWDMapSettings::GetMapName(Maps[LobbyState->GetSelectedMap()].Map) : FString();
	if (MapName.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Error, "The lobby has no match map; set Match Maps in Project Settings > Game > MultiFPS Maps");
		return;
	}

	const FName Rules = Mode == EWDMatchMode::Normal ? NormalRules : MatchRules;
	FString URL = FString::Printf(TEXT("%s?listen?%s?%s=%s?%s=%s"), *MapName, FromLobbyOption, AWDGameMode::RulesOption, *Rules.ToString(),
		WDMatchMode::Option, WDMatchMode::ToOptionValue(Mode));
	URL += FString::Printf(TEXT("?%s=%s"), WDBotSkill::Option, WDBotSkill::ToOptionValue(LobbyState->GetBotSkill()));
	// Bots 모드는 매치가 빈자리를 알아서 채운다
	for (int32 Team = 0; Mode == EWDMatchMode::Normal && Team < NumTeams; ++Team)
	{
		URL += FString::Printf(TEXT("?%s%d=%d"), WDMatchMode::TeamBotsOption, Team, LobbyState->GetTeamBots(Team));
	}

	LobbyState->SetStarting();
	UE_LOGF(LogMultiFPS, Log, "Starting the match: %ls", *URL);
	GetWorld()->ServerTravel(URL);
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
