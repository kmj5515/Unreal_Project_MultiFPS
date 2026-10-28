// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraComponent.h"
#include "WDFirstPersonCameraComponent.generated.h"

/**
 * First-person camera that can roll on top of the pawn's control rotation, for leaning, and shake, for explosions.
 * The roll is applied to the component itself, so the first-person rig attached to it rolls with the view.
 */
UCLASS()
class MULTIFPS_API UWDFirstPersonCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;

	/** Degrees, positive rolls the view to the right. */
	float ViewRoll = 0.f;

	/** Added on top of the view for a shake, then gone the next frame unless set again. */
	FRotator ViewShake = FRotator::ZeroRotator;
};
