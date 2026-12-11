// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "WDPlayerCameraManager.generated.h"

/**
 * 죽은 플레이어가 팀원을 관전하는 동안(AWDPlayerController::GetSpectatedPawn) 시점이 그 팀원의 어깨 뒤에서
 * 팀원이 겨누는 방향을 부드럽게 따라가고 벽 앞에서 당겨진다. 그 외에는 평소처럼 빙의한 폰의 카메라를 쓴다.
 *
 * 모든 시점은 기본 시야각 기준으로 만들어진다. 플레이어의 시야각(UWDGameUserSettings::GetFieldOfView)이 여기서
 * 이를 넓히거나 좁히므로 이동, 조준, 관전 카메라가 모두 설정을 따른다.
 */
UCLASS()
class MULTIFPS_API AWDPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

	/** 팀원 뒤로 시점이 떨어지는 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (ClampMin = "0", Units = "cm"))
	float SpectateArmLength = 250.f;

	/** 시점이 팀원을 비켜 보도록 머리 기준 오른쪽으로 벌리는 거리. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (Units = "cm"))
	float SpectateShoulderOffset = 50.f;

	/** 시점이 벽을 뚫지 않게 하는 스윕의 반지름. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (ClampMin = "0", Units = "cm"))
	float SpectateProbeRadius = 12.f;

	/** 팀원의 조준을 따라가는 빠르기(RInterpTo 속도). 봇의 빠른 시선 전환이 화면을 흔들지 않게. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (ClampMin = "0"))
	float SpectateTurnSpeed = 8.f;

	/** 팀원이 위아래로 크게 겨눠도 시점은 이 각도까지만 기운다(발밑 · 하늘만 보이지 않게). */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (ClampMin = "0", ClampMax = "89", Units = "deg"))
	float SpectateMaxPitch = 30.f;

	/** 죽는 순간 1인칭 눈에서 사망 카메라(AWDCharacter::DeathCamera)로 빠져나오는 시간. 0이면 바로 끊어 바꾼다. */
	UPROPERTY(EditDefaultsOnly, Category = "Death", meta = (ClampMin = "0", Units = "s"))
	float DeathBlendTime = 0.8f;

private:
	/** 팀원 어깨 뒤 시점. 기본 시야각 기준. */
	void UpdateSpectateView(const APawn* Watched, FTViewTarget& OutVT, float DeltaTime);

	FRotator SpectateRotation = FRotator::ZeroRotator;
	TWeakObjectPtr<const APawn> LastWatched;

	/** 살아 있는 동안 마지막 시점에서 사망 카메라 시점으로 섞는다. */
	void BlendDeathView(FTViewTarget& OutVT, float DeltaTime);

	/** 마지막으로 본 살아 있는 내 캐릭터의 시점(시야 설정 배율 전). */
	FMinimalViewInfo LastAliveView;
	bool bHasAliveView = false;
	float DeathBlendElapsed = 0.f;
};
