// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Aircraft/WDAircraft.h"
#include "WDFixedWingAircraft.generated.h"

/**
 * Arcade fixed-wing aircraft. W/S move the throttle lever, which stays where it was left. Lift grows with
 * airspeed, sideways and vertical slip is turned into forward motion so the aircraft flies where it points,
 * and control authority fades below stall speed.
 *
 * The Blueprint subclass (Content/Blueprints/Vehicles) sets the body, seats and handling.
 */
UCLASS()
class MULTIFPS_API AWDFixedWingAircraft : public AWDAircraft
{
	GENERATED_BODY()

public:
	virtual void NotifyControllerChanged() override;
	virtual float GetStallSpeed() const override { return StallSpeed; }

protected:
	virtual void ApplyFlightForces(const FWDFlightInput& Input, float DeltaSeconds) override;
	virtual float UpdateThrottle(float HeldAxis, float DeltaSeconds) override;

	/** Full throttle travel per second while W or S is held. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|FixedWing", meta = (ClampMin = "0"))
	float ThrottleChangeRate = 0.5f;

	/** Engine thrust at full throttle, as an acceleration (cm/s^2). */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|FixedWing", meta = (ClampMin = "0"))
	float MaxThrustAccel = 1500.f;

	/** Airspeed below which the controls lose authority; they are dead at half this speed. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|FixedWing", meta = (ClampMin = "1", Units = "cm/s"))
	float StallSpeed = 2500.f;

	/** Airspeed at which wing lift equals gravity. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|FixedWing", meta = (ClampMin = "1", Units = "cm/s"))
	float LiftSpeed = 3500.f;

	/** Upper limit on lift, in multiples of gravity. Above 1 the aircraft climbs by itself at high speed; turning comes from SlipDamping. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|FixedWing", meta = (ClampMin = "0"))
	float MaxLiftRatio = 1.f;

	/** How quickly slip toward the side or the belly is turned along the nose, per second. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|FixedWing", meta = (ClampMin = "0"))
	float SlipDamping = 2.f;

	/** Quadratic drag, which sets the top speed. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|FixedWing", meta = (ClampMin = "0"))
	float Drag = 1.85e-5f;

	/** Yaw authority kept at low speed so the aircraft can steer while taxiing. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|FixedWing", meta = (ClampMin = "0", ClampMax = "1"))
	float TaxiYawAuthority = 0.3f;

private:
	/** Piloting client: throttle lever position, 0..1. */
	float ThrottleLever = 0.f;
};
