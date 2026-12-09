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
#include "NavigationData.h"
#include "NavigationSystem.h"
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

void AWDGameMode::BeginPlay()
{
	Super::BeginPlay();

	// 봇 경로용 내비메시를 맵 전체에 만든다(DefaultEngine.ini에서 봇 주변에만 만들지 않게 함). 런타임 생성은 맵에 구운 데이터가
	// 없으면 스스로 처음부터 만들지 않는다. 일꾼 스레드에서 돌아 구매 시간 안에 끝난다
	UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	ANavigationData* NavData = Navigation && !Navigation->IsActiveTilesGenerationEnabled() ? Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
	if (NavData)
	{
		NavigationBuildStartTime = FPlatformTime::Seconds();
		Navigation->OnNavigationGenerationFinishedDelegate.AddDynamic(this, &ThisClass::HandleNavigationBuilt);
		NavData->RebuildAll();
	}
}

void AWDGameMode::HandleNavigationBuilt(ANavigationData* NavData)
{
	UE_LOGF(LogMultiFPS, Log, "Bot navigation built in %.2f s", FPlatformTime::Seconds() - NavigationBuildStartTime);
	if (UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		Navigation->OnNavigationGenerationFinishedDelegate.RemoveDynamic(this, &ThisClass::HandleNavigationBuilt);
	}
}

uint8 AWDGameMode::ChooseTeamFor(const AWDPlayerState* PlayerState) const
{
	// Bots 로비에서 온 매치의 플레이어는 모두 봇에 맞선다. Normal 로비의 플레이어는 로비에서 정한 팀을 가져온다
	if (bFromLobby && MatchMode == EWDMatchMode::Bots)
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
	// 연습장은 플레이어가 게임 메뉴로 봇을 넣고 뺀다
	if (bPractice || HasMatchEnded() || !GameState)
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

	// 봇은 플레이어의 상대를 채운다(Normal 로비에서 왔으면 로비가 정한 수만큼). 플레이어가 없으면 매치만 붙잡고 있게 된다
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		const int32 Fill = FixedTeamBots.IsValidIndex(Team) ? FixedTeamBots[Team] : FMath::Min(BotFillTeamSize, MaxTeamSize) - PlayerCounts[Team];
		const int32 Wanted = bAnyPlayer ? FMath::Clamp(Fill, 0, MaxTeamSize - PlayerCounts[Team]) : 0;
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

	// 나간 봇이 팀의 마지막 생존자였을 수 있다
	CheckElimination();
}

const FWDBotSkillLevel& AWDGameMode::GetBotSkillLevel() const
{
	return GetDefault<UWDBotSkillSettings>()->GetLevel(BotSkill);
}

void AWDGameMode::SetBotSkill(EWDBotSkill Skill)
{
	BotSkill = Skill;
	for (AWDBotController* Bot : Bots)
	{
		if (Bot)
		{
			Bot->ApplySkill(GetBotSkillLevel());
		}
	}
	UE_LOGF(LogMultiFPS, Log, "Bot skill: %ls", WDBotSkill::ToOptionValue(Skill));
}

AWDBotController* AWDGameMode::AddBot(uint8 Team)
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
		return nullptr;
	}
	Bots.Add(Bot);
	Bot->ApplySkill(GetBotSkillLevel());

	ChangeName(Bot, FString::Printf(TEXT("Bot %d"), NextBotNumber++), false);
	BotState->SetMoney(Rules.StartingMoney);
	BotState->SetGenericTeamId(FGenericTeamId(Team));
	UE_LOGF(LogMultiFPS, Log, "Added %ls to team %d", *BotState->GetPlayerName(), Team);

	// 플레이어처럼 구매 단계면 바로 들어오고 아니면 다음 라운드를 기다린다
	if (const AWDGameState* WDGameState = GetWDGameState(); WDGameState && WDGameState->IsBuyPhase())
	{
		RestartPlayer(Bot);
	}
	return Bot;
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
	// 봇을 로그아웃시켜 게임 상태에서도 뺀다
	Bot->Destroy();
}
