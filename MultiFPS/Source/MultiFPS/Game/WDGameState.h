// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameState.h"
#include "Game/WDHighlight.h"
#include "WDGameState.generated.h"

class AWDBomb;
class AWDGameState;
class AWDPlayerState;
class UWDAgentDefinition;
class UWDWeaponCatalog;

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnGameStateChanged, AWDGameState* /*GameState*/);

UENUM(BlueprintType)
enum class EWDTeamChangeResult : uint8
{
	Changed,
	/** 팀을 고르게 하려고 서버가 옮겼다. */
	Balanced,
	SameTeam,
	NoSuchTeam,
	/** 새 팀이 가장 작은 팀보다 너무 많아진다. */
	Unbalanced,
	/** 새 팀이 이미 MaxTeamSize명이다. */
	TeamFull,
	/** 팀을 바꾼 지 얼마 안 됐다. */
	TooSoon,
	MatchOver,
	/** 매치가 로비에서 정한 팀을 유지한다. */
	Locked,
};

/** 라운드 진행 단계. 매치 자체의 상태(대기, 진행, 종료)는 AGameState의 MatchState다. */
UENUM(BlueprintType)
enum class EWDRoundPhase : uint8
{
	/** 라운드 없음: 매치 시작 전. */
	None,
	/** 첫 라운드 전: 모두 요원을 고른다 (AWDGameMode::ChooseAgent). 병사는 없다. */
	AgentSelect,
	/** 모두 자기 진영 스폰에 묶여 구매할 수 있다. */
	Buy,
	Combat,
	/** 라운드가 결정됐다. 다음 라운드까지 결과를 보여준다. */
	RoundEnd,
};

UENUM(BlueprintType)
enum class EWDRoundEndReason : uint8
{
	None,
	/** 진 팀이 전원 죽었다. */
	Eliminated,
	/** 설치 전에 라운드 시간이 다 됐다. 수비 팀 승리. */
	TimeUp,
	/** 설치된 폭탄이 터졌다. 공격 팀 승리. */
	Detonated,
	/** 수비 팀이 설치된 폭탄을 해체했다. */
	Defused,
};

/** 현재 라운드. 부분들이 항상 함께 도착하도록 하나로 복제한다. */
USTRUCT(BlueprintType)
struct FWDRoundInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Round")
	EWDRoundPhase Phase = EWDRoundPhase::None;

	/** 1부터. 첫 라운드 전은 0. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	int32 Number = 0;

	/** 이번 라운드의 공격 팀. 반대가 수비. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	int32 AttackingTeam = 0;

	/** 정규 라운드를 넘긴 연장전. 매 라운드 진영을 바꾸고 2라운드 앞서야 이긴다. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	bool bOvertime = false;

	/** Combat에서 폭탄이 설치됐다. 단계는 라운드 시간이 아니라 폭발 때 끝난다. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	bool bBombPlanted = false;

	/** RoundEnd에서 라운드의 승자와 이유. */
	UPROPERTY(BlueprintReadOnly, Category = "Round")
	int32 Winner = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Round")
	EWDRoundEndReason EndReason = EWDRoundEndReason::None;
};

/** 라운드 기록용으로 지난 라운드의 결과. */
USTRUCT(BlueprintType)
struct FWDRoundRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Round")
	int32 Winner = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Round")
	EWDRoundEndReason Reason = EWDRoundEndReason::None;
};

/** 모든 플레이어가 보는 매치 상태: 팀별 승수, 현재 라운드, 현재 단계의 종료 시각. */
UCLASS()
class MULTIFPS_API AWDGameState : public AGameState
{
	GENERATED_BODY()

public:

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void HandleMatchHasEnded() override;
	virtual void OnRep_MatchState() override;
	virtual void AddPlayerState(APlayerState* PlayerState) override;
	virtual void RemovePlayerState(APlayerState* PlayerState) override;

	static FText GetTeamName(int32 Team);

	/** 공격 팀 스폰과 수비 팀 스폰의 PlayerStartTag. */
	static const FName AttackStartTag;
	static const FName DefenseStartTag;

	int32 GetNumTeams() const { return TeamScores.Num(); }
	int32 GetTeamScore(int32 Team) const { return TeamScores.IsValidIndex(Team) ? TeamScores[Team] : 0; }
	/** 매치를 이기는 데 필요한 라운드 수. 연장전에는 2라운드 차로 이기도록 늘어난다. */
	int32 GetScoreToWin() const { return ScoreToWin; }
	int32 GetWinningTeam() const { return WinningTeam; }

