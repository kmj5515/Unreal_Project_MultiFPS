// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameplayEffect.h"
#include "WDBlindedEffect.generated.h"

/**
 * 호출자가 DurationDataName으로 정한 시간 동안 섬광에 실명한다: State.Blinded를 부여해 봇이 목표를
 * 고르지 못하게 한다. 플레이어의 하얘지는 화면은 AWDPlayerController::ClientFlashed가 따로 재생한다.
 */
UCLASS()
class MULTIFPS_API UWDGameplayEffect_Blinded : public UGameplayEffect
{
	GENERATED_BODY()

public:
	UWDGameplayEffect_Blinded();

	static const FName DurationDataName;
};
