// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vehicle/WDVehiclePawn.h"
#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputHelpers.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "Settings/WDGameUserSettings.h"
#include "TimerManager.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "Vehicle/WDVehicleHealthComponent.h"
#include "Vehicle/WDVehicleRunOverComponent.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "MultiFPS.h"

namespace WDVehicleLook
{
	// Below this the recentred offset snaps to zero and free look stops ticking
	constexpr float SnapTolerance = 0.1f;
}

AWDVehiclePawn::AWDVehiclePawn(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	// Enabled only while NeedsTick() says so
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;

	SetNetUpdateFrequency(60.f);

	// The body is physics driven; the controller's rotation only steers the camera
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;
	// Placed vehicles wait for a driver instead of getting an AI controller
	AutoPossessAI = EAutoPossessAI::Disabled;

	Seats = CreateDefaultSubobject<UWDVehicleSeatComponent>(TEXT("Seats"));

	// The ability system collects attribute sets created on its owner
	Health = CreateDefaultSubobject<UWDVehicleHealthComponent>(TEXT("Health"));
	HealthSet = CreateDefaultSubobject<UWDAttributeSet>(TEXT("HealthSet"));

	RunOver = CreateDefaultSubobject<UWDVehicleRunOverComponent>(TEXT("RunOver"));

	ThirdPersonArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("ThirdPersonArm"));
	ThirdPersonArm->bDoCollisionTest = false;
	ThirdPersonArm->bEnableCameraRotationLag = true;

	ThirdPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ThirdPersonCamera"));
	ThirdPersonCamera->SetupAttachment(ThirdPersonArm);

	FirstPersonCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->bAutoActivate = false;
}

void AWDVehiclePawn::SetBody(UPrimitiveComponent* Body)
{
	check(Body);
	RootComponent = Body;
	RunOver->SetupAttachment(Body);
	ThirdPersonArm->SetupAttachment(Body);
	FirstPersonCamera->SetupAttachment(Body);
}

void AWDVehiclePawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDVehiclePawn, OwningTeam);
}

void AWDVehiclePawn::BeginPlay()
{
	Super::BeginPlay();

	if (HasAuthority())
	{
		Seats->OnSeatsChanged.AddDynamic(this, &ThisClass::HandleSeatsChanged);
		HoldUntilGroundLoaded();
	}

	ensureMsgf(ThirdPersonArm->GetAttachParent(), TEXT("%s did not call SetBody() in its constructor"), *GetClass()->GetName());

	FirstPersonCamera->SetRelativeLocation(Seats->GetSeatEyeLocation(Seats->GetDriverSeatIndex()));
	RefreshTickEnabled();
}

void AWDVehiclePawn::HoldUntilGroundLoaded()
{
	UPrimitiveComponent* Body = Cast<UPrimitiveComponent>(GetRootComponent());
	if (!Body || (!bHeldForStreaming && !Body->IsSimulatingPhysics()))
	{
		return;
	}

	if (IsGroundBelowLoaded())
	{
		if (bHeldForStreaming)
		{
			bHeldForStreaming = false;
			Body->SetSimulatePhysics(true);
			UE_LOGF(LogMultiFPS, Verbose, "%ls: ground streamed in, physics resumed", *GetName());
		}
		return;
	}

	if (!bHeldForStreaming)
	{
		bHeldForStreaming = true;
		Body->SetSimulatePhysics(false);
		UE_LOGF(LogMultiFPS, Verbose, "%ls: no ground below yet, holding until it streams in", *GetName());
	}
	GetWorldTimerManager().SetTimer(GroundStreamingTimer, this, &ThisClass::HoldUntilGroundLoaded, GroundStreamingCheckInterval, false);
}

bool AWDVehiclePawn::IsGroundBelowLoaded() const
{
	FVector Origin;
	FVector Extent;
	GetActorBounds(true, Origin, Extent);
	const FVector Start(Origin.X, Origin.Y, Origin.Z + Extent.Z);
	const FVector End(Origin.X, Origin.Y, Origin.Z - Extent.Z - GroundProbeDistance);

	// Movable floors count too, such as a test map's plane
	FCollisionObjectQueryParams GroundTypes(ECC_WorldStatic);
	GroundTypes.AddObjectTypesToQuery(ECC_WorldDynamic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDVehicleGroundProbe), true, this);
	return GetWorld()->LineTraceTestByObjectType(Start, End, GroundTypes, Params);
}

void AWDVehiclePawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!LookOffset.IsZero())
	{
		UpdateFreeLook(DeltaSeconds);
	}
}

