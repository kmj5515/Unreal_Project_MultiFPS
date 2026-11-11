// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Comms/WDPingTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDPingSubsystem.generated.h"

class AWDPlayerState;

/** 플레이어가 핑을 찍었다(Ping). 내렸으면 Ping이 null. 봇의 알림(PingEnemy)은 오지 않는다. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FWDOnPlayerPinged, AWDPlayerState& /*Pinger*/, const FWDPing* /*Ping*/);

/**
 * 서버: 진행 중인 핑, 플레이어당 하나. 핑이 무엇을 가리키는지 정하고, 도배를 막고, 각 핑을 핑 찍은 사람의
 * 팀에 보낸다(UWDPingComponent::ClientReceivePing). 플레이어는 컨트롤러의 UWDPingComponent로 핑을 찍고,
 * 봇은 찾은 적을 알린다(PingEnemy).
 */
UCLASS()
class MULTIFPS_API UWDPingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Pinger가 ViewLocation에서 본 Location을 표시한다. HitActor를 맞혔으면 그 대상에 건다. 시점이 닿지
	 * 않는 적은 지점으로 표시한다. 자기 지점에 다시 찍으면 내린다. 도배로 막히면 false.
	 */
	bool Ping(AWDPlayerState* Pinger, const FVector& ViewLocation, const FVector& Location, AActor* HitActor);

	/** 봇 Pinger가 Enemy를 알린다. 팀의 누군가 이미 표시했거나 최근에 하나를 알렸으면 하지 않는다. */
	void PingEnemy(AWDPlayerState* Pinger, AActor* Enemy);

	/** 플레이어가 핑을 찍을 수 있는 최대 거리. */
	static constexpr float MaxDistance = 100000.f;

	/** 서버: 봇 분대가 사람의 핑을 따른다(UWDBotSquad). */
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
	FActivePing& FindOrAddEntry(AWDPlayerState* Pinger);
	/** Now 시점에 도배 제한 안이면 true. 그러면 핑을 기록한다. */
	static bool ConsumeAllowance(FActivePing& Entry, double Now);

	/** Ping을 핑 찍은 사람의 팀에 보낸다. null이면 그 사람의 핑을 내린다. */
	void Broadcast(AWDPlayerState& Pinger, const FWDPing* Ping) const;

	/** HitActor의 Location을 맞힌 핑이 Pinger에게 표시하는 것과 따라갈 병사나 폭탄. 지점이면 OutTarget은 null. */
	EWDPingKind Classify(AActor* HitActor, const FVector& Location, const AWDPlayerState& Pinger, AActor*& OutTarget) const;

	/** ViewLocation과 Location 사이에 Target이나 핑 찍은 사람의 폰 외에는 아무것도 없다. */
	bool CanSee(const AWDPlayerState& Pinger, const FVector& ViewLocation, const FVector& Location, const AActor& Target) const;

	TMap<TWeakObjectPtr<AWDPlayerState>, FActivePing> Pings;

	/** 각 팀의 봇이 마지막으로 적을 알린 시각. */
	TMap<int32, double> LastBotCalloutTimes;
};
