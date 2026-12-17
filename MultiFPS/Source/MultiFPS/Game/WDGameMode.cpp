// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameMode.h"
#include "AI/WDBotController.h"
#include "AI/WDBotSquad.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Game/WDAssetPreloadSubsystem.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "EngineUtils.h"
#include "Game/WDGameState.h"
#include "Game/WDHighlight.h"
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
#include "Weapon/WDLaunchPad.h"
#include "Weapon/WDFogZone.h"
#include "Weapon/WDShieldWall.h"
#include "Weapon/WDWeaponPickup.h"
#include "Weapon/WDWeapon.h"

const TCHAR* AWDGameMode::RulesOption = TEXT("Rules");
const TCHAR* AWDGameMode::FromMenuOption = TEXT("FromMenu");

AWDGameMode::AWDGameMode()
{
	DefaultPawnClass = AWDCharacter::StaticClass();
	PlayerControllerClass = AWDPlayerController::StaticClass();
	PlayerStateClass = AWDPlayerState::StaticClass();
	GameStateClass = AWDGameState::StaticClass();
	HUDClass = AWDHUD::StaticClass();
	BotControllerClass = AWDBotController::StaticClass();
	bUseSeamlessTravel = true;
	DefaultLoadout = TSoftObjectPtr<UWDLoadout>(FSoftObjectPath(TEXT("/Game/Data/DA_Loadout_Default.DA_Loadout_Default")));
	WeaponCatalog = TSoftObjectPtr<UWDWeaponCatalog>(FSoftObjectPath(TEXT("/Game/Data/DA_WeaponCatalog.DA_WeaponCatalog")));
	BombClass = AWDBomb::StaticClass();

	// 시험용 짧은 매치와 정식 매치
	FWDRoundRules Test;
	// 로비 봇전처럼 한 진영 3라운드씩 6라운드, 대기 시간만 짧게
	Test.RoundsToWin = 4;
	Test.RoundsPerHalf = 3;
	Test.MaxRounds = 6;
	Test.bOvertime = false;
	Test.AgentSelectTime = 10.f;
	Test.BuyTime = 15.f;
	Test.RoundEndTime = 5.f;
	// 하프 첫 라운드부터 소총 한 자루를 살 수 있는 돈
	Test.StartingMoney = 4000;
	RulesPresets.Add(TEXT("Test"), Test);
	RulesPresets.Add(TEXT("Full"), FWDRoundRules());

	// 로비의 봇전 매치: 진영은 동전 던지기, 한 진영당 3라운드, 총 6라운드
	FWDRoundRules Quick;
	Quick.RoundsToWin = 4;
	Quick.RoundsPerHalf = 3;
	Quick.MaxRounds = 6;
	Quick.bOvertime = false;
	Quick.bRandomFirstAttackers = true;
	RulesPresets.Add(TEXT("Quick"), Quick);
}

void AWDGameMode::SetPlayerDefaults(APawn* PlayerPawn)
{
	Super::SetPlayerDefaults(PlayerPawn);

	AWDCharacter* Character = Cast<AWDCharacter>(PlayerPawn);
	if (!Character)
	{
		return;
	}

	// 무료 무기. 나머지는 구매 단계에 산다
	if (!LoadedDefaultLoadout)
	{
		LoadedDefaultLoadout = DefaultLoadout.LoadSynchronous();
		if (!LoadedDefaultLoadout)
		{
			UE_LOGF(LogMultiFPS, Warning, "Default loadout %ls not found; %ls spawns unarmed", *DefaultLoadout.ToString(), *Character->GetName());
		}
	}
	Character->GetEquipment()->GiveLoadout(LoadedDefaultLoadout);
	GiveAbilities(*Character);
	if (AWDPlayerState* WDPlayerState = Character->GetPlayerState<AWDPlayerState>())
	{
		WDPlayerState->SetAlive(true);
		if (bPractice)
		{
			SettleMoney(*WDPlayerState, MaxMoney);
			// 연습 봇은 사람처럼 무한 능력을 갖지 않고 라운드만큼만
			if (WDPlayerState->IsABot())
			{
				GrantRoundAbilityCharges(*Character);
			}
		}
	}
}

void AWDGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	bFromLobby = UGameplayStatics::HasOption(Options, AWDLobbyGameMode::FromLobbyOption);
	bFromMenu = UGameplayStatics::HasOption(Options, FromMenuOption);
	bPractice = UGameplayStatics::HasOption(Options, WDPractice::Option);
	MatchMode = bFromLobby ? WDMatchMode::Parse(UGameplayStatics::ParseOption(Options, WDMatchMode::Option)) : EWDMatchMode::Bots;
	BotSkill = WDBotSkill::Parse(UGameplayStatics::ParseOption(Options, WDBotSkill::Option), GetDefault<UWDBotSkillSettings>()->DefaultSkill);
	FixedTeamBots.Reset();
	for (int32 Team = 0; bFromLobby && MatchMode == EWDMatchMode::Normal && Team < NumTeams; ++Team)
	{
		FixedTeamBots.Add(FMath::Clamp(UGameplayStatics::GetIntOption(Options, FString::Printf(TEXT("%s%d"), WDMatchMode::TeamBotsOption, Team), 0), 0, MaxTeamSize));
	}

	// URL이 요청한 값이되 팀 정원을 넘지 않게 한다. Bots 로비에서 왔으면 플레이어 팀 정원까지만
	if (GameSession)
	{
		const bool bOneTeam = bFromLobby && MatchMode == EWDMatchMode::Bots;
		GameSession->MaxPlayers = FMath::Min(GameSession->MaxPlayers, bOneTeam ? MaxTeamSize : MaxTeamSize * NumTeams);
	}

	const FString RulesName = UGameplayStatics::ParseOption(Options, RulesOption);
	const FName PresetName = RulesName.IsEmpty() ? DefaultRules : FName(*RulesName);
	if (const FWDRoundRules* Preset = RulesPresets.Find(PresetName))
	{
		Rules = *Preset;
	}
	else
	{
		UE_LOGF(LogMultiFPS, Warning, "No rules preset %ls; playing the full rules", *PresetName.ToString());
		Rules = FWDRoundRules();
	}
	UE_LOGF(LogMultiFPS, Log, "Rules %ls: first to %d rounds, sides swap after %d, overtime %ls, at most %d rounds%ls", *PresetName.ToString(), Rules.RoundsToWin,
		Rules.RoundsPerHalf, Rules.bOvertime ? TEXT("on") : TEXT("off"), Rules.MaxRounds, bPractice ? TEXT(" (practice range)") : TEXT(""));
}

