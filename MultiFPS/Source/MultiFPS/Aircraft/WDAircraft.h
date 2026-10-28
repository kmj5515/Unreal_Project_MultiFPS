// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vehicle/WDVehiclePawn.h"
#include "WDAircraft.generated.h"

class UBoxComponent;

/** Pilot controls, sent from the piloting client to the server. Stick values are -1..1. */
USTRUCT()
struct FWDFlightInput
{
	GENERATED_BODY()

	/** Helicopter: collective, -1 descend .. 1 climb. Fixed-wing: engine power, 0..1. */
	UPROPERTY()
	float Throttle = 0.f;

	/** Positive raises the nose. */
	UPROPERTY()
	float Pitch = 0.f;

	/** Positive lowers the right wing. */
	UPROPERTY()
	float Roll = 0.f;

	/** Positive turns the nose right. */
	UPROPERTY()
	float Yaw = 0.f;

	bool Equals(const FWDFlightInput& Other, float Tolerance = 0.01f) const;
};

/**
 * Base physics-driven aircraft. The pilot possesses it; the root Hull simulates physics and is replicated with
 * physics replication. Flight forces run on the server with the pilot's last input, and on the piloting client
 * with its own input so the controls respond without waiting for the server.
 *
 * Controls: W/S throttle, A/D yaw, mouse pitch and roll, V camera.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDAircraft : public AWDVehiclePawn
{
	GENERATED_BODY()

public:
	AWDAircraft();

	virtual void Tick(float DeltaSeconds) override;
	virtual void NotifyControllerChanged() override;

	/** 0 with the engine off, 1 at full power. Spools up while a pilot is aboard. Computed on every machine. */
	UFUNCTION(BlueprintPure, Category = "Aircraft")
	float GetEngineSpool() const { return EngineSpool; }

	/** The pilot's throttle: -1..1 collective on a helicopter, 0..1 power on a fixed-wing. Only known on the server and the piloting client. */
	float GetThrottleInput() const { return FlightInput.Throttle; }

	/** Airspeed below which the aircraft loses control authority; 0 when it cannot stall. */
	virtual float GetStallSpeed() const { return 0.f; }

protected:
	/** Flight forces and engine spool run every frame on every machine. */
	virtual bool NeedsTick() const override { return true; }

	virtual TSoftObjectPtr<UWDVehicleInputConfig> GetDefaultInputConfig() const override;
	virtual void BindInputActions(UEnhancedInputComponent& EnhancedInput, const UWDVehicleInputConfig& Config) override;

	/** Applies this frame's flight forces to Hull. Runs on the server and on the piloting client. */
	virtual void ApplyFlightForces(const FWDFlightInput& Input, float DeltaSeconds) {}

	/** Turns the held throttle axis (-1..1) into FWDFlightInput::Throttle. */
	virtual float UpdateThrottle(float HeldAxis, float DeltaSeconds) { return HeldAxis; }

	/** Drives Hull's angular velocity toward the given body rates (deg/s), scaled by engine spool. */
	void ApplyRateControl(float PitchRate, float RollRate, float YawRate);

	UFUNCTION(Server, Unreliable)
	void ServerSetFlightInput(const FWDFlightInput& NewInput);

	void Input_Throttle(const FInputActionValue& Value);
	void Input_Yaw(const FInputActionValue& Value);
	void Input_Stick(const FInputActionValue& Value);

	/** Physics body. Box collision until aircraft meshes exist. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Aircraft")
	TObjectPtr<UBoxComponent> Hull;

	UPROPERTY(EditDefaultsOnly, Category = "Aircraft", meta = (ClampMin = "0.01", Units = "s"))
	float SpoolUpTime = 4.f;

	/** How quickly the body reaches the commanded rotation rate. */
	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Handling", meta = (ClampMin = "0"))
	float RotationResponse = 4.f;

	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Handling", meta = (ClampMin = "0", Units = "deg/s"))
	float MaxPitchRate = 60.f;

	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Handling", meta = (ClampMin = "0", Units = "deg/s"))
	float MaxRollRate = 90.f;

	UPROPERTY(EditDefaultsOnly, Category = "Aircraft|Handling", meta = (ClampMin = "0", Units = "deg/s"))
	float MaxYawRate = 45.f;

	/** Mouse movement deflects a virtual stick by this much per input unit. */
	UPROPERTY(EditDefaultsOnly, Category = "Input", meta = (ClampMin = "0"))
	float MouseStickSensitivity = 0.05f;

	/** Rate at which the virtual stick recentres when the mouse is still, in full deflections per second. */
	UPROPERTY(EditDefaultsOnly, Category = "Input", meta = (ClampMin = "0"))
	float StickReturnRate = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	bool bInvertPitch = false;

private:
	/** Piloting client: builds FlightInput from held keys and mouse motion, and sends it to the server. */
	void UpdateLocalInput(float DeltaSeconds);

	/** Server: last input received from the pilot. Piloting client: its own current input. */
	FWDFlightInput FlightInput;
	FWDFlightInput LastSentInput;
	float TimeSinceInputSent = 0.f;

	float ThrottleAxis = 0.f;
	float YawAxis = 0.f;
	FVector2D PendingMouse = FVector2D::ZeroVector;
	FVector2D VirtualStick = FVector2D::ZeroVector;

	float EngineSpool = 0.f;
};