	const FWDRoundInfo& GetRound() const { return Round; }
	/** 지금까지 치른 라운드. 먼저 한 것이 앞. */
	const TArray<FWDRoundRecord>& GetRoundHistory() const { return RoundHistory; }
	bool IsAttacking(int32 Team) const { return Team != INDEX_NONE && Team == Round.AttackingTeam; }
	/** 구매 단계에는 모두 스폰 구역에 머물고 발사할 수 없다. */
	bool IsBuyPhase() const { return IsMatchInProgress() && Round.Phase == EWDRoundPhase::Buy; }
	bool IsAgentSelectPhase() const { return IsMatchInProgress() && Round.Phase == EWDRoundPhase::AgentSelect; }
	/** 연습장(AWDGameMode::IsPractice): 끝나지 않는 전투 단계에서 언제든 산다. */
	bool IsPractice() const { return bPractice; }
	/** 지금 무기 · 방어구 · 능력을 사고팔 수 있는 단계. */
	bool CanTrade() const { return IsBuyPhase() || (bPractice && IsMatchInProgress() && Round.Phase == EWDRoundPhase::Combat); }

	/** 고를 수 있는 요원. 도착하기 전에는 비어 있다. */
	TConstArrayView<TObjectPtr<const UWDAgentDefinition>> GetAgents() const { return Agents; }
	/**
	 * Player가 Agent를 플레이할 수 있는지: GetAgents 중 팀원이 안 하는 요원이거나, 팀원이 모두 하고 있으면
	 * 다른 것만큼 적게 하는 요원. 사람은 봇 팀원의 요원을 세지 않는다(봇이 양보한다).
	 * 플레이어들의 요원만 보므로 모든 머신이 판단할 수 있다.
	 */
	bool CanChooseAgent(const AWDPlayerState* Player, const UWDAgentDefinition* Agent) const;

	/**
	 * 구매 단계에 Team이 걸어 다닐 수 있는 곳: 자기 진영 스폰(시작 태그가 붙은 PlayerStart) 주위로
	 * 지면 평면에서 SpawnAreaMargin만큼 넓힌다. 레벨에 스폰이 없으면 false.
	 */
	bool GetSpawnArea(int32 Team, FBox& OutArea) const;

	/** 워밍업, 라운드 단계, 매치 종료 후의 남은 시간(초). 제한이 없으면 음수. */
	float GetPhaseTimeRemaining() const;

	/** Team의 플레이어(봇 포함)를 성적순으로: 전투 점수(AWDPlayerState::GetCombatScore)가 높고, 같으면 처치가 많고, 같으면 사망이 적은 쪽이 앞. 맨 앞이 그 팀 MVP. */
	TArray<AWDPlayerState*> GetTeamRanking(int32 Team) const;

	/** 매치 MVP: 이긴 팀(무승부면 FallbackTeam)의 1위. 결과 무대 가운데 서는 사람. 없으면 nullptr. */
	AWDPlayerState* GetMatchMvp(int32 FallbackTeam) const;

	/** 매치가 끝나면 서버가 정한 MVP 하이라이트(이긴 팀 MVP, 무승부면 팀마다). Player의 것이 없으면 null. */
	const FWDHighlightClip* FindHighlight(const AWDPlayerState* Player) const;

	/** 팀별 플레이어 수. 팀을 채우기만 하는 봇과 관전자는 세지 않는다. */
	TArray<int32> GetTeamPlayerCounts() const;
	/** 팀을 바꾼 뒤 팀이 가장 작은 팀보다 이만큼까지 많을 수 있다. */
	int32 GetMaxTeamImbalance() const { return MaxTeamImbalance; }
	/** 한 팀의 최대 인원 (봇 포함). 봇이 플레이어에게 자리를 내준다. */
	int32 GetMaxTeamSize() const { return MaxTeamSize; }
	/**
	 * Player가 지금 Team으로 옮길 수 있는지. 가능하면 Changed. 팀만 보므로 모든 머신이 판단할 수 있으며,
	 * 서버는 팀 변경 사이의 쿨다운도 적용한다.
	 */
	EWDTeamChangeResult CheckTeamChange(const AWDPlayerState* Player, int32 Team) const;

	/** 구매 메뉴용 무기. 도착 전이거나 게임 모드가 없으면 null. */
	const UWDWeaponCatalog* GetWeaponCatalog() const { return WeaponCatalog; }

	/** 라운드의 폭탄. 폭탄 지점이 없는 레벨이거나 도착 전이면 null. */
	AWDBomb* GetBomb() const { return Bomb; }

	// 서버 전용
	void ResetScores(int32 NumTeams, int32 InScoreToWin);
	void AddTeamScore(int32 Team, int32 Points);
	void AddRoundRecord(const FWDRoundRecord& Record);
	void SetScoreToWin(int32 InScoreToWin);
	void SetRound(const FWDRoundInfo& NewRound, double InPhaseEndTime);
	void SetPhaseEndTime(double Time);
	void SetWinningTeam(int32 Team);
	void SetWeaponCatalog(UWDWeaponCatalog* Catalog);
	void SetAgents(TArray<TObjectPtr<const UWDAgentDefinition>> InAgents);
	void SetBomb(AWDBomb* NewBomb);
	void SetMaxTeamImbalance(int32 Imbalance) { MaxTeamImbalance = Imbalance; }
	void SetMaxTeamSize(int32 Size) { MaxTeamSize = Size; }
	void SetPractice(bool bInPractice) { bPractice = bInPractice; }
	void SetHighlights(TArray<FWDHighlightClip> InHighlights);

