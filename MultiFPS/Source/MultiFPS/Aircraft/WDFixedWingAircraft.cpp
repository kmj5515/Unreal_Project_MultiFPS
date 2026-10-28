// Copyright Epic Games, Inc. All Rights Reserved.

#include "Aircraft/WDFixedWingAircraft.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"

void AWDFixedWingAircraft::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	ThrottleLever = 0.f;
}

float AWDFixedWingAircraft::UpdateThrottle(float HeldAxis, float DeltaSeconds)
{
	ThrottleLever = FMath::Clamp(ThrottleLever + HeldAxis * ThrottleChangeRate * DeltaSeconds, 0.f, 1.f);
	return ThrottleLever;
}

void AWDFixedWingAircraft::ApplyFlightForces(const FWDFlightInput& Input, float DeltaSeconds)
{
	const float Gravity = -GetWorld()->GetGravityZ();
	const FVector Velocity = Hull->GetPhysicsLinearVelocity();
	const FVector Forward = Hull->GetForwardVector();
	const FVector Up = Hull->GetUpVector();

	const float ForwardSpeed = static_cast<float>(Velocity | Forward);
	const float Airspeed = FMath::Max(ForwardSpeed, 0.f);
	const float HalfStallSpeed = 0.5f * StallSpeed;
	const float ControlAuthority = FMath::Clamp((Airspeed - HalfStallSpeed) / HalfStallSpeed, 0.f, 1.f);

	const float Thrust = FMath::Clamp(Input.Throttle, 0.f, 1.f) * MaxThrustAccel * GetEngineSpool();
	const float LiftRatio = FMath::Min(FMath::Square(Airspeed / LiftSpeed), MaxLiftRatio);
	const FVector Slip = Velocity - Forward * ForwardSpeed;

	FVector Accel = Forward * Thrust;
	Accel += Up * (Gravity * LiftRatio);
	// The wings turn sideways and vertical slip along the nose, so the aircraft flies where it points
	Accel -= Slip * (SlipDamping * ControlAuthority);
	Accel -= Velocity * Velocity.Size() * Drag;
	Hull->AddForce(Accel, NAME_None, true);

	ApplyRateControl(
		Input.Pitch * MaxPitchRate * ControlAuthority,
		Input.Roll * MaxRollRate * ControlAuthority,
		Input.Yaw * MaxYawRate * FMath::Max(ControlAuthority, TaxiYawAuthority));
}
