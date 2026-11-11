// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDNavBlocker.generated.h"

class UNavModifierComponent;

/**
 * 내비메시가 지나갈 수 있다고 하는데 실제로는 막힌 곳(소품 충돌과 내비메시가 어긋난 곳)을 잠시 못 가는 곳으로 표시한다.
 * 봇이 같은 곳에 끼이면(AWDBotController::CheckStuck) 그 앞에 놓아, 그 뒤의 경로가 돌아가게 한다. 서버에만 있고 수명이 지나면 사라진다.
 * 놓일 때마다 로그를 남긴다 — 맵에서 고쳐야 할 곳이다.
 */
UCLASS(NotPlaceable, Transient)
class MULTIFPS_API AWDNavBlocker : public AActor
{
	GENERATED_BODY()

public:
	AWDNavBlocker();

	/** Location에 반지름 Radius(cm)로 놓는다. 이미 가까이 있으면 그것의 수명만 늘린다. */
	static void Place(UWorld& World, const FVector& Location, float Radius, float LifeSeconds);

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UNavModifierComponent> Modifier;
};
