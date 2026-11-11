// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AI/WDTacticalSpot.h"
#include "Engine/TimerHandle.h"
#include "UObject/Object.h"
#include "WDBotSquad.generated.h"

class AWDBomb;
class AWDBombSite;
class AWDBotController;
class AWDCharacter;
class AWDGameMode;
class AWDGameState;

/** 분대가 봇에게 준 역할. None이면 봇이 스스로 판단한다(AWDBotController 설명). */
enum class EWDBotRole : uint8
{
	None,
	/** 떨어진 폭탄을 주우러 가는 한 명. */
	Retriever,
	/** 떨어진 폭탄 근처를 지키며 줍는 팀원을 엄호. */
	Escort,
	/** 설치된 폭탄이 보이는 자리에서 해체하러 오는 적을 기다림. */
	PostPlant,
	/** 설치된 폭탄을 해체하러 가는 한 명. */
	Defuser,
	/** 해체하는 팀원을 엄호. */
	DefuseCover,
	/** 설치 전 수비: 찍어 둔 자리(AWDTacticalSpot)에 서서 입구를 겨눈다. */
	Hold,
	/** 공격: 진입 대기 자리에 모여 들어갈 신호를 기다린다. 폭탄 든 봇도. */
	Stage,
	/** 공격: 다른 지점에 먼저 들어가 수비를 끈다. */
	Fake,
};

/** 공격이 라운드마다 고르는 진입 방식. */
enum class EWDAttackStyle : uint8
{
	Undecided,
	/** 모이지 않고 바로 간다(역할 없이 봇이 혼자 판단). */
	Rush,
	/** 진입 대기 자리에 모두 모였다가 한꺼번에 들어간다. */
	Execute,
	/** 둘이 다른 지점에 먼저 들어가 수비를 끌고, 나머지는 모여 있다가 그 뒤에 들어간다. */
	Fake,
};

/** 분대가 지금 짜 둔 계획. 같은 계획이면 다시 나누지 않는다(수비는 폭탄을 들든 떨어뜨리든 같은 자리를 지킴). */
enum class EWDSquadPlan : uint8
{
	None,
	Fetch,
	Hold,
	Stage,
	PostPlant,
	Retake,
	/** 아직 나누지 않음. 다음 Reassign이 반드시 나눈다. */
	Unassigned,
};

struct FWDBotOrder
{
	EWDBotRole Role = EWDBotRole::None;
	/** 갈 곳. Radius가 0이면 정확히 이 자리, 아니면 Radius 안 아무 데. */
	FVector Location = FVector::ZeroVector;
	float Radius = 0.f;
	/** 적이 올 것으로 보는 곳. 거기를 겨누고, 그쪽에서 가려지는 자리를 고른다. */
	TOptional<FVector> WatchFrom;
};

