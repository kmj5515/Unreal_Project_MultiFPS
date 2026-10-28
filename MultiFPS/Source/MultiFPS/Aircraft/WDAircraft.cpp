// Copyright Epic Games, Inc. All Rights Reserved.

#include "Aircraft/WDAircraft.h"
#include "Components/BoxComponent.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputSettings.h"
#include "Settings/WDGameUserSettings.h"
#include "UI/WDVehicleHUDWidget.h"
#include "InputAction.h"
#include "Vehicle/WDVehicleHealthComponent.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "MultiFPS.h"

namespace WDFlight
{
	// Send changes at most this often, and resend unchanged input this often since the RPC is unreliable
	constexpr float MinSendInterval = 1.f / 30.f;
	constexpr float MaxSendInterval = 0.25f;
}

bool FWDFlightInput::Equals(const FWDFlightInput& Other, float Tolerance) const
{
	return FMath::IsNearlyEqual(Throttle, Other.Throttle, Tolerance)
		&& FMath::IsNearlyEqual(Pitch, Other.Pitch, Tolerance)
		&& FMath::IsNearlyEqual(Roll, Other.Roll, Tolerance)
		&& FMath::IsNearlyEqual(Yaw, Other.Yaw, Tolerance);
}

AWDAircraft::AWDAircraft()
{
	HUDWidgetClass = UWDAircraftHUDWidget::StaticClass();
	DisplayName = NSLOCTEXT("WDVehicle", "Aircraft", "Aircraft");

	Hull = CreateDefaultSubobject<UBoxComponent>(TEXT("Hull"));
	Hull->SetCollisionProfileName(UCollisionProfile::Vehicle_ProfileName);
	Hull->SetSimulatePhysics(true);
	Hull->SetUseCCD(true);
	Hull->SetAngularDamping(0.5f);
	Hull->SetCanEverAffectNavigation(false);
	SetBody(Hull);

	Health->MaxHealth = 800.f;
	// Crashing at landing speeds is fine; flying into the ground is not
	Health->ImpactDamageMinSpeed = 1500.f;
	Health->ImpactDamagePerSpeed = 0.5f;

	ThirdPersonArm->TargetArmLength = 1400.f;
	ThirdPersonArm->SocketOffset.Z = 250.f;
	ThirdPersonArm->CameraRotationLagSpeed = 5.f;
}

void AWDAircraft::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Seat occupancy replicates, so every machine spools the engine the same way
	const bool bHasPilot = Seats->GetDriver() != nullptr;
	EngineSpool = FMath::FInterpConstantTo(EngineSpool, bHasPilot ? 1.f : 0.f, DeltaSeconds, 1.f / SpoolUpTime);

	if (IsLocallyControlled())
	{
		UpdateLocalInput(DeltaSeconds);
	}
	else if (HasAuthority() && !Controller)
	{
		FlightInput = FWDFlightInput();
	}

	// Not while held still for the ground to stream in
	if ((HasAuthority() || IsLocallyControlled()) && Hull->IsSimulatingPhysics())
	{
		ApplyFlightForces(FlightInput, DeltaSeconds);
	}
}

void AWDAircraft::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	FlightInput = FWDFlightInput();
	LastSentInput = FWDFlightInput();
	ThrottleAxis = 0.f;
	YawAxis = 0.f;
	PendingMouse = FVector2D::ZeroVector;
	VirtualStick = FVector2D::ZeroVector;
}

void AWDAircraft::BindInputActions(UEnhancedInputComponent& EnhancedInput, const UWDVehicleInputConfig& Config)
{
	const UWDAircraftInputConfig* Input = Cast<UWDAircraftInputConfig>(&Config);
	if (!Input)
	{
		UE_LOGF(LogMultiFPS, Error, "%ls needs an aircraft input config, not %ls", *GetName(), *Config.GetName());
		return;
	}

	// Completed sends the released value (0) so the axis does not stick
	EnhancedInput.BindAction(Input->ThrottleAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Throttle);
	EnhancedInput.BindAction(Input->ThrottleAction, ETriggerEvent::Completed, this, &ThisClass::Input_Throttle);
	EnhancedInput.BindAction(Input->YawAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Yaw);
	EnhancedInput.BindAction(Input->YawAction, ETriggerEvent::Completed, this, &ThisClass::Input_Yaw);
	EnhancedInput.BindAction(Input->StickAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Stick);
}

