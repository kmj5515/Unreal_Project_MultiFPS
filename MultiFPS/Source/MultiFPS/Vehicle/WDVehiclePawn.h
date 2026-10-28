// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GenericTeamAgentInterface.h"
#include "Vehicle/WDVehicleInterface.h"
#include "WDVehiclePawn.generated.h"

class UCameraComponent;
class UEnhancedInputComponent;
class UPrimitiveComponent;
class USpringArmComponent;
class UWDAttributeSet;
class UWDVehicleHealthComponent;
class UWDVehicleInputConfig;
class UWDVehicleRunOverComponent;
class UWDVehicleSeatComponent;
struct FInputActionValue;

/**
 * Base for every vehicle players ride: seats, health, team, the third/first-person camera pair, optional free look
 * and the driver's mapping context. The driver possesses the vehicle.
 *
 * Subclasses create the physics body and pass it to SetBody() in their constructor; the cameras attach to it.
 */
UCLASS(Abstract)
class MULTIFPS_API AWDVehiclePawn : public APawn, public IGenericTeamAgentInterface, public IWDVehicleInterface
{
	GENERATED_BODY()

public:
	AWDVehiclePawn(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void NotifyControllerChanged() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// IWDVehicleInterface
	virtual UWDVehicleSeatComponent* GetVehicleSeats() const override { return Seats; }
	virtual UWDVehicleHealthComponent* GetVehicleHealth() const override { return Health; }
	virtual TSubclassOf<UWDVehicleHUDWidget> GetHUDWidgetClass() const override { return HUDWidgetClass; }
	virtual FText GetVehicleDisplayName() const override { return DisplayName; }

	// IGenericTeamAgentInterface
	/** The team of those aboard, or the owning team while empty. */
	virtual FGenericTeamId GetGenericTeamId() const override;

	FGenericTeamId GetOwningTeam() const { return OwningTeam; }
	/** Server. */
	void SetOwningTeam(FGenericTeamId NewTeam);

	/** Server: removes the vehicle once it has stood empty for Seconds, counting from now if nobody is aboard; 0 keeps it. */
	void SetAbandonLifeSpan(float Seconds);

protected:
	/** Constructor only: makes Body the root and attaches the cameras to it. */
	void SetBody(UPrimitiveComponent* Body);

	/** Whether the actor has per-frame work. Ticking is off otherwise; call RefreshTickEnabled() when this changes. */
	virtual bool NeedsTick() const { return !LookOffset.IsZero(); }
	void RefreshTickEnabled();

	/** The project's input config for this kind of vehicle, used when InputConfig is unset. */
	virtual TSoftObjectPtr<UWDVehicleInputConfig> GetDefaultInputConfig() const { return nullptr; }

	/** Binds the subclass's actions from Config. The camera actions are bound by the base. */
	virtual void BindInputActions(UEnhancedInputComponent& EnhancedInput, const UWDVehicleInputConfig& Config) {}

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TObjectPtr<UWDVehicleSeatComponent> Seats;

	/** Ability system and health; wrecks the vehicle at 0. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TObjectPtr<UWDVehicleHealthComponent> Health;

	UPROPERTY()
	TObjectPtr<UWDAttributeSet> HealthSet;

	/** Knocks aside characters the vehicle drives into. Fits itself around the body. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Vehicle")
	TObjectPtr<UWDVehicleRunOverComponent> RunOver;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> ThirdPersonArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> ThirdPersonCamera;

	/** Placed at the driver's eyes in BeginPlay. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> FirstPersonCamera;

	/** The mouse turns the camera around the vehicle. Off when the mouse steers the vehicle itself. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera")
	bool bFreeLook = false;

	/** Free look returns to the front after this long without mouse input. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera", meta = (ClampMin = "0", Units = "s", EditCondition = "bFreeLook"))
	float LookRecenterDelay = 1.5f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera", meta = (ClampMin = "0", EditCondition = "bFreeLook"))
	float LookRecenterSpeed = 2.f;

	UPROPERTY(EditDefaultsOnly, Category = "Camera", meta = (Units = "deg", EditCondition = "bFreeLook"))
	FVector2D LookPitchRange = FVector2D(-60.f, 30.f);

	/** Shown to the local player while aboard; created and removed by AWDHUD. */
	UPROPERTY(EditDefaultsOnly, Category = "UI")
	TSubclassOf<UWDVehicleHUDWidget> HUDWidgetClass;

	UPROPERTY(EditDefaultsOnly, Category = "UI")
	FText DisplayName;

	/**
	 * The team the vehicle belongs to; it counts as theirs while empty, so their own fire spares it and wrecking it
	 * pays enemies. NoTeam leaves it to whoever is aboard.
	 */
	UPROPERTY(EditInstanceOnly, Replicated, Category = "Vehicle")
	FGenericTeamId OwningTeam = FGenericTeamId::NoTeam;

	/**
	 * A vehicle with no ground this far below it holds still until the ground streams in. Vehicles stay loaded while
	 * the World Partition cells under them may not be, and would otherwise fall through the missing terrain.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Vehicle", meta = (ClampMin = "0", Units = "cm"))
	float GroundProbeDistance = 3000.f;

	UPROPERTY(EditDefaultsOnly, Category = "Vehicle", meta = (ClampMin = "0.05", Units = "s"))
	float GroundStreamingCheckInterval = 0.5f;

	/** Overrides the project's config from GetDefaultInputConfig() when set. Must be the subclass's config type. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TSoftObjectPtr<UWDVehicleInputConfig> InputConfig;

private:
	/** Loads the input config on first use; null when none is set up. */
	UWDVehicleInputConfig* LoadInputConfig();

	/** Recentres free look after a pause in mouse input, then stops ticking for it. */
	void UpdateFreeLook(float DeltaSeconds);
	void ApplyLookOffset();

	void Input_Look(const FInputActionValue& Value);
	void Input_ToggleCamera();

	/** Server: freezes the body while the ground below has not streamed in, checking again until it has. */
	void HoldUntilGroundLoaded();
	bool IsGroundBelowLoaded() const;

	FTimerHandle GroundStreamingTimer;
	bool bHeldForStreaming = false;

	/** Server: starts the abandon timer when the last occupant leaves and stops it when someone gets in. */
	UFUNCTION()
	void HandleSeatsChanged(UWDVehicleSeatComponent* SeatComponent);
	void RefreshAbandonTimer();
	void OnAbandoned();

	float AbandonLifeSpan = 0.f;
	FTimerHandle AbandonTimer;

	/** Free-look offset from straight ahead, applied to whichever camera is active. */
	FRotator LookOffset = FRotator::ZeroRotator;
	float TimeSinceLookInput = 0.f;
	bool bFirstPersonView = false;

	/** InputConfig once loaded by a locally controlled vehicle. */
	UPROPERTY(Transient)
	TObjectPtr<UWDVehicleInputConfig> LoadedInputConfig;
};