void AWDGameMode::InitGameState()
{
	Super::InitGameState();

	LoadWeaponCatalog();
	LoadAgents();
	LoadedDefaultLoadout = DefaultLoadout.LoadSynchronous();
	// 첫 폭탄은 생기는 프레임에 바로 주어져 AWDBomb::BeginPlay의 미리 읽기가 늦다
	if (const AWDBomb* Bomb = BombClass.GetDefaultObject())
	{
		TArray<FSoftObjectPath> Paths;
		UWDAssetPreloadSubsystem::AddWeaponAssets(Bomb->CarriedWeaponClass, Paths);
		UWDAssetPreloadSubsystem::Preload(this, MoveTemp(Paths));
	}
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetMaxTeamImbalance(MaxTeamImbalance);
		WDGameState->SetMaxTeamSize(MaxTeamSize);
		WDGameState->SetPractice(bPractice);
	}
}

void AWDGameMode::LoadWeaponCatalog()
{
	UWDWeaponCatalog* Catalog = WeaponCatalog.IsNull() ? nullptr : WeaponCatalog.LoadSynchronous();
	if (!Catalog)
	{
		UE_LOGF(LogMultiFPS, Warning, "Weapon catalog %ls not found; everyone spawns with the default loadout", *WeaponCatalog.ToString());
		return;
	}
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetWeaponCatalog(Catalog);
	}
}

namespace
{
	AWDCharacter* GetSoldierOf(const AController& Controller)
	{
		return Cast<AWDCharacter>(Controller.GetPawn());
	}
}

void AWDGameMode::HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer)
{
	// 새 로그인과 심리스 트래블로 오는 플레이어 모두에게 실행된다 (PostLogin과 다르다).
	// 폰이 스폰되기 전에 팀을 정해 첫 빙의부터 유효하게 한다.
	if (AWDPlayerState* WDPlayerState = NewPlayer ? NewPlayer->GetPlayerState<AWDPlayerState>() : nullptr)
	{
		if (WDPlayerState->GetGenericTeamId() == FGenericTeamId::NoTeam)
		{
			const uint8 TeamIndex = ChooseTeamFor(WDPlayerState);
			WDPlayerState->SetGenericTeamId(FGenericTeamId(TeamIndex));
			UE_LOGF(LogMultiFPS, Log, "Assigned %ls to team %d", *WDPlayerState->GetPlayerName(), TeamIndex);
		}

		// 돈은 심리스 트래블로 넘어오지 않으므로 매 매치를 여기서 시작한다
		WDPlayerState->SetMoney(Rules.StartingMoney);
	}

	Super::HandleStartingNewPlayer_Implementation(NewPlayer);

	UpdateBots();
}

void AWDGameMode::Logout(AController* Exiting)
{
	if (const AWDPlayerState* ExitingState = Exiting ? Exiting->GetPlayerState<AWDPlayerState>() : nullptr)
	{
		NotifySpectatorsOfLoss(ExitingState);
	}

	if (AWDBotController* Bot = Cast<AWDBotController>(Exiting))
	{
		Bots.Remove(Bot);
		Super::Logout(Exiting);
		return;
	}

	Super::Logout(Exiting);
	UpdateBots(Exiting);

	// 나가는 사람과 그 병사는 이 다음에 사라질 때까지 센다
	GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		BalanceTeams();
		CheckElimination();
	}));
}

EWDTeamChangeResult AWDGameMode::RequestTeamChange(AController* Controller, int32 Team)
{
	const AWDGameState* WDGameState = GetWDGameState();
	AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	if (!WDGameState || !WDPlayerState)
	{
		return EWDTeamChangeResult::NoSuchTeam;
	}

	EWDTeamChangeResult Result = bFromLobby ? EWDTeamChangeResult::Locked : WDGameState->CheckTeamChange(WDPlayerState, Team);
	const double Now = GetWorld()->GetTimeSeconds();
	if (Result == EWDTeamChangeResult::Changed && WDPlayerState->GetTeamChangeTime() >= 0.0 && Now - WDPlayerState->GetTeamChangeTime() < TeamChangeCooldown)
	{
		Result = EWDTeamChangeResult::TooSoon;
	}
	if (Result != EWDTeamChangeResult::Changed)
	{
		UE_LOGF(LogMultiFPS, Log, "%ls cannot move to team %d: %ls", *WDPlayerState->GetPlayerName(), Team, *UEnum::GetDisplayValueAsText(Result).ToString());
		return Result;
	}

	WDPlayerState->SetTeamChangeTime(Now);
	MoveToTeam(*Controller, Team, false);
	return Result;
}

void AWDGameMode::MoveToTeam(AController& Controller, int32 Team, bool bBalancing)
{
	AWDPlayerState* WDPlayerState = Controller.GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return;
	}
	const int32 OldTeam = WDPlayerState->GetTeamIndex();

	// 살아 있는 병사는 사망 없이 빠지고, 죽은 병사는 라운드가 끝날 때까지 시체로 남는다
	AWDCharacter* Soldier = GetSoldierOf(Controller);
	if (Soldier && !Soldier->IsDead())
	{
		Controller.UnPossess();
		Soldier->Destroy();
	}

	// 그 사람을 관전하던 사람은 옛 팀 소속이다
	NotifySpectatorsOfLoss(WDPlayerState);

	WDPlayerState->SetGenericTeamId(FGenericTeamId(static_cast<uint8>(Team)));

	if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(&Controller))
	{
		// 옛 팀의 팀원
		if (PlayerController->GetSpectatedPlayer())
		{
			PlayerController->HandleSpectatedPlayerLost();
		}
		PlayerController->ClientTeamChangeResult(bBalancing ? EWDTeamChangeResult::Balanced : EWDTeamChangeResult::Changed, static_cast<uint8>(Team));
	}
	UE_LOGF(LogMultiFPS, Log, "%ls moved from team %d to team %d%ls", *WDPlayerState->GetPlayerName(), OldTeam, Team, bBalancing ? TEXT(" to even the teams") : TEXT(""));

	// 구매 단계면 이번 라운드를 새 진영에서 플레이한다
	APlayerController* PlayerController = Cast<APlayerController>(&Controller);
	if (!Controller.GetPawn() && (PlayerController ? PlayerCanRestart(PlayerController) : GetWDGameState() && GetWDGameState()->IsBuyPhase()))
	{
		RestartPlayer(&Controller);
	}

	UpdateBots();
	CheckElimination();
}

