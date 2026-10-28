// Copyright Epic Games, Inc. All Rights Reserved.

#include "Aircraft/WDHelicopter.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"

AWDHelicopter::AWDHelicopter()
{
	MainRotor = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("MainRotor"));
	MainRotor->SetupAttachment(Hull);
	MainRotor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MainRotor->SetCanEverAffectNavigation(false);
}

void AWDHelicopter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	MainRotor->AddLocalRotation(FRotator(0.f, RotorRPM * 6.f * GetEngineSpool() * DeltaSeconds, 0.f));
}

void AWDHelicopter::ApplyFlightForces(const FWDFlightInput& Input, float DeltaSeconds)
{
	const float Gravity = -GetWorld()->GetGravityZ();
	const FVector Velocity = Hull->GetPhysicsLinearVelocity();
	const FVector Up = Hull->GetUpVector();

	// Collective sets a target climb rate; neutral holds the current height
	const float TargetClimbRate = Input.Throttle * (Input.Throttle >= 0.f ? MaxClimbRate : MaxDescentRate);
	const float VerticalAccel = Gravity + (TargetClimbRate - static_cast<float>(Velocity.Z)) * ClimbResponse;

	// Tilting the rotor turns lift into forward thrust; scale lift up so the vertical part still holds height
	const float TiltCos = FMath::Max(static_cast<float>(Up.Z), MinLiftCompensationCos);
	const float LiftAccel = FMath::Clamp(VerticalAccel / TiltCos, 0.f, MaxLiftAccel) * GetEngineSpool();

	const FVector HorizontalVelocity(Velocity.X, Velocity.Y, 0.f);
	const FVector Accel = Up * LiftAccel - HorizontalVelocity * HorizontalVelocity.Size() * HorizontalDrag;
	Hull->AddForce(Accel, NAME_None, true);

	// A centred stick levels the body, so letting go of the mouse brings the helicopter to a hover
	const FRotator Rotation = Hull->GetComponentRotation();
	constexpr float StickDeadZone = 0.05f;
	const float PitchRate = FMath::Abs(Input.Pitch) > StickDeadZone ? Input.Pitch * MaxPitchRate : static_cast<float>(-Rotation.Pitch) * AutoLevelRate;
	const float RollRate = FMath::Abs(Input.Roll) > StickDeadZone ? Input.Roll * MaxRollRate : static_cast<float>(-Rotation.Roll) * AutoLevelRate;
	ApplyRateControl(PitchRate, RollRate, Input.Yaw * MaxYawRate);
}
