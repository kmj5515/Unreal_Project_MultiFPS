// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDPingTypes.generated.h"

class AWDPlayerState;

/** 핑이 가리키는 것. 서버가 맞힌 것을 보고 정한다. */
UENUM()
enum class EWDPingKind : uint8
{
	/** 바닥이나 벽의 한 지점. 여기로 가라, 여기를 봐라. */
	Location,
	/** 적 병사. 이 머신에 도달해 있는 동안 마커가 따라간다. */
	Enemy,
	/** 떨어졌거나 설치된 폭탄. 마커가 따라간다. */
	Bomb,
};

/** 한 플레이어가 월드에 찍은 핑. 서버가 같은 팀 모두에게 보낸다. */
USTRUCT()
struct FWDPing
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AWDPlayerState> Pinger;

	UPROPERTY()
	EWDPingKind Kind = EWDPingKind::Location;

	/** 찍은 위치. Enemy 핑은 대상이 이 머신에 있는 동안 Target 위치에 표시한다. */
	UPROPERTY()
	FVector_NetQuantize Location = FVector::ZeroVector;

	/** 표시한 적이나 폭탄. Location 핑이거나 대상이 이 머신에 없으면 null. */
	UPROPERTY()
	TWeakObjectPtr<AActor> Target;

	/** 유지되는 시간(초). */
	UPROPERTY()
	float Lifetime = 0.f;

	/**
	 * 지금 표시할 위치. 대상이 이 머신에 있으면 대상 위, 아니면 찍은 위치.
	 * 표시한 적이 죽었거나 표시한 폭탄이 주워졌으면 가리킬 것이 없으므로 false.
	 */
	bool GetShownLocation(FVector& OutLocation) const;
};
