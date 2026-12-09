// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDPractice.generated.h"

/** 연습장에서 플레이어가 게임 메뉴로 보내는 요청(AWDGameMode::HandlePracticeCommand). */
UENUM()
enum class EWDPracticeCommand : uint8
{
	/** 바라보는 곳에 가만히 선 표적. */
	AddStandingTarget,
	/** 바라보는 곳에서 좌우로 오가는 표적. */
	AddMovingTarget,
	/** 평소처럼 싸우는 적 봇. */
	AddFightingBot,
	RemoveBots,
	/** 폭탄을 새로 받는다. 설치된 폭탄도 치운다. */
	GiveBomb,
	MAX UMETA(Hidden),
};

/** 연습장 봇의 행동. None이면 평소 봇. */
UENUM()
enum class EWDPracticeDrill : uint8
{
	None,
	/** 제자리에서 놓인 방향을 본다. 쏘지 않는다. */
	Stand,
	/** 놓인 자리를 중심으로 좌우로 오간다. 쏘지 않는다. */
	Strafe,
};

namespace WDPractice
{
	/** 게임 모드를 연습장으로 여는 URL 옵션(값 없음). */
	inline const TCHAR* Option = TEXT("Practice");
}
