// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "WDFirstPersonCameraComponent.generated.h"

/**
 * First-person camera that can shake on top of the pawn's control rotation, for explosions. The shake is applied to
 * the component itself, so the first-person rig attached to it moves with the view.
 */
UCLASS()
class MULTIFPS_API UWDFirstPersonCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;

	/** Added on top of the view for a shake, then gone the next frame unless set again. */
	FRotator ViewShake = FRotator::ZeroRotator;
};