/**
 * 한 팀의 봇들을 묶어 역할을 나눈다. 봇이 각자 판단하면 다 같이 폭탄에 몰리거나 설치 뒤 한 곳에 겹쳐서.
 * 게임 상태가 바뀌는 순간(폭탄 떨어짐 · 주움 · 설치, 페이즈, 팀원 사망)에만 다시 나눈다 — 매 판단마다 계산하지 않는다.
 * - 폭탄이 떨어지면(공격) 가장 가까운 봇 하나가 줍고 나머지는 그 근처를 엄호한다.
 * - 설치되면(공격) 지점에 찍어 둔 설치 뒤 자리(AWDTacticalSpot)를 먼저 나눠 준다. 모자라면 수비가 들어올 길(수비 스폰 ·
 *   다른 지점에서 폭탄까지의 내비 경로)을 구하고, 폭탄이 보이면서 그 길에서 가려지는 자리를 내비메시에서 찾아 봇마다 다른
 *   각도로 하나씩 준다. 봇은 그 자리에서 맡은 길(찍어 둔 자리는 그 화살표)을 겨누고 기다린다.
 * - 설치 전(수비) 봇마다 지점을 정하고(AWDBotController::GetTeamOrder 순) 그 지점에 찍어 둔 수비 자리를 하나씩 준다.
 *   자리가 없으면 역할 없이 봇이 지점 주변에서 엄폐할 곳을 스스로 고른다.
 * - 공격 계획: 폭탄을 봇이 들면 라운드마다 지점과 진입 방식(EWDAttackStyle)을 고른다. Execute · Fake는 지점의 진입 대기
 *   자리(Stage)에 모두 모였다가(또는 기다리다 시간이 되면) 함께 들어간다. Fake는 둘이 다른 지점에 먼저 들어가고, 그쪽이 적과
 *   마주치면 나머지가 들어간다. 대기 중에는 지점용 연막 · 섬광을 아끼고, 들어가며 지점에 가까워지면 쓴다.
 * - 정보 공유: 봇이 적을 보거나 들으면(ReportEnemy) 가까운 팀원이 그쪽을 경계한다. 한 지점에 적이 몰리면 수비는 다른
 *   지점에 한 명만 남기고 지원 가고, 공격은 폭탄 든 봇이 아직 멀면 수비가 적은 지점으로 바꾼다(라운드에 한 번씩).
 * - 설치되면(수비) 가장 가까운 봇 하나가 해체하고 나머지는 폭탄 주변을 엄호한다.
 * 서버에만 있다. AWDGameMode::GetBotSquad가 팀마다 만든다.
 */
UCLASS(Config = Game)
class MULTIFPS_API UWDBotSquad : public UObject
{
	GENERATED_BODY()

public:
	void Init(AWDGameMode& InGameMode, AWDGameState& InGameState, int32 InTeam);
	virtual void BeginDestroy() override;

	/** Bot에게 준 역할. 없으면 null. */
	const FWDBotOrder* GetOrder(const AWDBotController& Bot) const;

	/** 팀원이 죽었다. 그 역할을 다른 봇에게 넘긴다. */
	void HandleMemberDied();

	/**
	 * 팀 봇이 적을 보거나(bSeen) 그 적의 소리를 들었다. 지각 이벤트마다 부른다.
	 * 가까운 팀원에게 알리고, 한 지점에 몰린 적 수로 수비 지원 이동 · 공격 지점 바꾸기를 판단한다.
	 */
	void ReportEnemy(const AWDBotController& Reporter, const AWDCharacter& Enemy, const FVector& Location, bool bSeen);

protected:
	/** 설치 뒤 지킬 자리를 찾는 반경과, 폭탄에 너무 붙지 않는 최소 거리. */
	UPROPERTY(Config)
	float PostPlantRadius = 1500.f;

	UPROPERTY(Config)
	float PostPlantMinDistance = 450.f;

	/** 자리 후보 수. 설치 때 한 번만 계산한다. */
	UPROPERTY(Config)
	int32 PostPlantSamples = 40;

	/** 폭탄에서 이 경로 거리만큼 떨어진 곳을 적이 들어오는 입구로 본다. */
	UPROPERTY(Config)
	float ApproachDistance = 1500.f;

	/** 떨어진 폭탄 · 해체하는 팀원을 엄호하는 반경. 자리 없이 지원 간 수비도 이 반경 안에서 지킨다. */
	UPROPERTY(Config)
	float CoverRadius = 700.f;

	/** 본 적을 이 거리 안의 팀원에게 알린다. 먼 팀원은 벽 너머를 보게 될 뿐이라 알리지 않는다. */
	UPROPERTY(Config)
	float ShareRadius = 3000.f;

	/** 같은 적을 다시 알리는 간격(초). 지각 이벤트가 몰려도 팀원 경계를 매번 덮지 않게. */
	UPROPERTY(Config)
	float ShareInterval = 2.f;

