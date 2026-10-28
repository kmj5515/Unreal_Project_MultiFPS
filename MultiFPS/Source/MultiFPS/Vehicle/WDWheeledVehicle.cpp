// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vehicle/WDWheeledVehicle.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/CollisionProfile.h"
#include "GameFramework/SpringArmComponent.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputSettings.h"
#include "InputAction.h"
#include "TimerManager.h"
#include "UI/WDVehicleHUDWidget.h"
#include "MultiFPS.h"

AWDWheeledVehicle::AWDWheeledVehicle(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	HUDWidgetClass = UWDGroundVehicleHUDWidget::StaticClass();
	DisplayName = NSLOCTEXT("WDVehicle", "GroundVehicle", "Vehicle");
	bFreeLook = true;

	// Set up as AWheeledVehiclePawn does
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("VehicleMesh"));
	Mesh->SetCollisionProfileName(UCollisionProfile::Vehicle_ProfileName);
	Mesh->BodyInstance.bNotifyRigidBodyCollision = true;
	Mesh->BodyInstance.bUseCCD = true;
	Mesh->SetGenerateOverlapEvents(true);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetSimulatePhysics(true);
	SetBody(Mesh);

	VehicleMovement = CreateDefaultSubobject<UChaosWheeledVehicleMovementComponent>(TEXT("VehicleMovementComp"));
	VehicleMovement->SetIsReplicated(true);
	VehicleMovement->UpdatedComponent = Mesh;

	ThirdPersonArm->TargetArmLength = 650.f;
	ThirdPersonArm->SocketOffset.Z = 150.f;
	ThirdPersonArm->bInheritPitch = false;
	ThirdPersonArm->bInheritRoll = false;
	ThirdPersonArm->CameraRotationLagSpeed = 2.f;
	ThirdPersonArm->CameraLagMaxDistance = 50.f;
}

void AWDWheeledVehicle::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	// Editor preview; game worlds make their own in PostInitializeComponents
	if (!GetWorld()->IsGameWorld())
	{
		CreateWheelVisuals();
	}
}

void AWDWheeledVehicle::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// Placed and spawned vehicles alike, on every machine
	if (GetWorld()->IsGameWorld())
	{
		CreateWheelVisuals();
	}
}

void AWDWheeledVehicle::CreateWheelVisuals()
{
	// Made like construction script components, so an editor rebuild clears them
	for (const FWDWheelVisual& Visual : WheelVisuals)
	{
		if (!Visual.Mesh)
		{
			continue;
		}
		UStaticMeshComponent* Wheel = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		Wheel->CreationMethod = EComponentCreationMethod::UserConstructionScript;
		Wheel->SetStaticMesh(Visual.Mesh);
		Wheel->SetCollisionProfileName(UCollisionProfile::NoCollision_ProfileName);
		Wheel->SetCanEverAffectNavigation(false);
		Wheel->SetupAttachment(Mesh, Visual.Socket);
		Wheel->SetRelativeRotation(Visual.Rotation);
		Wheel->RegisterComponent();
	}
}

void AWDWheeledVehicle::BeginPlay()
{
	Super::BeginPlay();

	UpdateParkingBrake();

	bGrounded = VehicleMovement->IsMovingOnGround();
	Mesh->SetAngularDamping(bGrounded ? 0.f : AirborneAngularDamping);
	GetWorldTimerManager().SetTimer(GroundCheckTimer, this, &ThisClass::UpdateGroundedDamping, GroundCheckInterval, true);
}

void AWDWheeledVehicle::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(GroundCheckTimer);

	Super::EndPlay(EndPlayReason);
}

void AWDWheeledVehicle::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	VehicleMovement->SetThrottleInput(0.f);
	VehicleMovement->SetBrakeInput(0.f);
	VehicleMovement->SetSteeringInput(0.f);
	VehicleMovement->SetHandbrakeInput(false);
	UpdateParkingBrake();
}

void AWDWheeledVehicle::UpdateGroundedDamping()
{
	// Chaos has no grounded event; the state only matters to the damping, so a coarse sample is enough
	const bool bNowGrounded = VehicleMovement->IsMovingOnGround();
	if (bNowGrounded != bGrounded)
	{
		bGrounded = bNowGrounded;
		Mesh->SetAngularDamping(bGrounded ? 0.f : AirborneAngularDamping);
	}
}

void AWDWheeledVehicle::UpdateParkingBrake()
{
	// Server only: a client processing input without a controller would send it to a server that no longer accepts it
	if (!HasAuthority())
	{
		return;
	}

	// Without a driver Chaos keeps applying the last replicated input, so process zero input on the handbrake locally instead
	const bool bHasDriver = Controller != nullptr;
	VehicleMovement->SetRequiresControllerForInputs(bHasDriver);
	if (!bHasDriver)
	{
		VehicleMovement->SetThrottleInput(0.f);
		VehicleMovement->SetBrakeInput(0.f);
		VehicleMovement->SetSteeringInput(0.f);
		VehicleMovement->SetHandbrakeInput(true);
	}
}

TSoftObjectPtr<UWDVehicleInputConfig> AWDWheeledVehicle::GetDefaultInputConfig() const
{
	return GetDefault<UWDInputSettings>()->GroundVehicleInput;
}

void AWDWheeledVehicle::BindInputActions(UEnhancedInputComponent& EnhancedInput, const UWDVehicleInputConfig& Config)
{
	const UWDGroundVehicleInputConfig* Input = Cast<UWDGroundVehicleInputConfig>(&Config);
	if (!Input)
	{
		UE_LOGF(LogMultiFPS, Error, "%ls needs a ground vehicle input config, not %ls", *GetName(), *Config.GetName());
		return;
	}

	// Completed sends the released value (0) so the input does not stick
	EnhancedInput.BindAction(Input->ThrottleAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Throttle);
	EnhancedInput.BindAction(Input->ThrottleAction, ETriggerEvent::Completed, this, &ThisClass::Input_Throttle);
	EnhancedInput.BindAction(Input->BrakeAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Brake);
	EnhancedInput.BindAction(Input->BrakeAction, ETriggerEvent::Completed, this, &ThisClass::Input_Brake);
	EnhancedInput.BindAction(Input->SteeringAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Steering);
	EnhancedInput.BindAction(Input->SteeringAction, ETriggerEvent::Completed, this, &ThisClass::Input_Steering);
	EnhancedInput.BindAction(Input->HandbrakeAction, ETriggerEvent::Started, this, &ThisClass::Input_StartHandbrake);
	EnhancedInput.BindAction(Input->HandbrakeAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopHandbrake);
}

void AWDWheeledVehicle::Input_Throttle(const FInputActionValue& Value)
{
	VehicleMovement->SetThrottleInput(Value.Get<float>());
}

void AWDWheeledVehicle::Input_Brake(const FInputActionValue& Value)
{
	VehicleMovement->SetBrakeInput(Value.Get<float>());
}

void AWDWheeledVehicle::Input_Steering(const FInputActionValue& Value)
{
	VehicleMovement->SetSteeringInput(Value.Get<float>());
}

void AWDWheeledVehicle::Input_StartHandbrake()
{
	VehicleMovement->SetHandbrakeInput(true);
}

void AWDWheeledVehicle::Input_StopHandbrake()
{
	VehicleMovement->SetHandbrakeInput(false);
}