	/** 로컬 플레이어의 팀. 로컬 플레이어가 없거나 팀이 아직 안 왔으면 INDEX_NONE. */
	int32 GetLocalTeam() const;
	/** 로컬 플레이어의 PlayerState나 팀이 도착하거나 바뀔 때. */
	void NotifyLocalTeamChanged();
	/** 어떤 플레이어의 팀이 도착하거나 바뀔 때. */
	void NotifyPlayerTeamChanged();
	/** 어떤 플레이어의 요원이 도착하거나 바뀔 때. */
	void NotifyPlayerAgentChanged();

	/** 이벤트는 서버를 포함한 모든 머신에서 발생한다. */

	/** 팀 점수나 승리 점수가 바뀌었다. */
	FWDOnGameStateChanged OnScoresChanged;
	/** 매치 상태, 라운드, 단계 종료 시각, 승자가 바뀌었다. */
	FWDOnGameStateChanged OnPhaseChanged;
	/** 플레이어가 들어오거나 나가거나 팀을 바꿨다. */
	FWDOnGameStateChanged OnPlayersChanged;
	FWDOnGameStateChanged OnWeaponCatalogChanged;
	/** 고를 요원이 도착했거나 플레이어의 요원이 도착하거나 바뀌었다. */
	FWDOnGameStateChanged OnAgentsChanged;
	/** 폭탄이 도착했거나 주인이나 상태가 바뀌었다. */
	FWDOnGameStateChanged OnBombChanged;
	/** 로컬 플레이어의 팀이 바뀌었거나 알려졌다. 로컬 플레이어가 있는 곳에서만 발생한다. */
	FWDOnGameStateChanged OnLocalTeamChanged;
	/** MVP 하이라이트가 도착했다. */
	FWDOnGameStateChanged OnHighlightsChanged;

private:
	UFUNCTION()
	void OnRep_Scores();
	UFUNCTION()
	void OnRep_Phase();
	UFUNCTION()
	void OnRep_WeaponCatalog();
	UFUNCTION()
	void OnRep_Bomb();
	UFUNCTION()
	void OnRep_Agents();
	UFUNCTION()
	void OnRep_Highlights();

	UPROPERTY(ReplicatedUsing = OnRep_Scores)
	TArray<int32> TeamScores;

	UPROPERTY(ReplicatedUsing = OnRep_Scores)
	int32 ScoreToWin = 100;

	UPROPERTY(ReplicatedUsing = OnRep_Scores)
	TArray<FWDRoundRecord> RoundHistory;

	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	FWDRoundInfo Round;

	/** 현재 매치 상태나 라운드 단계가 끝나는 서버 월드 시간. */
	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	double PhaseEndTime = -1.0;

	/** 무승부면 INDEX_NONE. */
	UPROPERTY(ReplicatedUsing = OnRep_Phase)
	int32 WinningTeam = INDEX_NONE;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponCatalog)
	TObjectPtr<UWDWeaponCatalog> WeaponCatalog;

	UPROPERTY(ReplicatedUsing = OnRep_Agents)
	TArray<TObjectPtr<const UWDAgentDefinition>> Agents;

	UPROPERTY(ReplicatedUsing = OnRep_Bomb)
	TObjectPtr<AWDBomb> Bomb;

	/** 게임 모드의 값. 클라이언트가 어떤 팀 변경이 허용되는지 알 수 있게 한다. */
	UPROPERTY(Replicated)
	int32 MaxTeamImbalance = 1;

	/** 게임 모드의 값. 클라이언트가 팀이 찼는지 알 수 있게 한다. */
	UPROPERTY(Replicated)
	int32 MaxTeamSize = 5;

	UPROPERTY(Replicated)
	bool bPractice = false;

	/** 매치 끝에 한 번 채운다. 클립 하나가 십수 KB라 이긴 팀 MVP 것만(무승부면 팀마다). */
	UPROPERTY(ReplicatedUsing = OnRep_Highlights)
	TArray<FWDHighlightClip> Highlights;

	/** 진영의 스폰 구역이 가장 바깥 스폰에서 얼마나 더 뻗는지. */
	UPROPERTY(EditDefaultsOnly, Category = "Round", meta = (ClampMin = "0", Units = "cm"))
	float SpawnAreaMargin = 600.f;

	/** 각 진영의 스폰 구역. 한 번 찾아 둔다: 공격 진영, 수비 진영 순. 못 찾으면 유효하지 않다. */
	mutable FBox SpawnAreas[2] = { FBox(ForceInit), FBox(ForceInit) };
};