void AWDVehiclePawn::NotifyControllerChanged()
{
	// Super overwrites PreviousController, so keep it for moving the mapping context
	const AController* OldController = PreviousController;
	Super::NotifyControllerChanged();

	LookOffset = FRotator::ZeroRotator;
	ApplyLookOffset();
	RefreshTickEnabled();

	// A vehicle that was locally controlled loaded its config then, so its context can still come off the old controller
	const UWDVehicleInputConfig* Config = IsLocallyControlled() ? LoadInputConfig() : LoadedInputConfig.Get();
	WDInput::MoveMappingContext(Config ? Config->MappingContext.Get() : nullptr, 0, OldController, Controller);
}

void AWDVehiclePawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput)
	{
		UE_LOGF(LogMultiFPS, Error, "%ls needs an EnhancedInputComponent", *GetName());
		return;
	}

	const UWDVehicleInputConfig* Config = LoadInputConfig();
	if (!Config)
	{
		return;
	}

	EnhancedInput->BindAction(Config->ToggleCameraAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleCamera);
	if (bFreeLook)
	{
		EnhancedInput->BindAction(Config->LookAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Look);
	}

	BindInputActions(*EnhancedInput, *Config);
}

FGenericTeamId AWDVehiclePawn::GetGenericTeamId() const
{
	const FGenericTeamId OccupantTeam = Seats->GetOccupantTeam();
	return OccupantTeam != FGenericTeamId::NoTeam ? OccupantTeam : OwningTeam;
}

void AWDVehiclePawn::SetOwningTeam(FGenericTeamId NewTeam)
{
	OwningTeam = NewTeam;
	ForceNetUpdate();
}

void AWDVehiclePawn::SetAbandonLifeSpan(float Seconds)
{
	AbandonLifeSpan = Seconds;
	GetWorldTimerManager().ClearTimer(AbandonTimer);
	RefreshAbandonTimer();
}

void AWDVehiclePawn::HandleSeatsChanged(UWDVehicleSeatComponent* SeatComponent)
{
	RefreshAbandonTimer();
}

void AWDVehiclePawn::RefreshAbandonTimer()
{
	FTimerManager& TimerManager = GetWorldTimerManager();

	// A wreck has its own life span
	bool bEmpty = AbandonLifeSpan > 0.f && !Health->IsWrecked();
	for (int32 SeatIndex = 0; bEmpty && SeatIndex < Seats->GetNumSeats(); ++SeatIndex)
	{
		bEmpty = !Seats->GetOccupant(SeatIndex);
	}

	if (!bEmpty)
	{
		TimerManager.ClearTimer(AbandonTimer);
	}
	else if (!TimerManager.IsTimerActive(AbandonTimer))
	{
		TimerManager.SetTimer(AbandonTimer, this, &ThisClass::OnAbandoned, AbandonLifeSpan, false);
	}
}

void AWDVehiclePawn::OnAbandoned()
{
	UE_LOGF(LogMultiFPS, Log, "%ls was abandoned; removing it", *GetName());
	Destroy();
}

void AWDVehiclePawn::RefreshTickEnabled()
{
	SetActorTickEnabled(NeedsTick());
}

UWDVehicleInputConfig* AWDVehiclePawn::LoadInputConfig()
{
	if (!LoadedInputConfig)
	{
		LoadedInputConfig = WDInput::LoadConfig(InputConfig, GetDefaultInputConfig(), *this);
	}
	return LoadedInputConfig;
}

void AWDVehiclePawn::UpdateFreeLook(float DeltaSeconds)
{
	TimeSinceLookInput += DeltaSeconds;
	if (TimeSinceLookInput <= LookRecenterDelay)
	{
		return;
	}

	LookOffset = FMath::RInterpTo(LookOffset, FRotator::ZeroRotator, DeltaSeconds, LookRecenterSpeed);
	if (LookOffset.IsNearlyZero(WDVehicleLook::SnapTolerance))
	{
		LookOffset = FRotator::ZeroRotator;
		RefreshTickEnabled();
	}
	ApplyLookOffset();
}

void AWDVehiclePawn::ApplyLookOffset()
{
	ThirdPersonArm->SetRelativeRotation(LookOffset);
	FirstPersonCamera->SetRelativeRotation(LookOffset);
}

void AWDVehiclePawn::Input_Look(const FInputActionValue& Value)
{
	FVector2D Axis = Value.Get<FVector2D>();
	if (const UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Axis = Settings->ScaleLookInput(Axis, false);
	}
	LookOffset.Yaw = FRotator::NormalizeAxis(LookOffset.Yaw + Axis.X);
	LookOffset.Pitch = FMath::Clamp(LookOffset.Pitch + Axis.Y, LookPitchRange.X, LookPitchRange.Y);
	TimeSinceLookInput = 0.f;
	ApplyLookOffset();
	RefreshTickEnabled();
}

void AWDVehiclePawn::Input_ToggleCamera()
{
	bFirstPersonView = !bFirstPersonView;
	FirstPersonCamera->SetActive(bFirstPersonView);
	ThirdPersonCamera->SetActive(!bFirstPersonView);
}
