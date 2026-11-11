// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "WDBotSquad.generated.h"

class AWDBomb;
class AWDBotController;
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
};

/** 분대가 지금 짜 둔 계획. 같은 계획이면 다시 나누지 않는다(수비는 폭탄을 들든 떨어뜨리든 같은 자리를 지킴). */
enum class EWDSquadPlan : uint8
{
	None,
	Fetch,
	Hold,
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

	/** 떨어진 폭탄 · 해체하는 팀원을 엄호하는 반경. */
	UPROPERTY(Config)
	float CoverRadius = 700.f;

private:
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

	FDelegateHandle BombChangedHandle;
	FDelegateHandle PhaseChangedHandle;
};