	/** 이 시간(초) 안에 보거나 들은 적만 센다. */
	UPROPERTY(Config)
	float ContactMemory = 10.f;

	/** 지점 중심에서 이 거리 안의 적을 그 지점의 적으로 센다(초크까지 들어감). */
	UPROPERTY(Config)
	float SiteContactRadius = 2500.f;

	/** 수비: 한 지점에 적이 이만큼 보이면 다른 지점에서 한 명만 남기고 지원 간다. 라운드에 한 번. */
	UPROPERTY(Config)
	int32 RotateEnemyCount = 2;

	/** 공격: 가려던 지점에 수비가 이만큼 보이면 수비가 적은 지점으로 바꾼다. 라운드에 한 번. */
	UPROPERTY(Config)
	int32 RerouteEnemyCount = 3;

	/** 공격: 폭탄 든 봇이 지점에서 이보다 가까우면 이미 들어간 것으로 보고 바꾸지 않는다. */
	UPROPERTY(Config)
	float RerouteMinDistance = 2500.f;

	/** 공격 진입 방식을 고르는 가중치. Rush · Execute · Fake 순. */
	UPROPERTY(Config)
	TArray<float> AttackStyleWeights = { 3.f, 5.f, 2.f };

	/** Fake로 다른 지점에 보내는 봇 수와, Fake를 고를 수 있는 최소 봇 수. */
	UPROPERTY(Config)
	int32 FakeCount = 2;

	UPROPERTY(Config)
	int32 MinFakeTeam = 4;

	/** 대기 자리에서 이 거리(cm) 안이면 도착으로 친다. */
	UPROPERTY(Config)
	float StageArriveDistance = 300.f;

	/** 첫 봇이 도착하고 이 시간(초)이 지나면 다 모이지 않아도 들어간다. */
	UPROPERTY(Config)
	float StageWaitTime = 15.f;

	/** 모이기 시작하고 이 시간(초)이 지나면 아무도 도착하지 못했어도 들어간다(길이 막힌 자리 등). */
	UPROPERTY(Config)
	float StageMaxTime = 35.f;

	/** 다 모이고 이 시간(초) 뒤 들어간다. 마지막 봇이 자리를 잡고 몸을 돌릴 틈. */
	UPROPERTY(Config)
	float StageSettleTime = 1.f;

	/** Fake: 모인 뒤 페이크 쪽이 적과 마주치지 않아도 이 시간(초)이 지나면 들어간다. 마주치면 FakeFollowTime 뒤. */
	UPROPERTY(Config)
	float FakeWaitTime = 12.f;

	UPROPERTY(Config)
	float FakeFollowTime = 3.f;

	/** 라운드 남은 시간(초)이 이보다 적으면 기다리지 않고 들어간다. 설치할 시간이 있어야 한다. */
	UPROPERTY(Config)
	float GoTimeLeft = 40.f;

	/** 모이는 동안 도착을 확인하는 간격(초). 매 프레임 확인하지 않는다. */
	UPROPERTY(Config)
	float StageCheckInterval = 0.5f;

private:
	/** 내비메시로 내린 찍은 자리. */
	struct FWDPlacedSpot
	{
		FVector Location = FVector::ZeroVector;
		FVector Watch = FVector::ZeroVector;
		int32 Priority = 0;
	};

	/** Site의 Kind 자리를 우선순위 높은 순(같으면 무작위)으로. 내비메시에 못 내리는 자리는 한 번 경고하고 뺀다. */
	TArray<FWDPlacedSpot> GetSpots(EWDTacticalSpotKind Kind, const AWDBombSite* Site) const;

	struct FWDSighting
	{
		FVector Location = FVector::ZeroVector;
		double Time = 0.0;
		double SharedTime = -UE_BIG_NUMBER;
	};

