// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WDRoundAnnouncer.generated.h"

class AWDGameState;
class USoundBase;

/**
 * 라운드 흐름을 소리로 알린다(구매 시작 · 라운드 시작 · 승패 · 폭탄 설치/해체 · 매치 포인트 · 매치 결과).
 * 로컬 HUD(AWDHUD)에 붙어 게임 상태의 OnPhaseChanged만 듣고, 바뀐 순간에만 낸다. 처음 받은 상태는 소리 없이 기억한다.
 * 소리는 DefaultGame.ini [/Script/MultiFPS.WDRoundAnnouncer]에서 정한다.
 */
UCLASS(Config = Game)
class MULTIFPS_API UWDRoundAnnouncer : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDRoundAnnouncer();

	void SetGameState(AWDGameState* InGameState);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> BuyPhaseSound;

	/** 구매 시작 때 어느 팀이든 한 라운드만 더 이기면 끝날 때, 구매 소리 대신. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> MatchPointSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> RoundStartSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> RoundWonSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> RoundLostSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> BombPlantedSound;

	/** 해체로 끝난 라운드는 이것을 먼저 내고 RoundResultDelay 뒤 승패 소리. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> BombDefusedSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> VictorySound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> DefeatSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer", meta = (ClampMin = "0", Units = "s"))
	float RoundResultDelay = 1.2f;

	/** 라운드가 끝나는 순간 알림 음성과 함께 나는 짧은 음악(이김 · 짐). 관전자는 이김. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> RoundWonStinger;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> RoundLostStinger;

	/** 구매 시간 마지막 CountdownTicks초 동안 초마다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer")
	TSoftObjectPtr<USoundBase> CountdownTickSound;

	UPROPERTY(Config, EditDefaultsOnly, Category = "Announcer", meta = (ClampMin = "0"))
	int32 CountdownTicks = 5;

private:
	void HandlePhaseChanged(AWDGameState* ChangedGameState);
	/** 구매 시간이면 남은 시간이 다음 정수 초(CountdownTicks 이하)에 닿을 때 CountdownTick을 건다. 아니면 멈춘다. */
	void ScheduleCountdown();
	void CountdownTick();
	/** 미리 읽기가 아직 안 끝났으면 다 읽은 뒤에 낸다(조금 늦어도 게임을 멈추지 않게). */
	void Play(const TSoftObjectPtr<USoundBase>& Sound);
	int32 GetLocalTeam() const;

	TWeakObjectPtr<AWDGameState> GameState;

	/**
	 * 모든 알림 소리를 BeginPlay에 비동기로 읽어 붙잡는다. 붙잡지 않으면 GC(60초마다)가 내려
	 * 라운드 사건마다 디스크에서 동기로 다시 읽느라 게임 스레드가 멈췄다(FlushAsyncLoading).
	 */
	TSharedPtr<struct FStreamableHandle> SoundsHandle;

	/** 마지막으로 본 상태. 같은 라운드 · 단계의 반복 알림(시간 갱신 등)을 거른다. */
	bool bSeenState = false;
	int32 LastRoundNumber = 0;
	uint8 LastPhase = 0;
	bool bLastBombPlanted = false;
	bool bLastPostMatch = false;

	FTimerHandle ResultTimer;
	FTimerHandle CountdownTimer;
};
