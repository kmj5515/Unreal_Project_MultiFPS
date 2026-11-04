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

private:
	void HandlePhaseChanged(AWDGameState* ChangedGameState);
	void Play(const TSoftObjectPtr<USoundBase>& Sound) const;
	int32 GetLocalTeam() const;

	TWeakObjectPtr<AWDGameState> GameState;

	/** 마지막으로 본 상태. 같은 라운드 · 단계의 반복 알림(시간 갱신 등)을 거른다. */
	bool bSeenState = false;
	int32 LastRoundNumber = 0;
	uint8 LastPhase = 0;
	bool bLastBombPlanted = false;
	bool bLastPostMatch = false;

	FTimerHandle ResultTimer;
};
