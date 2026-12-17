// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDRoundAnnouncer.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "GameFramework/GameMode.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "Game/WDGameState.h"
#include "Kismet/GameplayStatics.h"
#include "Player/WDPlayerState.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

UWDRoundAnnouncer::UWDRoundAnnouncer()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UWDRoundAnnouncer::SetGameState(AWDGameState* InGameState)
{
	if (InGameState == GameState.Get())
	{
		return;
	}
	if (AWDGameState* OldGameState = GameState.Get())
	{
		OldGameState->OnPhaseChanged.RemoveAll(this);
	}
	GameState = InGameState;
	bSeenState = false;
	if (InGameState)
	{
		InGameState->OnPhaseChanged.AddUObject(this, &ThisClass::HandlePhaseChanged);
		HandlePhaseChanged(InGameState);
	}
}

void UWDRoundAnnouncer::BeginPlay()
{
	Super::BeginPlay();

	TArray<FSoftObjectPath> Paths;
	for (const TSoftObjectPtr<USoundBase>* Sound : { &BuyPhaseSound, &MatchPointSound, &RoundStartSound, &RoundWonSound, &RoundLostSound,
		&BombPlantedSound, &BombDefusedSound, &VictorySound, &DefeatSound, &RoundWonStinger, &RoundLostStinger, &CountdownTickSound })
	{
		if (!Sound->IsNull())
		{
			Paths.Add(Sound->ToSoftObjectPath());
		}
	}
	if (!Paths.IsEmpty())
	{
		SoundsHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Paths));
	}
}

void UWDRoundAnnouncer::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetGameState(nullptr);
	GetWorld()->GetTimerManager().ClearTimer(CountdownTimer);
	if (SoundsHandle)
	{
		SoundsHandle->CancelHandle();
		SoundsHandle.Reset();
	}
	Super::EndPlay(EndPlayReason);
}

void UWDRoundAnnouncer::HandlePhaseChanged(AWDGameState* ChangedGameState)
{
	if (!ChangedGameState)
	{
		return;
	}
	const FWDRoundInfo& Round = ChangedGameState->GetRound();
	const bool bPostMatch = ChangedGameState->GetMatchState() == MatchState::WaitingPostMatch;
	const bool bNewPhase = Round.Number != LastRoundNumber || static_cast<uint8>(Round.Phase) != LastPhase;
	const bool bNewPlant = Round.bBombPlanted && !bLastBombPlanted && !bNewPhase;
	const bool bNewPostMatch = bPostMatch && !bLastPostMatch;
	const bool bAnnounce = bSeenState;

	bSeenState = true;
	LastRoundNumber = Round.Number;
	LastPhase = static_cast<uint8>(Round.Phase);
	bLastBombPlanted = Round.bBombPlanted;
	bLastPostMatch = bPostMatch;
	if (bNewPhase)
	{
		ScheduleCountdown();
	}
	if (!bAnnounce)
	{
		return;
	}

	if (bNewPostMatch)
	{
		const int32 Winner = ChangedGameState->GetWinningTeam();
		if (Winner != INDEX_NONE)
		{
			Play(Winner == GetLocalTeam() ? VictorySound : DefeatSound);
		}
		return;
	}
	if (bNewPlant)
	{
		Play(BombPlantedSound);
		return;
	}
	if (!bNewPhase || !ChangedGameState->IsMatchInProgress())
	{
		return;
	}

	switch (Round.Phase)
	{
	case EWDRoundPhase::Buy:
	{
		const int32 ScoreToWin = ChangedGameState->GetScoreToWin();
		const bool bMatchPoint = !Round.bOvertime && ScoreToWin > 1
			&& FMath::Max(ChangedGameState->GetTeamScore(0), ChangedGameState->GetTeamScore(1)) == ScoreToWin - 1;
		Play(bMatchPoint && !MatchPointSound.IsNull() ? MatchPointSound : BuyPhaseSound);
		break;
	}
	case EWDRoundPhase::Combat:
		Play(RoundStartSound);
		break;
	case EWDRoundPhase::RoundEnd:
	{
		// 관전자(팀 없음)는 승패 대신 이긴 쪽 소리
		const int32 LocalTeam = GetLocalTeam();
		const bool bWon = LocalTeam == INDEX_NONE || Round.Winner == LocalTeam;
		const TSoftObjectPtr<USoundBase>& Result = bWon ? RoundWonSound : RoundLostSound;
		Play(bWon ? RoundWonStinger : RoundLostStinger);
		if (Round.EndReason == EWDRoundEndReason::Defused && !BombDefusedSound.IsNull())
		{
			Play(BombDefusedSound);
			GetWorld()->GetTimerManager().SetTimer(ResultTimer, FTimerDelegate::CreateWeakLambda(this, [this, Result]() { Play(Result); }), RoundResultDelay, false);
		}
		else
		{
			Play(Result);
		}
		break;
	}
	default:
		break;
	}
}

void UWDRoundAnnouncer::Play(const TSoftObjectPtr<USoundBase>& Sound)
{
	if (USoundBase* Loaded = Sound.Get())
	{
		UGameplayStatics::PlaySound2D(this, Loaded);
	}
	else if (!Sound.IsNull())
	{
		UAssetManager::GetStreamableManager().RequestAsyncLoad(Sound.ToSoftObjectPath(), FStreamableDelegate::CreateWeakLambda(this, [this, Sound]()
		{
			if (USoundBase* Arrived = Sound.Get())
			{
				UGameplayStatics::PlaySound2D(this, Arrived);
			}
		}));
	}
}

void UWDRoundAnnouncer::ScheduleCountdown()
{
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	Timers.ClearTimer(CountdownTimer);
	const AWDGameState* WDGameState = GameState.Get();
	if (!WDGameState || CountdownTickSound.IsNull() || CountdownTicks <= 0 || WDGameState->GetRound().Phase != EWDRoundPhase::Buy)
	{
		return;
	}
	// 방금 친 초에 다시 걸리지 않게 조금 앞당겨 센다
	const float Remaining = WDGameState->GetPhaseTimeRemaining();
	const float Target = FMath::Min(static_cast<float>(CountdownTicks), FMath::CeilToFloat(Remaining - 0.05f) - 1.f);
	if (Target < 1.f)
	{
		return;
	}
	Timers.SetTimer(CountdownTimer, this, &ThisClass::CountdownTick, FMath::Max(Remaining - Target, KINDA_SMALL_NUMBER), false);
}

void UWDRoundAnnouncer::CountdownTick()
{
	Play(CountdownTickSound);
	ScheduleCountdown();
}

int32 UWDRoundAnnouncer::GetLocalTeam() const
{
	const AHUD* HUD = Cast<AHUD>(GetOwner());
	const APlayerController* Controller = HUD ? HUD->GetOwningPlayerController() : nullptr;
	const AWDPlayerState* PlayerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	return PlayerState ? PlayerState->GetTeamIndex() : INDEX_NONE;
}