void AWDGameMode::BalanceTeams(const AController* Preferred)
{
	const AWDGameState* WDGameState = GetWDGameState();
	// 로비의 팀은 그대로 두고 봇이 인원을 맞춘다
	if (!WDGameState || HasMatchEnded() || bFromLobby)
	{
		return;
	}
	// 한 번에 한 명씩 옮긴다. 매번 차이가 줄어 반드시 끝난다
	while (true)
	{
		const TArray<int32> Counts = WDGameState->GetTeamPlayerCounts();
		if (Counts.Num() < 2)
		{
			return;
		}
		int32 Largest = 0;
		int32 Smallest = 0;
		for (int32 Team = 1; Team < Counts.Num(); ++Team)
		{
			Largest = Counts[Team] > Counts[Largest] ? Team : Largest;
			Smallest = Counts[Team] < Counts[Smallest] ? Team : Smallest;
		}
		if (Counts[Largest] - Counts[Smallest] <= MaxTeamImbalance)
		{
			return;
		}

		AController* Chosen = nullptr;
		int64 ChosenRank = -1;
		for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APlayerController* Candidate = It->Get();
			const AWDPlayerState* CandidateState = Candidate ? Candidate->GetPlayerState<AWDPlayerState>() : nullptr;
			const AWDCharacter* Soldier = Candidate ? GetSoldierOf(*Candidate) : nullptr;
			if (!CandidateState || CandidateState->IsOnlyASpectator() || CandidateState->GetTeamIndex() != Largest || (Soldier && !Soldier->IsDead()))
			{
				continue;
			}
			const int64 Rank = (Candidate == Preferred ? (int64(1) << 40) : 0) + FMath::Max(CandidateState->GetStartTime(), 0);
			if (Rank > ChosenRank)
			{
				Chosen = Candidate;
				ChosenRank = Rank;
			}
		}
		if (!Chosen)
		{
			UE_LOGF(LogMultiFPS, Verbose, "Teams uneven (%d against %d); the next player of team %d to die moves", Counts[Largest], Counts[Smallest], Largest);
			return;
		}
		MoveToTeam(*Chosen, Smallest, true);
	}
}

void AWDGameMode::GetSeamlessTravelActorList(bool bToTransition, TArray<AActor*>& ActorList)
{
	Super::GetSeamlessTravelActorList(bToTransition, ActorList);

	// 봇은 매치마다 새로 만들어 PlayerState가 컨트롤러 없이 도착하므로 제외한다.
	// 게임 상태는 전환 맵까지 같이 가므로 PlayerArray에서도 빼야 한다. 남겨 두면 옛 맵과 함께 지워진 칸이 null이 되어
	// 전환 맵을 떠날 때 AGameStateBase::SeamlessTravelTransitionCheckpoint가 터진다
	AGameStateBase* TravelingState = GameState;
	ActorList.RemoveAll([TravelingState](AActor* Actor)
	{
		APlayerState* PlayerState = Cast<APlayerState>(Actor);
		if (!PlayerState || !PlayerState->IsABot())
		{
			return false;
		}
		if (TravelingState)
		{
			TravelingState->RemovePlayerState(PlayerState);
		}
		return true;
	});
}

bool AWDGameMode::ShouldSpawnAtStartSpot(AController* Player)
{
	// 기본 구현은 컨트롤러의 첫 스타트 지점을 재사용해 모든 리스폰이 같은 자리가 된다
	return false;
}

AActor* AWDGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	const AWDPlayerState* WDPlayerState = Player ? Player->GetPlayerState<AWDPlayerState>() : nullptr;
	const int32 Team = WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
	if (Team == INDEX_NONE)
	{
		return Super::ChoosePlayerStart_Implementation(Player);
	}

	// 산 폰이 서 있지 않으면 비어 있다
	const auto IsOccupied = [this](const APlayerStart* Start)
	{
		for (TActorIterator<APawn> PawnIt(GetWorld()); PawnIt; ++PawnIt)
		{
			const AWDCharacter* Character = Cast<AWDCharacter>(*PawnIt);
			if (!(Character && Character->IsDead()) && FVector::DistSquared(PawnIt->GetActorLocation(), Start->GetActorLocation()) < FMath::Square(SpawnClearRadius))
			{
				return true;
			}
		}
		return false;
	};

	const AWDGameState* WDGameState = GetWDGameState();
	const FName TeamTag = WDGameState && WDGameState->IsAttacking(Team) ? AWDGameState::AttackStartTag : AWDGameState::DefenseStartTag;
	TArray<APlayerStart*> TeamStarts;
	TArray<APlayerStart*> FreeStarts;
	for (TActorIterator<APlayerStart> It(GetWorld()); It; ++It)
	{
		APlayerStart* Start = *It;
		if (Start->PlayerStartTag != TeamTag)
		{
			continue;
		}
		TeamStarts.Add(Start);
		if (!IsOccupied(Start))
		{
			FreeStarts.Add(Start);
		}
	}

	const TArray<APlayerStart*>& Candidates = FreeStarts.IsEmpty() ? TeamStarts : FreeStarts;
	if (Candidates.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Warning, "No PlayerStart tagged %ls in %ls", *TeamTag.ToString(), *GetWorld()->GetMapName());
		return Super::ChoosePlayerStart_Implementation(Player);
	}
	return Candidates[FMath::RandRange(0, Candidates.Num() - 1)];
}

bool AWDGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	// 라운드 중에는 구매 단계에만. 나머지는 StartRound가 스폰한다
	const AWDGameState* WDGameState = GetWDGameState();
	return Super::PlayerCanRestart_Implementation(Player) && !(IsMatchInProgress() && !(WDGameState && WDGameState->IsBuyPhase()));
}

