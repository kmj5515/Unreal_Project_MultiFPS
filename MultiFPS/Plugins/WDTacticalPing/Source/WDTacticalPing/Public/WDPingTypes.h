#pragma once

#include "CoreMinimal.h"
#include "Engine/NetSerialization.h"
#include "WDPingTypes.generated.h"

class APlayerState;

/** 핑이 가리키는 것. 서버가 맞힌 것을 보고 정한다(IWDPingTarget). */
UENUM()
enum class EWDPingKind : uint8
{
	/** 바닥이나 벽의 한 지점. 여기로 가라, 여기를 봐라. */
	Location,
	/** 적. 이 머신에 도달해 있는 동안 마커가 따라간다. */
	Enemy,
	/** 목표물(폭탄, 깃발 등). 마커가 따라간다. 무엇인지는 게임이 정한다. */
	Objective,
};

/** 한 플레이어가 월드에 찍은 핑. 서버가 같은 팀 모두에게 보낸다. */
USTRUCT()
struct WDTACTICALPING_API FWDPing
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<APlayerState> Pinger;

	UPROPERTY()
	EWDPingKind Kind = EWDPingKind::Location;

	/** 찍은 위치. 대상 핑은 대상이 이 머신에 있는 동안 Target 위치에 표시한다. */
	UPROPERTY()
	FVector_NetQuantize Location = FVector::ZeroVector;

	/** 표시한 적이나 목표물. Location 핑이거나 대상이 이 머신에 없으면(복제 범위 밖) null. */
	UPROPERTY()
	TWeakObjectPtr<AActor> Target;

	/** 유지되는 시간(초). */
	UPROPERTY()
	float Lifetime = 0.f;

	/**
	 * 지금 표시할 위치. 대상이 이 머신에 있으면 대상 위, 아니면 찍은 위치.
	 * 대상이 더는 표시할 수 없으면(IWDPingTarget::IsPingMarkable, 예: 죽음 · 주워짐) false.
	 */
	bool GetShownLocation(FVector& OutLocation) const;
};
