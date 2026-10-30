// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "WDLobbyGameMode.generated.h"

class AWDLobbyGameState;

/**
 * 매치 전에 플레이어가 모이는 로비 (UWDMapSettings::LobbyMap). 메인 메뉴에서 호스팅하거나 전용 서버의
 * 기본 맵이다. 폰은 없다. 모두 한 팀(PlayersTeam)으로 최대 MaxTeamSize명까지 모여 봇 팀과 겨루며,
 * 봇은 자기 팀의 빈자리도 채운다.
 * 먼저 온 플레이어가 방장이 되어 맵을 고르고 언제든 매치를 시작할 수 있다. 새로 온 사람이 팀을 채우면
 * FullCountdown 뒤 자동으로 시작하며, 그 전에 누가 나가면 취소된다. 어느 쪽이든 전환 맵을 거치는 심리스
 * 트래블로 이동해 MatchRules가 가리키는 규칙(AWDGameMode::RulesPresets)으로 플레이한다.
 * 여기서 시작한 매치는 끝나면 여기로 돌아온다 (AWDGameMode, FromLobby 옵션).
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDLobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWDLobbyGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void GenericPlayerInitialization(AController* Controller) override;
	virtual void Logout(AController* Exiting) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override { return false; }

	/** AWDLobbyPlayerController의 요청. 여기서 방장인지 확인한다. */
	void SelectMap(AController* Player, int32 Index);
	void StartMatch(AController* Player);

	/** 로비에서 시작한 매치의 URL 옵션. 이게 있으면 끝난 뒤 로비로 돌아온다. */
	static const TCHAR* FromLobbyOption;

	/** 로비의 모든 플레이어가 속한 팀. 반대 팀은 전부 봇이다. */
	static constexpr int32 PlayersTeam = 0;
	/** 한 팀의 인원. 로비 정원과 같다. */
	static constexpr int32 MaxTeamSize = 5;
	static constexpr int32 NumTeams = 2;

protected:
	/** 매치가 따르는 AWDGameMode::RulesPresets 항목. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Lobby")
	FName MatchRules = TEXT("Quick");

	/** 팀이 차고 나서 매치가 시작될 때까지의 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Lobby", meta = (ClampMin = "0", Units = "s"))
	float FullCountdown = 5.f;

private:
	AWDLobbyGameState* GetLobbyState() const;
	bool IsLeader(const AController* Player) const;
	/** 방장이 나가면 남은 플레이어 중 가장 먼저 온 사람에게 넘긴다. */
	void UpdateLeader(const APlayerState* Leaving = nullptr);
	/** Except를 뺀 로비 플레이어 수. */
	int32 CountPlayers(const APlayerState* Except = nullptr) const;
	/** Leaving이 나가서 팀에 빈자리가 생기면 카운트다운을 멈춘다. */
	void CancelCountdownIfNotFull(const APlayerState* Leaving);
	void TravelToMatch();

	FTimerHandle CountdownTimer;
};