bool AWDGameMode::ReadyToStartMatch_Implementation()
{
	if (bDelayedStart)
	{
		return false;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	if (NumPlayers + NumBots < MinPlayersToStart)
	{
		WarmupEndTime = -1.0;
		if (AWDGameState* WDGameState = GetWDGameState())
		{
			WDGameState->SetPhaseEndTime(-1.0);
		}
		return false;
	}

	if (WarmupEndTime < 0.0)
	{
		WarmupEndTime = Now + WarmupTime;
		if (AWDGameState* WDGameState = GetWDGameState())
		{
			WDGameState->SetPhaseEndTime(WarmupEndTime);
		}
		UE_LOGF(LogMultiFPS, Log, "Warmup: match starts in %.0f s", WarmupTime);
	}
	return Now >= WarmupEndTime;
}

void AWDGameMode::HandleMatchIsWaitingToStart()
{
	// Super가 이미 ReadyToStartMatch를 물어 워밍업을 시작할 수 있다
	WarmupEndTime = -1.0;
	Super::HandleMatchIsWaitingToStart();

	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->ResetScores(NumTeams, Rules.RoundsToWin);
	}
	UpdateBots();
}

void AWDGameMode::HandleMatchHasStarted()
{
	// 모두 도착했고 아직 병사가 없으므로 누구든 옮길 수 있다
	BalanceTeams();
	FirstAttackers = Rules.bRandomFirstAttackers ? FMath::RandRange(0, NumTeams - 1) : 0;
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->ResetScores(NumTeams, Rules.RoundsToWin);
	}

	// 라운드가 아직 없어 아무도 스폰하지 않는다 (PlayerCanRestart). 첫 라운드가 스폰한다.
	// 게임 상태는 이 함수가 끝난 뒤에야 매치 진행 중임을 알고 구매가 그것을 검사하므로 라운드는 다음 틱에 시작한다.
	Super::HandleMatchHasStarted();
	GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::StartAgentSelect);
}

void AWDGameMode::HandleMatchHasEnded()
{
	Super::HandleMatchHasEnded();

	FTimerManager& TimerManager = GetWorldTimerManager();
	TimerManager.ClearTimer(RoundTimer);

	float PostMatchTime = PostMatchDuration;
	if (AWDGameState* WDGameState = GetWDGameState())
	{
		// MVP 하이라이트: 이긴 팀 MVP(무승부면 팀마다 — 화면마다 내 팀 MVP를 세운다)의 매치 최고 장면을 모든 화면이 같은 서버 시각에 튼다
		UWDHighlightRecorder* Recorder = bPractice ? nullptr : GetWorld()->GetSubsystem<UWDHighlightRecorder>();
		if (Recorder)
		{
			// 라운드 도중 끝난 매치(항복 · 치트)는 그 라운드도 센다
			Recorder->EndRound(nullptr);
			TArray<FWDHighlightClip> Clips;
			for (int32 Team = 0; Team < NumTeams; ++Team)
			{
				const int32 Winner = WDGameState->GetWinningTeam();
				const AWDPlayerState* Mvp = Winner == INDEX_NONE || Winner == Team ? WDGameState->GetMatchMvp(Team) : nullptr;
				if (const FWDHighlightClip* Best = Mvp ? Recorder->FindBestClip(*Mvp) : nullptr)
				{
					FWDHighlightClip& Clip = Clips.Add_GetRef(*Best);
					Clip.StartTime = GetWorld()->GetTimeSeconds() + HighlightDelay;
					PostMatchTime = FMath::Max(PostMatchTime, HighlightDelay + Clip.GetPlaybackLength() + HighlightTail);
					UE_LOGF(LogMultiFPS, Log, "MVP highlight: %ls round %d, %.1fs clip (%.1fs playback), %d tracks, %d shots, %d kills, score %d",
						*Mvp->GetPlayerName(), Clip.Round, Clip.Duration, Clip.GetPlaybackLength(), Clip.Tracks.Num(), Clip.Shots.Num(), Clip.Kills.Num(), Clip.Score);
				}
			}
			WDGameState->SetHighlights(MoveTemp(Clips));
		}

		// 팀에 속한 모두(봇 제외)가 결과와 경험치를 받는다
		const int32 WinningTeam = WDGameState->GetWinningTeam();
		for (APlayerState* Player : WDGameState->PlayerArray)
		{
			AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
			if (!WDPlayer || WDPlayer->IsABot() || WDPlayer->GetTeamIndex() == INDEX_NONE)
			{
				continue;
			}
			FWDMatchProgress Result;
			Result.Result = WinningTeam == INDEX_NONE ? EWDMatchResult::Draw
				: WDPlayer->GetTeamIndex() == WinningTeam ? EWDMatchResult::Victory : EWDMatchResult::Defeat;
			Result.Experience = MatchExperience + (Result.Result == EWDMatchResult::Victory ? VictoryExperience : 0);
			WDPlayer->AddMatchProgress(Result);
			UE_LOGF(LogMultiFPS, Log, "%ls: %d experience this match, level %d", *WDPlayer->GetPlayerName(), WDPlayer->GetMatchProgress().Experience, WDPlayer->GetPlayerLevel());
		}

		WDGameState->SetPhaseEndTime(GetWorld()->GetTimeSeconds() + PostMatchTime);
	}
	TimerManager.SetTimer(RestartTimer, this, &ThisClass::FinishMatch, FMath::Max(PostMatchTime, KINDA_SMALL_NUMBER), false);
}

void AWDGameMode::FinishMatch()
{
	const FString Lobby = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->LobbyMap);
	if (bFromLobby && !Lobby.IsEmpty())
	{
		// 같은 모드 · 봇 수 · 난이도로 로비를 다시 연다
		FString URL = FString::Printf(TEXT("%s?listen?%s=%s?%s=%s"), *Lobby, WDMatchMode::Option, WDMatchMode::ToOptionValue(MatchMode),
			WDBotSkill::Option, WDBotSkill::ToOptionValue(BotSkill));
		for (int32 Team = 0; Team < FixedTeamBots.Num(); ++Team)
		{
			URL += FString::Printf(TEXT("?%s%d=%d"), WDMatchMode::TeamBotsOption, Team, FixedTeamBots[Team]);
		}
		UE_LOGF(LogMultiFPS, Log, "Match over; back to the lobby");
		GetWorld()->ServerTravel(URL);
		return;
	}
	const FString MainMenu = UWDMapSettings::GetMapName(GetDefault<UWDMapSettings>()->MainMenuMap);
	if (bFromMenu && !MainMenu.IsEmpty())
	{
		UE_LOGF(LogMultiFPS, Log, "Match over; back to the main menu");
		GetWorld()->ServerTravel(MainMenu);
		return;
	}
	RestartGame();
}

