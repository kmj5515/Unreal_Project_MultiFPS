// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Camera/PlayerCameraManager.h"
#include "WDPlayerCameraManager.generated.h"

/**
 * While its dead player watches a teammate (AWDPlayerController::GetSpectatedPawn), the view orbits that teammate
 * behind their shoulder, or their vehicle, turned by the player's own mouse and pulled in short of walls. Otherwise
 * the view is the possessed pawn's camera as usual.
 *
 * Every view is made for the default field of view; the player's own (UWDGameUserSettings::GetFieldOfView) widens or
 * narrows it here, so cameras on foot, aiming, in vehicles and spectating all follow the setting.
 */
UCLASS()
class MULTIFPS_API AWDPlayerCameraManager : public APlayerCameraManager
{
	GENERATED_BODY()

protected:
	virtual void UpdateViewTarget(FTViewTarget& OutVT, float DeltaTime) override;

	/** How far behind a teammate on foot the view sits. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (ClampMin = "0", Units = "cm"))
	float SpectateArmLength = 250.f;

	/** How far to the right of their head, so the view looks past them. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (Units = "cm"))
	float SpectateShoulderOffset = 50.f;

	/** For a vehicle, the arm is the vehicle's size times this. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (ClampMin = "0"))
	float SpectateVehicleArmScale = 1.5f;

	/** Radius of the sweep that keeps the view out of walls. */
	UPROPERTY(EditDefaultsOnly, Category = "Spectate", meta = (ClampMin = "0", Units = "cm"))
	float SpectateProbeRadius = 12.f;

private:
	/** The orbiting view of a teammate, at the default field of view. */
	void UpdateSpectateView(const APawn* Watched, FTViewTarget& OutVT) const;
};