void AWDAircraft::ApplyRateControl(float PitchRate, float RollRate, float YawRate)
{
	const FTransform& Transform = Hull->GetComponentTransform();
	const FVector LocalAngularVelocity = Transform.InverseTransformVectorNoScale(Hull->GetPhysicsAngularVelocityInRadians());

	// In Unreal's axes a nose-up pitch turns about -Y, a right roll about -X and a right yaw about +Z
	const FVector TargetLocalAngularVelocity(
		FMath::DegreesToRadians(-RollRate),
		FMath::DegreesToRadians(-PitchRate),
		FMath::DegreesToRadians(YawRate));

	const FVector LocalAngularAccel = (TargetLocalAngularVelocity - LocalAngularVelocity) * (RotationResponse * EngineSpool);
	Hull->AddTorqueInRadians(Transform.TransformVectorNoScale(LocalAngularAccel), NAME_None, true);
}

TSoftObjectPtr<UWDVehicleInputConfig> AWDAircraft::GetDefaultInputConfig() const
{
	return GetDefault<UWDInputSettings>()->AircraftInput;
}

void AWDAircraft::ServerSetFlightInput_Implementation(const FWDFlightInput& NewInput)
{
	FlightInput.Throttle = FMath::Clamp(NewInput.Throttle, -1.f, 1.f);
	FlightInput.Pitch = FMath::Clamp(NewInput.Pitch, -1.f, 1.f);
	FlightInput.Roll = FMath::Clamp(NewInput.Roll, -1.f, 1.f);
	FlightInput.Yaw = FMath::Clamp(NewInput.Yaw, -1.f, 1.f);
}

void AWDAircraft::UpdateLocalInput(float DeltaSeconds)
{
	// The mouse deflects a virtual stick that drifts back to centre when the mouse is still
	auto UpdateStickAxis = [this, DeltaSeconds](double& Stick, double MouseDelta)
	{
		Stick = FMath::IsNearlyZero(MouseDelta)
			? FMath::FInterpConstantTo(Stick, 0.0, static_cast<double>(DeltaSeconds), static_cast<double>(StickReturnRate))
			: FMath::Clamp(Stick + MouseDelta * MouseStickSensitivity, -1.0, 1.0);
	};
	UpdateStickAxis(VirtualStick.X, PendingMouse.X);
	UpdateStickAxis(VirtualStick.Y, bInvertPitch ? -PendingMouse.Y : PendingMouse.Y);
	PendingMouse = FVector2D::ZeroVector;

	FlightInput.Throttle = UpdateThrottle(ThrottleAxis, DeltaSeconds);
	FlightInput.Pitch = static_cast<float>(VirtualStick.Y);
	FlightInput.Roll = static_cast<float>(VirtualStick.X);
	FlightInput.Yaw = YawAxis;

	if (HasAuthority())
	{
		return;
	}

	TimeSinceInputSent += DeltaSeconds;
	const bool bChanged = !FlightInput.Equals(LastSentInput);
	if ((bChanged && TimeSinceInputSent >= WDFlight::MinSendInterval) || TimeSinceInputSent >= WDFlight::MaxSendInterval)
	{
		ServerSetFlightInput(FlightInput);
		LastSentInput = FlightInput;
		TimeSinceInputSent = 0.f;
	}
}

void AWDAircraft::Input_Throttle(const FInputActionValue& Value)
{
	ThrottleAxis = Value.Get<float>();
}

void AWDAircraft::Input_Yaw(const FInputActionValue& Value)
{
	YawAxis = Value.Get<float>();
}

void AWDAircraft::Input_Stick(const FInputActionValue& Value)
{
	const UWDGameUserSettings* Settings = UWDGameUserSettings::Get();
	PendingMouse += Settings ? Settings->ScaleLookInput(Value.Get<FVector2D>(), false) : Value.Get<FVector2D>();
}