void AWDGameMode::FinishMatch(int32 WinningTeam)
{
	if (!IsMatchInProgress())
	{
		return;
	}

	if (AWDGameState* WDGameState = GetWDGameState())
	{
		WDGameState->SetWinningTeam(WinningTeam);
	}
	UE_LOGF(LogMultiFPS, Log, "Match over: %ls", WinningTeam == INDEX_NONE ? TEXT("draw") : *(AWDGameState::GetTeamName(WinningTeam).ToString() + TEXT(" wins")));
	EndMatch();
}

int32 AWDGameMode::GetDefendingTeam() const
{
	const AWDGameState* WDGameState = GetWDGameState();
	return WDGameState ? GetOpponent(WDGameState->GetRound().AttackingTeam) : INDEX_NONE;
}

int32 AWDGameMode::GetAttackingTeam(int32 Number) const
{
	const int32 RegulationRounds = 2 * Rules.RoundsPerHalf;
	const int32 Swaps = Number <= RegulationRounds ? (Number - 1) / Rules.RoundsPerHalf : Number - RegulationRounds - 1;
	return (FirstAttackers + Swaps) % NumTeams;
}

void AWDGameMode::StartRound()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !IsMatchInProgress())
	{
		return;
	}
	FTimerManager& TimerManager = GetWorldTimerManager();
	TimerManager.ClearTimer(RoundTimer);

	bRoundHadKill = false;
	for (TWeakObjectPtr<AWDPlayerState>& Lone : LoneSurvivors)
	{
		Lone.Reset();
	}

	const FWDRoundInfo Previous = WDGameState->GetRound();
	FWDRoundInfo Next;
	Next.Phase = EWDRoundPhase::Buy;
	Next.Number = Previous.Number + 1;
	Next.AttackingTeam = GetAttackingTeam(Next.Number);
	Next.bOvertime = Rules.bOvertime && Next.Number > 2 * Rules.RoundsPerHalf;
	// 먼저 설정한다. 아래 스폰은 새 진영을 따르고 PlayerCanRestart는 구매 단계를 따른다
	const double Now = GetWorld()->GetTimeSeconds();
	WDGameState->SetRound(Next, Now + Rules.BuyTime);
	if (UWDHighlightRecorder* Recorder = bPractice ? nullptr : GetWorld()->GetSubsystem<UWDHighlightRecorder>())
	{
		Recorder->BeginRound(Next.Number);
	}

	// 하프 안에서는 무기를 가져간다. 진영을 바꾸면 모두 하프의 돈으로 새로 시작한다
	const bool bFreshStart = Previous.Number == 0 || Next.AttackingTeam != Previous.AttackingTeam;
	if (bFreshStart)
	{
		for (int32& Streak : LossStreaks)
		{
			Streak = 0;
		}
	}

	TArray<AController*> Fighters;
	GatherFighters(Fighters);

	if (AWDBomb* OldBomb = WDGameState->GetBomb())
	{
		WDGameState->SetBomb(nullptr);
		OldBomb->Destroy();
	}
	for (TActorIterator<AWDWeaponPickup> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
	for (TActorIterator<AWDShieldWall> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
	for (TActorIterator<AWDLaunchPad> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}
	for (TActorIterator<AWDFogZone> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}

	// 지난 라운드의 시체와 이어받지 않는 병사를 치운다
	for (AController* Controller : Fighters)
	{
		APawn* Pawn = Controller->GetPawn();
		const AWDCharacter* Soldier = Cast<AWDCharacter>(Pawn);
		if (Pawn && (bFreshStart || !Soldier || Soldier->IsDead()))
		{
			Controller->UnPossess();
			Pawn->Destroy();
		}
	}
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		if (It->IsDead() && !It->GetController())
		{
			It->Destroy();
		}
	}

	PendingRespawns.Reset();
	PendingRespawnRound = Next.Number;
	bPendingFreshStart = bFreshStart;
	for (AController* Controller : Fighters)
	{
		if (AWDPlayerState* WDPlayerState = Controller->GetPlayerState<AWDPlayerState>())
		{
			WDPlayerState->ResetVitals();
			if (bFreshStart)
			{
				WDPlayerState->SetMoney(Next.bOvertime ? Rules.OvertimeMoney : Rules.StartingMoney);
				WDPlayerState->ResetAbilityCharges();
				WDPlayerState->SetArmor(0.f, 0.f);
			}
		}
		APawn* Survivor = Controller->GetPawn();
		if (!Survivor)
		{
			if (Controller->IsPlayerController())
			{
				PendingRespawns.Insert(Controller, 0);
			}
			else
			{
				PendingRespawns.Add(Controller);
			}
			continue;
		}
		// 진영 스폰으로 되돌리고 스폰이 바라보는 방향을 보게 한다
		if (const AActor* Start = ChoosePlayerStart(Controller))
		{
			const FRotator Facing(0.f, Start->GetActorRotation().Yaw, 0.f);
			Survivor->TeleportTo(Start->GetActorLocation(), Facing, false, true);
			Controller->SetControlRotation(Facing);
			if (APlayerController* PlayerController = Cast<APlayerController>(Controller))
			{
				PlayerController->ClientSetRotation(Facing, true);
			}
		}
	}

	// 구매 시간은 지금부터 잰다(스폰을 나눠도 SetRound에 준 끝 시각과 맞음)
	TimerManager.SetTimer(RoundTimer, this, &ThisClass::BeginCombat, FMath::Max(Rules.BuyTime, KINDA_SMALL_NUMBER), false);
	UE_LOGF(LogMultiFPS, Log, "Round %d%ls: %ls attacks", Next.Number, Next.bOvertime ? TEXT(" (overtime)") : TEXT(""),
		*AWDGameState::GetTeamName(Next.AttackingTeam).ToString());
	ContinueRoundRespawns();
}

void AWDGameMode::GatherFighters(TArray<AController*>& OutFighters) const
{
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		AController* Controller = It->Get();
		const AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
		if (WDPlayerState && !WDPlayerState->IsOnlyASpectator() && WDPlayerState->GetTeamIndex() != INDEX_NONE)
		{
			OutFighters.Add(Controller);
		}
	}
}

