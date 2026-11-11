// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Game/WDMatchMode.h"
#include "AI/WDBotSkill.h"
#include "WDLobbyGameMode.generated.h"

class AWDLobbyGameState;
class UWDAgentDefinition;

/**
 * 매치 전에 플레이어가 모이는 로비 (UWDMapSettings::LobbyMap). 메인 메뉴의 매칭이 호스팅하거나 전용 서버의
 * 기본 맵이다. 폰은 없다. 게임 모드는 URL 옵션 Mode(WDMatchMode)로 정한다.
 * - Normal: 들어온 사람은 자리가 더 빈 팀으로 가고, 자리가 있으면 다른 팀으로 옮길 수 있다. 방장이 팀마다 봇을
 *   넣고 뺀다. 정원은 두 팀 합계.
 * - Bots: 모두 PlayersTeam이고, 상대 팀 전원과 우리 팀 빈자리를 봇이 채운다. 정원은 한 팀.
 * 먼저 온 플레이어가 방장이 되어 맵을 고르고 매치를 시작한다. 새로 온 사람이 정원을 채우면 FullCountdown 뒤
 * 자동으로 시작하며, 그 전에 누가 나가면 취소된다. 어느 쪽이든 전환 맵을 거치는 심리스 트래블로 이동해 모드별
 * 규칙(AWDGameMode::RulesPresets)으로 플레이한다.
 * 여기서 시작한 매치는 끝나면 같은 모드 · 봇 수로 여기로 돌아온다 (AWDGameMode, FromLobby 옵션).
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDLobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWDLobbyGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void BeginPlay() override;
	virtual void GenericPlayerInitialization(AController* Controller) override;
	virtual void Logout(AController* Exiting) override;
	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override { return false; }

	/** AWDLobbyPlayerController의 요청. 여기서 방장 · 모드 · 자리를 확인한다. */
	void SelectMap(AController* Player, int32 Index);
	/** 방장 전용. 매치 URL 옵션 BotSkill로 넘긴다. */
	void SelectBotSkill(AController* Player, int32 Index);
	void StartMatch(AController* Player);
	/** Normal 전용. 그 팀에 빈자리가 있어야 한다. */
	void ChangeTeam(AController* Player, int32 Team);
	/** Normal, 방장 전용. Delta만큼 봇을 넣거나 뺀다. 빈자리를 넘지 않는다. */
	void ChangeBots(AController* Player, int32 Team, int32 Delta);
	/** 팀이 정해진 플레이어. 팀원과 겹치면 안 된다(AWDLobbyGameState::CanChooseAgent). */
	void ChooseAgent(AController* Player, const UWDAgentDefinition* Agent);

	/** 로비에서 시작한 매치의 URL 옵션. 이게 있으면 끝난 뒤 로비로 돌아온다. */
	static const TCHAR* FromLobbyOption;

	/** Bots 모드에서 플레이어가 모두 속한 팀. 반대 팀은 전부 봇이다. */
	static constexpr int32 PlayersTeam = 0;
	/** 한 팀의 인원 (봇 포함). */
	static constexpr int32 MaxTeamSize = 5;
	static constexpr int32 NumTeams = 2;

	/** 이 모드에서 로비에 들어올 수 있는 사람 수. */
	static int32 GetCapacity(EWDMatchMode Mode) { return Mode == EWDMatchMode::Normal ? MaxTeamSize * NumTeams : MaxTeamSize; }

protected:
	/** Bots 모드 매치가 따르는 AWDGameMode::RulesPresets 항목. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Lobby")
	FName MatchRules = TEXT("Quick");

	/** Normal 모드 매치가 따르는 AWDGameMode::RulesPresets 항목. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Lobby")
	FName NormalRules = TEXT("Quick");

	/** 정원이 차고 나서 매치가 시작될 때까지의 시간. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "Lobby", meta = (ClampMin = "0", Units = "s"))
	float FullCountdown = 5.f;

private:
	AWDLobbyGameState* GetLobbyState() const;
	bool IsLeader(const AController* Player) const;
	/** 방장이 나가면 남은 플레이어 중 가장 먼저 온 사람에게 넘긴다. */
	void UpdateLeader(const APlayerState* Leaving = nullptr);
	/** Except를 뺀 로비 플레이어 수. Team이 INDEX_NONE이면 모든 팀. */
	int32 CountPlayers(const APlayerState* Except = nullptr, int32 Team = INDEX_NONE) const;
	/** 봇을 포함해 Team에 남은 자리. */
	int32 GetFreeSeats(int32 Team, const APlayerState* Except = nullptr) const;
	/** 새로 온 플레이어의 팀. Normal에서 자리가 없으면 봇을 빼서 만든다. */
	int32 ChooseTeam();
	/** Normal: 팀 인원 + 봇이 정원을 넘지 않게 봇을 줄인다. Bots: 봇 수를 다시 센다. */
	void UpdateBots(const APlayerState* Leaving = nullptr);
	/** Leaving이 나가서 빈자리가 생기면 카운트다운을 멈춘다. */
	void CancelCountdownIfNotFull(const APlayerState* Leaving);
	void TravelToMatch();

	EWDMatchMode Mode = EWDMatchMode::Bots;
	/** 매치에서 돌아올 때 URL로 받은 팀별 봇 수. InitGameState에서 로비 상태로 옮긴다. */
	TArray<int32> InitialTeamBots;
	EWDBotSkill InitialBotSkill = EWDBotSkill::Normal;
	FTimerHandle CountdownTimer;
};
