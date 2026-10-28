// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Aircraft/WDAircraft.h"
#include "WDHelicopter.generated.h"

class UStaticMeshComponent;

/**
 * Arcade helicopter. The collective sets a climb rate and holds altitude at neutral, lift is boosted as the body
 * tilts so forward flight does not lose height, and the body levels itself when the stick is centred.
 *
 * The Blueprint subclass (Content/Blueprints/Vehicles) sets the body, seats, handling and the rotor's mesh.
 */
UCLASS()
class MULTIFPS_API AWDHelicopter : public AWDAircraft
{
	GENERATED_BODY()

public:
	AWDHelicopter();

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void ApplyFlightForces(const FWDFlightInput& Input, float DeltaSeconds) override;

	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Helicopter", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxClimbRate = 1200.f;

	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Helicopter", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxDescentRate = 900.f;

	/** How quickly vertical speed reaches the collective's target, per second. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Helicopter", meta = (ClampMin = "0"))
	float ClimbResponse = 1.5f;

	/** Upper limit on rotor lift, as an acceleration (cm/s^2). */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Helicopter", meta = (ClampMin = "0"))
	float MaxLiftAccel = 2450.f;

	/** Tilt compensation stops growing past this tilt (cosine of the angle from vertical). */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Helicopter", meta = (ClampMin = "0.05", ClampMax = "1"))
	float MinLiftCompensationCos = 0.4f;

	/** Quadratic drag on horizontal speed, which sets the top speed. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Helicopter", meta = (ClampMin = "0"))
	float HorizontalDrag = 1.4e-5f;

	/** Rotation rate (deg/s) per degree of pitch or roll used to level the body when the stick is centred. 0 disables it. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Helicopter", meta = (ClampMin = "0"))
	float AutoLevelRate = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Helicopter", meta = (ClampMin = "0"))
	float RotorRPM = 300.f;

	/** Spun at RotorRPM while the engine runs. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<UStaticMeshComponent> MainRotor;
};