	/** 라운드마다 비운다. */
	void ResetRound();
	/** Site 근처에서 ContactMemory 안에 보거나 들은 살아 있는 적 수. */
	int32 CountEnemiesNear(const AWDBombSite& Site) const;
	/** Location에서 SiteContactRadius 안의 가장 가까운 지점. 없으면 null. */
	AWDBombSite* FindSiteNear(const FVector& Location) const;
	void ShareSighting(const AWDBotController& Reporter, const FVector& Location);
	void ConsiderRotation(const AWDBombSite& Site, const FVector& Contact);
	void ConsiderReroute(const AWDBombSite& Site);
	/** 이번 라운드 공격 지점과 진입 방식. 폭탄 든 봇이 있을 때 한 번. */
	void ChooseAttack(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members);
	void AssignStage(const TArray<AWDBotController*>& Members);
	/** 모이는 동안 StageCheckInterval마다: 다 모였거나 기다릴 만큼 기다렸으면 들어간다. */
	void CheckStage();
	void Go(const TCHAR* Reason);
	void HandleGameStateChanged(AWDGameState* ChangedGameState);
	void Reassign();
	/** 살아 있는 팀 봇. */
	TArray<AWDBotController*> GetLivingMembers() const;
	void AssignDropped(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members);
	void AssignPostPlant(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members);
	void AssignRetake(const AWDBomb& Bomb, const TArray<AWDBotController*>& Members);
	void AssignHold(const TArray<AWDBotController*>& Members);
	/** 적이 폭탄으로 들어올 입구들: 적 스폰과 다른 폭탄 지점에서 오는 경로가 폭탄에서 ApproachDistance 되는 점. */
	TArray<FVector> FindApproaches(const FVector& BombLocation, FName EnemyStartTag) const;
	static AWDBotController* PopNearest(TArray<AWDBotController*>& Members, const FVector& Location);
	void LogOrder(const AWDBotController& Bot, const FWDBotOrder& Order, const TCHAR* What) const;

	TWeakObjectPtr<AWDGameMode> GameMode;
	TWeakObjectPtr<AWDGameState> GameState;
	int32 Team = INDEX_NONE;

	TMap<TWeakObjectPtr<const AWDBotController>, FWDBotOrder> Orders;

	/** 같은 계획으로 다시 나누지 않게(설치된 자리를 사망마다 다시 계산하지 않음). */
	EWDSquadPlan AssignedPlan = EWDSquadPlan::Unassigned;
	/** 폭탄이 떨어진 시각. 주울 때 걸린 시간을 남긴다. */
	double DropTime = -1.0;

	TMap<TWeakObjectPtr<const AWDCharacter>, FWDSighting> Sightings;
	/** 설치 전 수비 봇이 맡은 지점(AWDBombSite::GetAll 순서). 지원 이동 때 남길 봇과 보낼 봇을 가린다. */
	TMap<TWeakObjectPtr<const AWDBotController>, int32> HoldSites;
	bool bRotated = false;
	bool bRerouted = false;

	EWDAttackStyle AttackStyle = EWDAttackStyle::Undecided;
	TWeakObjectPtr<AWDBombSite> AttackSite;
	TWeakObjectPtr<AWDBombSite> FakeSite;
	/** Fake로 보낸 봇. 폭탄이 떨어졌다 다시 모일 때도 같은 봇이 간다. */
	TSet<TWeakObjectPtr<const AWDBotController>> Fakers;
	/** 신호가 나서 이번 라운드는 더 모이지 않는다. */
	bool bAttackGo = false;
	double StageStartTime = -1.0;
	double FirstArrivalTime = -1.0;
	double AllArrivedTime = -1.0;
	double FakeContactTime = -1.0;
	FTimerHandle StageTimer;

	/** 내비메시 밖이라 경고한 자리. 라운드마다 같은 경고를 남기지 않게. */
	mutable TSet<TWeakObjectPtr<const AWDTacticalSpot>> WarnedSpots;

	FDelegateHandle BombChangedHandle;
	FDelegateHandle PhaseChangedHandle;
};
