// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "WDNavGapCheck.generated.h"

/**
 * 맵 검사: 내비메시는 지나갈 수 있다는데 캐릭터 캡슐이 들어가지 않는 곳(소품 · 벽 사이 좁은 틈)을 찾는다.
 * 봇이 그런 곳으로 길을 잡으면 끼인다. Tools/Map/check_nav_gaps.py가 불러 AWDNavBlockArea를 놓는다.
 */
UCLASS()
class MULTIFPS_API UWDNavGapCheck : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * 기본 내비메시에서 플레이어 시작 지점과 이어진 폴리곤 안을 20cm 격자로 캡슐(반지름 = 에이전트 반지름 × RadiusScale)을 놓아 보고
	 * Pawn 채널로 막히는 점의 바닥 위치를 돌려준다. 내비메시 가장자리는 에이전트 반지름만큼 깎여 있어
	 * 반지름을 줄인 캡슐은 정상 가장자리에서 걸리지 않고, 몇 cm 틈 같은 곳만 걸린다.
	 */
	UFUNCTION(BlueprintCallable, Category = "Navigation", meta = (WorldContext = "WorldContext"))
	static TArray<FVector> FindBlockedNavPoints(const UObject* WorldContext, float RadiusScale = 0.5f);

	/** 내비메시를 만드는 중이면 true(검사 전에 끝날 때까지 기다린다). 내비게이션 시스템이 없으면 false. */
	UFUNCTION(BlueprintCallable, Category = "Navigation", meta = (WorldContext = "WorldContext"))
	static bool IsNavigationBuilding(const UObject* WorldContext);
};