void AWDGameMode::ContinueRoundRespawns()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !IsMatchInProgress() || WDGameState->GetRound().Number != PendingRespawnRound)
	{
		PendingRespawns.Reset();
		return;
	}

	int32 Spawned = 0;
	while (!PendingRespawns.IsEmpty() && Spawned < RespawnsPerTick)
	{
		AController* Controller = PendingRespawns[0].Get();
		PendingRespawns.RemoveAt(0);
		// 그사이 나갔거나 팀 이동 등으로 이미 폰이 생겼으면 건너뛴다
		if (Controller && !Controller->GetPawn())
		{
			RestartPlayer(Controller);
			++Spawned;
		}
	}

	if (PendingRespawns.IsEmpty())
	{
		FinishRoundSetup();
	}
	else
	{
		GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::ContinueRoundRespawns);
	}
}

void AWDGameMode::FinishRoundSetup()
{
	TArray<AController*> Fighters;
	GatherFighters(Fighters);

	bool bTeamHasBots[NumTeams] = {};
	for (AController* Controller : Fighters)
	{
		if (AWDCharacter* Soldier = Cast<AWDCharacter>(Controller->GetPawn()))
		{
			GrantRoundAbilityCharges(*Soldier);
		}
		const int32 Team = Controller->GetPlayerState<AWDPlayerState>()->GetTeamIndex();
		if (Cast<AWDBotController>(Controller) && Team >= 0 && Team < NumTeams)
		{
			bTeamHasBots[Team] = true;
		}
	}
	// 봇은 팀 단위로 산다: 분대가 팀 돈을 보고 풀바이 · 에코 등을 정한다
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		UWDBotSquad* Squad = bTeamHasBots[Team] ? GetBotSquad(Team) : nullptr;
		if (Squad)
		{
			Squad->BuyForRound(bPendingFreshStart);
		}
	}
	SpawnBomb();
}

void AWDGameMode::BeginCombat()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !WDGameState->IsBuyPhase())
	{
		return;
	}
	// 산 무기와 방어구는 구매 중에만 되팔 수 있다
	for (TActorIterator<AWDWeapon> It(GetWorld()); It; ++It)
	{
		It->SetPurchase(0, nullptr);
	}
	for (APlayerState* Player : GameState->PlayerArray)
	{
		if (AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player))
		{
			WDPlayer->SetArmorPurchase(INDEX_NONE);
		}
	}

	FWDRoundInfo Next = WDGameState->GetRound();
	Next.Phase = EWDRoundPhase::Combat;
	WDGameState->SetRound(Next, GetWorld()->GetTimeSeconds() + Rules.RoundTime);
	GetWorldTimerManager().SetTimer(RoundTimer, this, &ThisClass::HandleRoundTimeUp, Rules.RoundTime, false);

	// 구매하는 사이 팀이 비었을 수 있다
	CheckElimination();
}

void AWDGameMode::HandleRoundTimeUp()
{
	if (GetWDGameState())
	{
		EndRound(GetDefendingTeam(), EWDRoundEndReason::TimeUp);
	}
}

void AWDGameMode::CheckElimination()
{
	// 연습장은 전멸해도 끝나지 않는다
	const AWDGameState* WDGameState = GetWDGameState();
	if (bPractice || !IsMatchInProgress() || !WDGameState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		return;
	}

	int32 Members[NumTeams] = {};
	int32 Living[NumTeams] = {};
	AWDPlayerState* LastLiving[NumTeams] = {};
	for (FConstControllerIterator It = GetWorld()->GetControllerIterator(); It; ++It)
	{
		const AController* Controller = It->Get();
		const AWDPlayerState* WDPlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
		const int32 Team = WDPlayerState && !WDPlayerState->IsOnlyASpectator() ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
		if (Team < 0 || Team >= NumTeams)
		{
			continue;
		}
		++Members[Team];
		const AWDCharacter* Soldier = GetSoldierOf(*Controller);
		if (Soldier && !Soldier->IsDead())
		{
			++Living[Team];
			LastLiving[Team] = Controller->GetPlayerState<AWDPlayerState>();
		}
	}

	// 처음 두 명 이상이던 팀에서 적이 남은 채 혼자 남으면 클러치 후보(이기면 EndRound가 센다)
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		if (Living[Team] == 1 && Members[Team] >= 2 && Living[GetOpponent(Team)] > 0 && !LoneSurvivors[Team].IsValid())
		{
			LoneSurvivors[Team] = LastLiving[Team];
		}
	}

	// 플레이어가 없는 팀은 전멸로 지지 않는다. 동시에 전멸하면 수비 팀이 이긴다.
	// 설치 뒤에는 공격 팀이 몇 명 남았든 수비 팀이 해체해야 한다.
	const int32 Defenders = GetDefendingTeam();
	const int32 Attackers = GetOpponent(Defenders);
	const bool bAttackersOut = Members[Attackers] > 0 && Living[Attackers] == 0 && !WDGameState->GetRound().bBombPlanted;
	const bool bDefendersOut = Members[Defenders] > 0 && Living[Defenders] == 0;
	if (bAttackersOut)
	{
		EndRound(Defenders, EWDRoundEndReason::Eliminated);
	}
	else if (bDefendersOut)
	{
		EndRound(Attackers, EWDRoundEndReason::Eliminated);
	}
}

void AWDGameMode::EndRound(int32 Winner, EWDRoundEndReason Reason)
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!IsMatchInProgress() || !WDGameState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		return;
	}

	if (AWDBomb* Bomb = WDGameState->GetBomb())
	{
		Bomb->Freeze();
	}
	WDGameState->AddRoundRecord({ Winner, Reason });
	WDGameState->AddTeamScore(Winner, 1);
	AWDPlayerState* Lone = Winner >= 0 && Winner < NumTeams ? LoneSurvivors[Winner].Get() : nullptr;
	if (Lone)
	{
		Lone->AddClutch();
	}
	if (UWDHighlightRecorder* Recorder = GetWorld()->GetSubsystem<UWDHighlightRecorder>())
	{
		Recorder->EndRound(Lone);
	}
	PayRoundIncome(Winner);
	// 둘 다 1라운드 모자란 경우: 한 팀이 2라운드 앞설 때까지 이어진다
	if (Rules.bOvertime)
	{
		const int32 Lower = FMath::Min(WDGameState->GetTeamScore(0), WDGameState->GetTeamScore(1));
		if (Lower >= Rules.RoundsToWin - 1)
		{
			WDGameState->SetScoreToWin(FMath::Max(WDGameState->GetScoreToWin(), Lower + 2));
		}
	}

	FWDRoundInfo Next = WDGameState->GetRound();
	Next.Phase = EWDRoundPhase::RoundEnd;
	Next.Winner = Winner;
	Next.EndReason = Reason;
	WDGameState->SetRound(Next, GetWorld()->GetTimeSeconds() + Rules.RoundEndTime);
	UE_LOGF(LogMultiFPS, Log, "Round %d to %ls (%ls): %d - %d", Next.Number, *AWDGameState::GetTeamName(Winner).ToString(),
		*UEnum::GetDisplayValueAsText(Reason).ToString(), WDGameState->GetTeamScore(0), WDGameState->GetTeamScore(1));

	GetWorldTimerManager().SetTimer(RoundTimer, this, &ThisClass::HandleRoundEndOver, FMath::Max(Rules.RoundEndTime, KINDA_SMALL_NUMBER), false);
}

