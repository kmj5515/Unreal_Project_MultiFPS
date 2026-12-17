// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "WDFirstPersonCameraComponent.generated.h"

/**
 * 폭발 등에 컨트롤 회전 위로 흔들 수 있는 1인칭 카메라. 흔들림은 컴포넌트 자체에 적용되므로
 * 여기 달린 1인칭 리그도 시점과 함께 움직인다.
 */
UCLASS()
class MULTIFPS_API UWDFirstPersonCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;

	/** 흔들림을 위해 시점 위에 더하며, 다시 설정하지 않으면 다음 프레임에 사라진다. */
	FRotator ViewShake = FRotator::ZeroRotator;

	/** 폭탄 설치 · 해체처럼 시점을 잠시 숙이는 양. 컨트롤 회전은 그대로라 끝나면 원래 시선으로 돌아온다. */
	FRotator ViewTilt = FRotator::ZeroRotator;
};
