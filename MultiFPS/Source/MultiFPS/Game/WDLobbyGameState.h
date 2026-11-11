// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "Game/WDMatchMode.h"
#include "AI/WDBotSkill.h"
#include "WDLobbyGameState.generated.h"

class AWDLobbyPlayerState;
class UWDAgentDefinition;

DECLARE_MULTICAST_DELEGATE(FWDOnLobbyChanged);

/**
 * 모든 플레이어가 보는 로비 상태: 참가자, 방장(맵을 고르고 매치를 시작), 게임 모드, 팀마다 매치에 들어갈 봇 수,
 * 고른 맵(UWDMapSettings::MatchMaps 인덱스), 정원이 찼을 때 카운트다운 종료 시각, 매치 시작 여부.
 * 이 중 무엇이든, 또는 플레이어의 팀·이름이 바뀔 때마다 OnLobbyChanged가 로비 화면에 알린다.
 */
UCLASS()
class MULTIFPS_API AWDLobbyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void AddPlayerState(APlayerState* PlayerState) override;
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

	APlayerState* GetLeader() const { return Leader; }
	int32 GetSelectedMap() const { return SelectedMap; }
	bool IsStarting() const { return bStarting; }
	EWDMatchMode GetMode() const { return Mode; }
	int32 GetTeamBots(int32 Team) const { return TeamBots.IsValidIndex(Team) ? TeamBots[Team] : 0; }
	EWDBotSkill GetBotSkill() const { return BotSkill; }

	/** 매치가 자동으로 시작하는 서버 월드 시간 (GetServerWorldTimeSeconds). 카운트다운 중이 아니면 음수. */
	double GetCountdownEndTime() const { return CountdownEndTime; }
	bool IsCountingDown() const { return CountdownEndTime >= 0.0; }

	/** 서버 전용. */
	void SetLeader(APlayerState* NewLeader);
	void SetSelectedMap(int32 Index);
	void SetStarting();
	void SetMode(EWDMatchMode InMode);
	void SetTeamBots(int32 Team, int32 Count);
	void SetBotSkill(EWDBotSkill Skill);
	/** 음수면 카운트다운을 멈춘다. */
	void SetCountdownEndTime(double EndTime);

	/**
	 * Player가 로비에서 Agent를 고를 수 있는지: 명단(UWDAgentSettings)에 있고, 같은 팀 사람들이 이미 고른 수가
	 * 가장 적은 요원 중 하나. 매치의 AWDGameState::CanChooseAgent와 같은 규칙(모두 골랐으면 겹쳐도 됨). 봇은 매치에서 맞춘다.
	 */
	bool CanChooseAgent(const AWDLobbyPlayerState* Player, const UWDAgentDefinition* Agent) const;

	/** 플레이어의 팀·이름·요원용. 이들은 스스로 복제하므로 여기서 알림만 보낸다. */
	void NotifyLobbyChanged() { OnLobbyChanged.Broadcast(); }

	FWDOnLobbyChanged OnLobbyChanged;

private:
	UFUNCTION()
	void OnRep_Lobby() { NotifyLobbyChanged(); }

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	TObjectPtr<APlayerState> Leader;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	int32 SelectedMap = 0;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	EWDMatchMode Mode = EWDMatchMode::Bots;

	/** 팀 인덱스별. */
	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	TArray<int32> TeamBots;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	EWDBotSkill BotSkill = EWDBotSkill::Normal;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	double CountdownEndTime = -1.0;

	UPROPERTY(ReplicatedUsing = OnRep_Lobby)
	bool bStarting = false;
};