void AWDGameMode::SpawnBomb()
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || !BombClass || !AWDBombSite::HasAny(GetWorld()))
	{
		return;
	}

	TArray<AWDCharacter*> Candidates;
	for (TActorIterator<AWDCharacter> It(GetWorld()); It; ++It)
	{
		const AWDPlayerState* WDPlayerState = It->GetPlayerState<AWDPlayerState>();
		if (!It->IsDead() && WDPlayerState && WDGameState->IsAttacking(WDPlayerState->GetTeamIndex()))
		{
			Candidates.Add(*It);
		}
	}
	if (Candidates.IsEmpty())
	{
		return;
	}
	SpawnBombFor(*Candidates[FMath::RandRange(0, Candidates.Num() - 1)]);
}

void AWDGameMode::HandleBombPlanted(AWDBomb& Bomb, AWDCharacter& Planter)
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!IsMatchInProgress() || !WDGameState || WDGameState->GetRound().Phase != EWDRoundPhase::Combat)
	{
		return;
	}

	// 도화선이 라운드 시간을 대신한다
	FWDRoundInfo Next = WDGameState->GetRound();
	Next.bBombPlanted = true;
	WDGameState->SetRound(Next, Bomb.GetDetonateTime());
	GetWorldTimerManager().ClearTimer(RoundTimer);

	for (APlayerState* Player : GameState->PlayerArray)
	{
		AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
		if (WDPlayer && WDGameState->IsAttacking(WDPlayer->GetTeamIndex()))
		{
			RewardPlayer(WDPlayer, EWDRewardReason::BombPlanted);
		}
	}
	AWDPlayerState* PlanterState = Planter.GetPlayerState<AWDPlayerState>();
	AddUltimatePoints(PlanterState, UltimatePointsPerBombObjective);
	if (PlanterState)
	{
		PlanterState->AddBombPlant();
	}
	UE_LOGF(LogMultiFPS, Log, "Bomb planted by %ls", PlanterState ? *PlanterState->GetPlayerName() : *Planter.GetName());
}

void AWDGameMode::HandleBombDefused(AWDBomb& Bomb, AWDCharacter& Defuser)
{
	AWDPlayerState* DefuserState = Defuser.GetPlayerState<AWDPlayerState>();
	AddUltimatePoints(DefuserState, UltimatePointsPerBombObjective);
	if (DefuserState && !bPractice)
	{
		DefuserState->AddBombDefuse();
	}
	if (bPractice)
	{
		FinishPracticeBomb();
	}
	else if (GetWDGameState())
	{
		EndRound(GetDefendingTeam(), EWDRoundEndReason::Defused);
	}
}

void AWDGameMode::HandleBombDetonated(AWDBomb& Bomb)
{
	if (bPractice)
	{
		FinishPracticeBomb();
	}
	else if (const AWDGameState* WDGameState = GetWDGameState())
	{
		EndRound(WDGameState->GetRound().AttackingTeam, EWDRoundEndReason::Detonated);
	}
}

void AWDGameMode::HandleRoundEndOver()
{
	const AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState)
	{
		return;
	}
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		if (WDGameState->GetTeamScore(Team) >= WDGameState->GetScoreToWin())
		{
			FinishMatch(Team);
			return;
		}
	}
	if (Rules.MaxRounds > 0 && WDGameState->GetRound().Number >= Rules.MaxRounds)
	{
		const int32 Lead = WDGameState->GetTeamScore(0) - WDGameState->GetTeamScore(1);
		FinishMatch(Lead > 0 ? 0 : Lead < 0 ? 1 : INDEX_NONE);
		return;
	}
	StartRound();
}

AWDGameState* AWDGameMode::GetWDGameState() const
{
	return GetGameState<AWDGameState>();
}

UWDBotSquad* AWDGameMode::GetBotSquad(int32 Team)
{
	AWDGameState* WDGameState = GetWDGameState();
	if (!WDGameState || Team < 0 || Team >= NumTeams)
	{
		return nullptr;
	}
	if (BotSquads.Num() < NumTeams)
	{
		BotSquads.SetNum(NumTeams);
	}
	if (!BotSquads[Team])
	{
		BotSquads[Team] = NewObject<UWDBotSquad>(this);
		BotSquads[Team]->Init(*this, *WDGameState, Team);
	}
	return BotSquads[Team];
}

