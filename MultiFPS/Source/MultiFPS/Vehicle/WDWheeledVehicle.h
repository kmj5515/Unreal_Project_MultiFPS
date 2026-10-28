// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Vehicle/WDVehiclePawn.h"
#include "WDWheeledVehicle.generated.h"

class UChaosWheeledVehicleMovementComponent;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;

/** A static mesh that follows one of the vehicle mesh's sockets, e.g. a tire on a wheel bone. */
USTRUCT(BlueprintType)
struct FWDWheelVisual
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Wheel")
	TObjectPtr<UStaticMesh> Mesh;

	/** Socket or bone on the vehicle mesh. */
	UPROPERTY(EditAnywhere, Category = "Wheel")
	FName Socket;

	/** Relative to the socket, e.g. yaw 180 to face a tire outward on the right side. */
	UPROPERTY(EditAnywhere, Category = "Wheel")
	FRotator Rotation = FRotator::ZeroRotator;
};

/**
 * Base ground vehicle on Chaos Vehicles. The driver possesses it; Chaos sends the driver's inputs to the
 * server and the vehicle body is replicated with physics replication.
 *
 * The Blueprint subclass (Content/Blueprints/Vehicles) sets the mesh, wheels, engine and seat layout.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDWheeledVehicle : public AWDVehiclePawn
{
	GENERATED_BODY()

public:
	AWDWheeledVehicle(const FObjectInitializer& ObjectInitializer);

	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void PostInitializeComponents() override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void NotifyControllerChanged() override;

	USkeletalMeshComponent* GetMesh() const { return Mesh; }
	UChaosWheeledVehicleMovementComponent* GetChaosMovement() const { return VehicleMovement; }

protected:
	virtual TSoftObjectPtr<UWDVehicleInputConfig> GetDefaultInputConfig() const override;
	virtual void BindInputActions(UEnhancedInputComponent& EnhancedInput, const UWDVehicleInputConfig& Config) override;

	/** Server: holds a driverless vehicle on the handbrake, and hands input back to Chaos when a driver gets in. */
	void UpdateParkingBrake();

	void Input_Throttle(const FInputActionValue& Value);
	void Input_Brake(const FInputActionValue& Value);
	void Input_Steering(const FInputActionValue& Value);
	void Input_StartHandbrake();
	void Input_StopHandbrake();

	/** Physics body; named like AWheeledVehiclePawn's so vehicle assets and placed actors carry over. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TObjectPtr<UChaosWheeledVehicleMovementComponent> VehicleMovement;

	/**
	 * Meshes put on the vehicle mesh's sockets at runtime, and in the editor for a preview. Blueprint components
	 * cannot pick a socket from script, so wheels are listed here.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle")
	TArray<FWDWheelVisual> WheelVisuals;

	/** Angular damping while airborne, so jumps land wheels-down. */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle", meta = (ClampMin = "0"))
	float AirborneAngularDamping = 3.f;

	/** How often the grounded state is sampled to switch the airborne damping. */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle", meta = (ClampMin = "0.01", Units = "s"))
	float GroundCheckInterval = 0.1f;

private:
	/** Adds a transient component for each of WheelVisuals. */
	void CreateWheelVisuals();

	/** Switches the airborne damping when the vehicle leaves or touches the ground. */
	void UpdateGroundedDamping();

	FTimerHandle GroundCheckTimer;
	bool bGrounded = true;
};
