#pragma once

#include "CoreMinimal.h"
#include "GenericTeamAgentInterface.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDPingTypes.h"
#include "WDPingSubsystem.generated.h"

class APlayerState;

/** 플레이어가 핑을 찍었다(Ping). 내렸으면 Ping이 null. 봇의 알림(PingEnemy)은 오지 않는다. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnPlayerPinged, APlayerState& /*Pinger*/, const FWDPing* /*Ping*/);

/** 도배 제한 계산. 월드 없이 검증할 수 있게 밖에 둔다(Tests/WDTacticalPingTests.cpp). */
namespace WDPingRules
{
	/** Window초 동안 Count개까지. 허용되면 Now를 기록하고 true. RecentTimes에서 창 밖의 기록은 지운다. */
	WDTACTICALPING_API bool ConsumeAllowance(TArray<double, TInlineAllocator<4>>& RecentTimes, double Now, int32 Count, double Window);
}

/**
 * 서버: 진행 중인 핑, 플레이어당 하나. 핑이 무엇을 가리키는지 정하고(IWDPingTarget), 도배를 막고, 각 핑을 핑 찍은
 * 사람의 팀에만 보낸다(UWDPingComponent::ClientReceivePing). 팀은 PlayerState의 IGenericTeamAgentInterface로 구분한다.
 * 플레이어는 컨트롤러의 UWDPingComponent로 핑을 찍고, 봇은 찾은 적을 알린다(PingEnemy).
 */
UCLASS()
class WDTACTICALPING_API UWDPingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Pinger가 ViewLocation에서 본 Location을 표시한다. HitActor를 맞혔으면 그 대상에 건다. 시점이 닿지
	 * 않는 대상은 지점으로 표시한다(벽 너머 적 위치 노출 방지). 자기 지점에 다시 찍으면 내린다. 도배로 막히면 false.
	 */
	bool Ping(APlayerState* Pinger, const FVector& ViewLocation, const FVector& Location, AActor* HitActor);

	/** 봇 Pinger가 Enemy를 알린다. 팀의 누군가 이미 근처 적을 표시했거나 최근에 알렸으면 하지 않는다. */
	void PingEnemy(APlayerState* Pinger, AActor* Enemy);

	/** 서버: 근처에 닿은 핑도 받는 목표물(IWDPingTarget::GetPingSnapRadius). 목표물이 플레이에 들어가고 나올 때 호출한다. */
	void RegisterSnapTarget(AActor* Target);
	void UnregisterSnapTarget(AActor* Target);

	/** 플레이어가 핑을 찍을 수 있는 최대 거리(cm). */
	static constexpr float MaxDistance = 100000.f;

	/** 서버: 사람의 핑. 예: 봇 분대가 따라간다. */
	FWDOnPlayerPinged OnPlayerPinged;

private:
	struct FActivePing
	{
		FWDPing Ping;
		double ExpireTime = 0.0;
		/** 도배 제한용으로, 이 플레이어의 최근 핑이 나간 시각. */
		TArray<double, TInlineAllocator<4>> RecentTimes;
	};

	/** Pinger의 항목. 처음 쓸 때 만들고 나간 플레이어의 항목은 지운다. */
	FActivePing& FindOrAddEntry(APlayerState* Pinger);

	/** Ping을 핑 찍은 사람의 팀에 보낸다. null이면 그 사람의 핑을 내린다. */
	void Broadcast(APlayerState& Pinger, const FWDPing* Ping) const;

	/** HitActor의 Location을 맞힌 핑의 종류와 따라갈 대상. 지점이면 OutTarget은 null. */
	EWDPingKind Classify(AActor* HitActor, const FVector& Location, FGenericTeamId PingerTeam, AActor*& OutTarget) const;

	/** ViewLocation과 Location 사이에 Target이나 핑 찍은 사람의 폰 외에는 아무것도 없다. */
	bool CanSee(const APlayerState& Pinger, const FVector& ViewLocation, const FVector& Location, const AActor& Target) const;

	TMap<TWeakObjectPtr<APlayerState>, FActivePing> Pings;

	TArray<TWeakObjectPtr<AActor>> SnapTargets;

	/** 각 팀의 봇이 마지막으로 적을 알린 시각. */
	TMap<uint8, double> LastBotCalloutTimes;
};