void AWDGameMode::CharacterDied(AWDCharacter* Victim, AActor* DamageInstigator, AActor* DamageCauser)
{
	if (!Victim)
	{
		return;
	}

	if (AWDBomb* Bomb = GetWDGameState() ? GetWDGameState()->GetBomb() : nullptr)
	{
		Bomb->HandleCharacterDied(*Victim);
	}

	AWDPlayerState* VictimState = Victim->GetPlayerState<AWDPlayerState>();
	// 폭탄 폭발은 누구의 킬도 아니다
	const bool bBomb = Cast<AWDBomb>(DamageCauser) != nullptr;
	AWDPlayerState* KillerState = bBomb ? nullptr : Cast<AWDPlayerState>(DamageInstigator);
	if (!KillerState && !bBomb)
	{
		if (const APawn* KillerPawn = Cast<APawn>(DamageInstigator))
		{
			KillerState = KillerPawn->GetPlayerState<AWDPlayerState>();
		}
	}

	if (VictimState)
	{
		VictimState->AddDeath();
		VictimState->SetAlive(false);
		// 능력 충전량은 다음 병사에게 이어지고, 방어구는 시체와 함께 사라진다
		VictimState->SaveAbilityCharges(*Victim->GetEquipment());
		VictimState->SetArmorPurchase(INDEX_NONE);
		VictimState->SetArmor(0.f, 0.f);
	}
	// 시체의 무기 중 가장 좋은 것을 누구나 주울 수 있게 남긴다. 연습장은 언제든 사므로 쌓이기만 한다
	if (!bPractice && !AWDWeaponPickup::Drop(*Victim, EWDWeaponSlot::Primary, false))
	{
		AWDWeaponPickup::Drop(*Victim, EWDWeaponSlot::Secondary, false);
	}

	const bool bHeadshot = !bBomb && Victim->WasLastHitHeadshot();
	if (UWDHighlightRecorder* Recorder = GetWorld()->GetSubsystem<UWDHighlightRecorder>())
	{
		Recorder->RecordDeath(*Victim, KillerState, bHeadshot);
	}
	// 자살과 팀킬은 킬로 치지 않는다
	const bool bCountsAsKill = KillerState && KillerState != VictimState
		&& (!VictimState || KillerState->GetGenericTeamId() != VictimState->GetGenericTeamId());
	if (bCountsAsKill)
	{
		KillerState->AddKill(bHeadshot);
		if (!bRoundHadKill)
		{
			bRoundHadKill = true;
			KillerState->AddFirstKill();
		}
		RewardPlayer(KillerState, EWDRewardReason::Kill);
		AddUltimatePoints(KillerState, UltimatePointsPerKill);
		if (AWDCharacter* KillerCharacter = KillerState->GetPawn<AWDCharacter>())
		{
			KillerCharacter->ExtendSurgeOnKill();
		}
	}
	// 죽인 사람 말고 AssistMinDamage 이상 피해를 준 적에게 어시스트. 살짝 스친 것까지 세면 어시스트가 흔해져 뜻이 없다
	TArray<AWDPlayerState*> Assisters;
	for (const FWDAttackerDamage& Attacker : Victim->GetAttackers())
	{
		AWDPlayerState* AttackerState = Attacker.Player.Get();
		if (AttackerState && Attacker.Damage >= AssistMinDamage && AttackerState != KillerState && AttackerState != VictimState
			&& (!VictimState || AttackerState->GetGenericTeamId() != VictimState->GetGenericTeamId()))
		{
			AttackerState->AddAssist();
			Assisters.Add(AttackerState);
		}
	}
	AddUltimatePoints(VictimState, UltimatePointsPerDeath);

	FString AssistLog;
	for (const AWDPlayerState* Assister : Assisters)
	{
		AssistLog += FString::Printf(TEXT(" + %s"), *Assister->GetPlayerName());
	}
	UE_LOGF(LogMultiFPS, Log, "%ls killed by %ls%ls%ls",
		VictimState ? *VictimState->GetPlayerName() : *Victim->GetName(),
		KillerState ? *KillerState->GetPlayerName() : TEXT("nothing"), *AssistLog, bHeadshot ? TEXT(" (headshot)") : TEXT(""));

	FWDKillfeedEntry Entry;
	Entry.VictimName = VictimState ? VictimState->GetPlayerName() : Victim->GetName();
	Entry.VictimTeam = VictimState ? VictimState->GetTeamIndex() : INDEX_NONE;
	if (KillerState && KillerState != VictimState)
	{
		Entry.KillerName = KillerState->GetPlayerName();
		Entry.KillerTeam = KillerState->GetTeamIndex();
	}
	for (const AWDPlayerState* Assister : Assisters)
	{
		Entry.AssistNames.Add(Assister->GetPlayerName());
		Entry.AssistTeam = Assister->GetTeamIndex();
	}
	Entry.Cause = ClassifyDamageCauser(DamageCauser, Entry.WeaponName);
	Entry.bHeadshot = bHeadshot;
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(It->Get()))
		{
			PlayerController->ClientAddKillfeedEntry(Entry);
		}
	}

	if (VictimState)
	{
		NotifySpectatorsOfLoss(VictimState);
	}

	// 죽은 사람은 라운드가 끝날 때까지 살아 있는 팀원을 관전한다
	AController* Controller = Victim->GetController();
	if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(Controller))
	{
		PlayerController->BeginSpectating();
		// 인원이 고르지 않으면 가장 큰 팀 플레이어가 죽기를 기다린다
		if (!bPractice)
		{
			BalanceTeams(Controller);
		}
	}

	if (bPractice)
	{
		if (Controller)
		{
			SchedulePracticeRespawn(*Controller);
		}
		return;
	}
	CheckElimination();
}

void AWDGameMode::NotifySpectatorsOfLoss(const AWDPlayerState* LostPlayer)
{
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWDPlayerController* Spectator = Cast<AWDPlayerController>(It->Get());
		if (Spectator && Spectator->GetSpectatedPlayer() == LostPlayer)
		{
			Spectator->HandleSpectatedPlayerLost();
		}
	}
}

EWDDeathCause AWDGameMode::ClassifyDamageCauser(const AActor* DamageCauser, FText& OutWeaponName)
{
	OutWeaponName = FText::GetEmpty();
	if (const AWDBomb* Bomb = Cast<AWDBomb>(DamageCauser))
	{
		OutWeaponName = Bomb->DisplayName;
		return EWDDeathCause::Weapon;
	}
	// 수류탄은 던진 무기의 이름으로 부른다
	if (const AWDProjectile* Projectile = Cast<AWDProjectile>(DamageCauser))
	{
		const TSubclassOf<AWDWeapon> WeaponClass = Projectile->GetSourceWeaponClass();
		if (!WeaponClass)
		{
			return EWDDeathCause::Unknown;
		}
		OutWeaponName = GetDefault<AWDWeapon>(WeaponClass)->DisplayName;
		return EWDDeathCause::Weapon;
	}
	// 총알과 근접은 공격자의 폰을 causer로 지정한다. 폰이 여전히 그 무기를 들고 있다
	const AWDWeapon* Weapon = Cast<AWDWeapon>(DamageCauser);
	if (const AWDCharacter* Character = Cast<AWDCharacter>(DamageCauser))
	{
		Weapon = Character->GetEquipment() ? Character->GetEquipment()->GetCurrentWeapon() : nullptr;
	}
	if (Weapon)
	{
		OutWeaponName = Weapon->DisplayName;
		return EWDDeathCause::Weapon;
	}
	return EWDDeathCause::Unknown;
}
