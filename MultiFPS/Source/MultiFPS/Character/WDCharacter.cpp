// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDCharacter.h"
#include "AISystem.h"
#include "AbilitySystem/WDAttributeSet.h"
#include "AbilitySystem/WDBlindedEffect.h"
#include "AbilitySystem/WDDamageEffect.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystem/WDStaminaEffects.h"
#include "AbilitySystemComponent.h"
#include "Camera/CameraComponent.h"
#include "Character/WDCharacterAnimInstance.h"
#include "Character/WDCharacterMovementComponent.h"
#include "Character/WDDownedRegistry.h"
#include "Character/WDFirstPersonAnimComponent.h"
#include "Character/WDFirstPersonArmsAnimInstance.h"
#include "Character/WDFirstPersonCameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Game/WDGameMode.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/SpringArmComponent.h"
#include "Input/WDInputConfig.h"
#include "Input/WDInputHelpers.h"
#include "Input/WDInputSettings.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Net/UnrealNetwork.h"
#include "Perception/AISense_Damage.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "Settings/WDGameUserSettings.h"
#include "Vehicle/WDVehicleSeatComponent.h"
#include "MultiFPS.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDLagCompensation.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDSmokeSubsystem.h"
#include "Weapon/WDWeaponAbilities.h"

namespace WDCharacter
{
	// Radius of the sweep that keeps a leaning eye out of walls
	constexpr float LeanProbeRadius = 12.f;

	// Clients show downed timers in the server's clock
	double GetServerTime(const UWorld* World)
	{
		const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
		return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.0);
	}
}

AWDCharacter::AWDCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UWDCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	// Movement and traces only: in the physics simulation the capsule would be an immovable wall that stops vehicles
	// dead and that debris piles up on. Vehicles knock characters aside themselves (UWDVehicleRunOverComponent)
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	FirstPersonCamera = CreateDefaultSubobject<UWDFirstPersonCameraComponent>(TEXT("FirstPersonCamera"));
	FirstPersonCamera->SetupAttachment(GetCapsuleComponent());
	FirstPersonCamera->SetRelativeLocation(FVector(0.f, 0.f, BaseEyeHeight));
	FirstPersonCamera->bUsePawnControlRotation = true;

	DeathCameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("DeathCameraArm"));
	DeathCameraArm->SetupAttachment(GetCapsuleComponent());
	DeathCameraArm->TargetArmLength = 300.f;
	DeathCameraArm->bUsePawnControlRotation = true;

	DeathCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("DeathCamera"));
	DeathCamera->SetupAttachment(DeathCameraArm, USpringArmComponent::SocketName);
	DeathCamera->bAutoActivate = false;

	FirstPersonRig = CreateDefaultSubobject<USceneComponent>(TEXT("FirstPersonRig"));
	FirstPersonRig->SetupAttachment(FirstPersonCamera);

	FirstPersonMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonMesh"));
	FirstPersonMesh->SetupAttachment(FirstPersonRig);
	FirstPersonMesh->SetOnlyOwnerSee(true);
	FirstPersonMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonMesh->CastShadow = false;
	// Only the owner sees the arms, so nobody else needs them posed
	FirstPersonMesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;

	FirstPersonSleeves = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("FirstPersonSleeves"));
	FirstPersonSleeves->SetupAttachment(FirstPersonMesh);
	FirstPersonSleeves->SetOnlyOwnerSee(true);
	FirstPersonSleeves->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FirstPersonSleeves->CastShadow = false;
	FirstPersonSleeves->SetLeaderPoseComponent(FirstPersonMesh);

	// The Blueprint subclass sets the meshes and where they sit
	FirstPersonMesh->SetAnimInstanceClass(UWDFirstPersonArmsAnimInstance::StaticClass());

	GetMesh()->SetOwnerNoSee(true);
	GetMesh()->SetAnimInstanceClass(UWDCharacterAnimInstance::StaticClass());

	Equipment = CreateDefaultSubobject<UWDEquipmentComponent>(TEXT("Equipment"));
	FirstPersonAnim = CreateDefaultSubobject<UWDFirstPersonAnimComponent>(TEXT("FirstPersonAnim"));

	DefaultAbilities = { UWDGameplayAbility_FireWeapon::StaticClass(), UWDGameplayAbility_LaunchProjectile::StaticClass(), UWDGameplayAbility_Reload::StaticClass() };

	// Bodies of the character's physics asset
	BoneDamageMultipliers = {
		{ TEXT("head"), 2.f },
		{ TEXT("upperarm_l"), 0.8f }, { TEXT("upperarm_r"), 0.8f },
		{ TEXT("lowerarm_l"), 0.7f }, { TEXT("lowerarm_r"), 0.7f },
		{ TEXT("hand_l"), 0.6f }, { TEXT("hand_r"), 0.6f },
		{ TEXT("thigh_l"), 0.8f }, { TEXT("thigh_r"), 0.8f },
		{ TEXT("calf_l"), 0.7f }, { TEXT("calf_r"), 0.7f },
		{ TEXT("foot_l"), 0.6f }, { TEXT("foot_r"), 0.6f },
	};
}

void AWDCharacter::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	// With a physics asset, bullets pass the capsule and hit the body's parts, for per-bone damage
	USkeletalMeshComponent* Body = GetMesh();
	if (Body->GetSkeletalMeshAsset() && Body->GetPhysicsAsset())
	{
		GetCapsuleComponent()->SetCollisionResponseToChannel(WD_TRACE_CHANNEL_WEAPON, ECR_Ignore);
		Body->SetCollisionResponseToChannel(WD_TRACE_CHANNEL_WEAPON, ECR_Block);
	}
}

float AWDCharacter::GetBoneDamageMultiplier(FName Bone) const
{
	const USkeletalMeshComponent* Body = GetMesh();
	while (Bone != NAME_None)
	{
		if (const float* Multiplier = BoneDamageMultipliers.Find(Bone))
		{
			return *Multiplier;
		}
		Bone = Body->GetParentBone(Bone);
	}
	return 1.f;
}

void AWDCharacter::BeginPlay()
{
	Super::BeginPlay();

	CameraBaseLocation = FirstPersonCamera->GetRelativeLocation();

	// Shots are judged against where the shooter saw this character
	UWDLagCompensation* LagCompensation = GetWorld()->GetSubsystem<UWDLagCompensation>();
	if (HasAuthority() && LagCompensation)
	{
		LagCompensation->Register(this);
	}
}

void AWDCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsDead())
	{
		return;
	}

	// The revive breaks off when the reviver walks away, or either side can no longer take part
	if (HasAuthority() && ReviveTarget)
	{
		const bool bCanContinue = IsUp() && !IsSeated() && ReviveTarget->IsDowned() && !ReviveTarget->IsDead()
			&& FVector::DistSquared(GetActorLocation(), ReviveTarget->GetActorLocation()) <= FMath::Square(ReviveRange);
		if (!bCanContinue)
		{
			StopReviving();
		}
	}

	UpdateCameraOffset(DeltaSeconds);

	if (HasAuthority())
	{
		UpdateStaminaEffect();
	}

	// Automatic weapons keep firing while the trigger is held
	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	if (bWantsToFire && IsLocallyControlled() && Weapon && Weapon->FireMode == EWDFireMode::Automatic)
	{
		TryFire();
	}
}

void AWDCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);

	// Server
	InitAbilitySystem();
	GrantDefaultAbilities();
}

void AWDCharacter::UnPossessed()
{
	// The ASC stays on the PlayerState, so remove this pawn's effect and listener before the PlayerState is cleared
	RemoveStaminaEffect();
	UnbindStamina();

	Super::UnPossessed();
}

void AWDCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();

	// Owning client and simulated proxies
	InitAbilitySystem();
}

void AWDCharacter::NotifyControllerChanged()
{
	// Super overwrites PreviousController, so keep it for moving the mapping context
	const AController* OldController = PreviousController;
	Super::NotifyControllerChanged();

	bWantsToFire = false;

	// A character that was locally controlled loaded its config then, so its context can still come off the old controller
	const bool bLocalPlayer = IsLocallyControlled() && IsPlayerControlled();
	const UWDCharacterInputConfig* Config = bLocalPlayer ? LoadInputConfig() : LoadedInputConfig.Get();
	// Taken off the old controller too, so it does not stay active while that player drives a vehicle
	WDInput::MoveMappingContext(Config ? Config->MappingContext.Get() : nullptr, 0, OldController, Controller);

	// The first-person animation is only seen by the player behind this camera
	FirstPersonAnim->SetComponentTickEnabled(bLocalPlayer);
}

void AWDCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!EnhancedInput)
	{
		UE_LOGF(LogMultiFPS, Error, "%ls needs an EnhancedInputComponent", *GetName());
		return;
	}

	const UWDCharacterInputConfig* Config = LoadInputConfig();
	if (!Config)
	{
		return;
	}

	EnhancedInput->BindAction(Config->MoveAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Move);
	EnhancedInput->BindAction(Config->LookAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Look);
	EnhancedInput->BindAction(Config->JumpAction, ETriggerEvent::Started, this, &ThisClass::Input_Jump);
	EnhancedInput->BindAction(Config->JumpAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopJumping);
	EnhancedInput->BindAction(Config->SprintAction, ETriggerEvent::Started, this, &ThisClass::Input_StartSprint);
	EnhancedInput->BindAction(Config->SprintAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopSprint);
	EnhancedInput->BindAction(Config->CrouchAction, ETriggerEvent::Started, this, &ThisClass::Input_ToggleCrouch);
	EnhancedInput->BindAction(Config->FireAction, ETriggerEvent::Started, this, &ThisClass::Input_StartFire);
	EnhancedInput->BindAction(Config->FireAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopFire);
	EnhancedInput->BindAction(Config->ReloadAction, ETriggerEvent::Started, this, &ThisClass::Input_Reload);
	EnhancedInput->BindAction(Config->CycleWeaponAction, ETriggerEvent::Started, this, &ThisClass::Input_CycleWeapon);
	EnhancedInput->BindAction(Config->AimAction, ETriggerEvent::Started, this, &ThisClass::Input_StartAim);
	EnhancedInput->BindAction(Config->AimAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopAim);
	EnhancedInput->BindAction(Config->LeanAction, ETriggerEvent::Triggered, this, &ThisClass::Input_Lean);
	EnhancedInput->BindAction(Config->LeanAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopLean);
}

void AWDCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveStaminaEffect();
	UnbindStamina();
	UnbindHealthSet();
	UpdateDownedRegistration(false);
	if (UWDLagCompensation* LagCompensation = GetWorld()->GetSubsystem<UWDLagCompensation>())
	{
		LagCompensation->Unregister(this);
	}

	if (HasAuthority())
	{
		StopReviving();
		CancelRevive();
		GetWorldTimerManager().ClearTimer(BleedOutTimer);
	}

	if (HasAuthority() && SeatAssignment.SeatComponent)
	{
		SeatAssignment.SeatComponent->ReleaseSeat(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AWDCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDCharacter, SeatAssignment);
	DOREPLIFETIME(AWDCharacter, DeathState);
	DOREPLIFETIME(AWDCharacter, DownedState);
	DOREPLIFETIME_CONDITION(AWDCharacter, ReviveTarget, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AWDCharacter, bWantsToAim, COND_SkipOwner);
	DOREPLIFETIME_CONDITION(AWDCharacter, LeanInput, COND_SkipOwner);
}

UAbilitySystemComponent* AWDCharacter::GetAbilitySystemComponent() const
{
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	return WDPlayerState ? WDPlayerState->GetAbilitySystemComponent() : nullptr;
}

FGenericTeamId AWDCharacter::GetGenericTeamId() const
{
	const AWDPlayerState* WDPlayerState = GetWDPlayerState();
	return WDPlayerState ? WDPlayerState->GetGenericTeamId() : FGenericTeamId::NoTeam;
}

AWDPlayerState* AWDCharacter::GetWDPlayerState() const
{
	if (AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>())
	{
		return WDPlayerState;
	}

	// Unpossessing cleared ours; the vehicle pawn has it now
	const UWDVehicleSeatComponent* Seats = SeatAssignment.SeatComponent;
	const APawn* Vehicle = Seats && Seats->GetDriver() == this ? Seats->GetVehiclePawn() : nullptr;
	return Vehicle ? Vehicle->GetPlayerState<AWDPlayerState>() : nullptr;
}

UWDCharacterMovementComponent* AWDCharacter::GetWDMovement() const
{
	return CastChecked<UWDCharacterMovementComponent>(GetCharacterMovement());
}

UCameraComponent* AWDCharacter::GetFirstPersonCamera() const
{
	return FirstPersonCamera;
}

FVector AWDCharacter::GetAimDirection() const
{
	// The camera only follows the control rotation while something views through it
	return IsPlayerControlled() ? FirstPersonCamera->GetForwardVector() : GetBaseAimRotation().Vector();
}

bool AWDCharacter::CanUseWeapons() const
{
	// Both hands are on the patient while reviving
	if (!IsUp() || ReviveTarget)
	{
		return false;
	}
	if (!IsSeated())
	{
		return true;
	}

	const FWDVehicleSeat* Seat = SeatAssignment.SeatComponent->GetSeat(SeatAssignment.SeatIndex);
	return Seat && Seat->Role != EWDSeatRole::Driver && Seat->bCanUseWeapons;
}

bool AWDCharacter::IsAiming() const
{
	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	return bWantsToAim && CanUseWeapons() && !GetWDMovement()->IsSprinting() && (!Weapon || Weapon->bCanAim);
}

void AWDCharacter::SetAiming(bool bNewAiming)
{
	if (bWantsToAim == bNewAiming)
	{
		return;
	}

	bWantsToAim = bNewAiming;
	if (!HasAuthority())
	{
		ServerSetAiming(bNewAiming);
	}
}

void AWDCharacter::SetLean(int8 NewLean)
{
	NewLean = FMath::Clamp<int8>(NewLean, -1, 1);
	if (LeanInput == NewLean)
	{
		return;
	}

	LeanInput = NewLean;
	if (!HasAuthority())
	{
		ServerSetLean(NewLean);
	}
}

void AWDCharacter::ServerSetAiming_Implementation(bool bNewAiming)
{
	bWantsToAim = bNewAiming;
}

void AWDCharacter::ServerSetLean_Implementation(int8 NewLean)
{
	LeanInput = FMath::Clamp<int8>(NewLean, -1, 1);
}

void AWDCharacter::OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	AbsorbCrouchStep(-ScaledHalfHeightAdjust);
}

void AWDCharacter::OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	AbsorbCrouchStep(ScaledHalfHeightAdjust);
}

void AWDCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);

	// Still the falling speed here; movement turns it to walking after
	const float FallSpeed = -GetVelocity().Z;
	const float Damage = (FallSpeed - FallDamageMinSpeed) * FallDamagePerSpeed;
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!HasAuthority() || Damage <= 0.f || IsDead() || !AbilitySystem)
	{
		return;
	}

	// Hurting yourself: no killer, so a fatal fall counts as a suicide
	FGameplayEffectContextHandle Context = AbilitySystem->MakeEffectContext();
	Context.AddInstigator(this, this);
	FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(UWDGameplayEffect_Damage::StaticClass(), 1.f, Context);
	Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Damage::DamageDataName, -Damage);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);

	UE_LOGF(LogMultiFPS, Log, "%ls fell at %.0f cm/s for %.0f", *GetName(), FallSpeed, Damage);
}

void AWDCharacter::AbsorbCrouchStep(float CapsuleStep)
{
	// On the ground the capsule keeps its feet in place, so its center moves; in the air it resizes in place.
	// Simulated proxies get their location from the server and nobody looks through their camera.
	if (GetLocalRole() == ROLE_SimulatedProxy || !GetCharacterMovement()->bCrouchMaintainsBaseLocation)
	{
		return;
	}

	CrouchCameraOffset -= CapsuleStep;
	UpdateCameraOffset(0.f);
}

void AWDCharacter::UpdateCameraOffset(float DeltaSeconds)
{
	CrouchCameraOffset = FMath::FInterpTo(CrouchCameraOffset, 0.f, DeltaSeconds, CrouchCameraSpeed);
	if (FMath::IsNearlyZero(CrouchCameraOffset, 0.1f))
	{
		CrouchCameraOffset = 0.f;
	}
	const FVector EyeLocation = CameraBaseLocation + FVector(0.f, 0.f, CrouchCameraOffset);

	const bool bCanLean = !IsSeated() && !IsDowned() && !GetWDMovement()->IsSprinting();
	LeanAmount = FMath::FInterpTo(LeanAmount, bCanLean ? static_cast<float>(LeanInput) : 0.f, DeltaSeconds, LeanSpeed);

	float Reach = 1.f;
	if (!FMath::IsNearlyZero(LeanAmount, 0.001f))
	{
		// Stop the eye short of walls so leaning never sees through them
		const FTransform& CapsuleTransform = GetCapsuleComponent()->GetComponentTransform();
		const FVector Start = CapsuleTransform.TransformPosition(EyeLocation);
		const FVector End = CapsuleTransform.TransformPosition(EyeLocation + FVector(0.f, LeanAmount * LeanDistance, 0.f));

		FCollisionQueryParams Params(SCENE_QUERY_STAT(WDLeanProbe), false, this);
		FHitResult Hit;
		if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(WDCharacter::LeanProbeRadius), Params))
		{
			Reach = Hit.Time;
		}
	}
	else
	{
		LeanAmount = 0.f;
	}

	const float Lean = LeanAmount * Reach;
	FirstPersonCamera->SetRelativeLocation(EyeLocation + FVector(0.f, Lean * LeanDistance, 0.f));
	FirstPersonCamera->ViewRoll = Lean * LeanAngle;
}

void AWDCharacter::SetSeatAssignment(UWDVehicleSeatComponent* SeatComponent, int32 SeatIndex)
{
	const FWDSeatAssignment OldAssignment = SeatAssignment;
	SeatAssignment.SeatComponent = SeatComponent;
	SeatAssignment.SeatIndex = static_cast<int8>(SeatIndex);
	ApplySeatAssignment(OldAssignment);
	OnSeatAssignmentChanged.Broadcast(this);
}

void AWDCharacter::ClearSeatAssignment(const FVector& ExitLocation, const FVector& ExitVelocity)
{
	const FWDSeatAssignment OldAssignment = SeatAssignment;
	SeatAssignment = FWDSeatAssignment();
	SeatAssignment.ExitLocation = ExitLocation;
	ApplySeatAssignment(OldAssignment);

	// Jumping out of a moving vehicle keeps its momentum
	GetCharacterMovement()->Velocity = ExitVelocity;
	OnSeatAssignmentChanged.Broadcast(this);
}

void AWDCharacter::OnRep_SeatAssignment(const FWDSeatAssignment& OldAssignment)
{
	ApplySeatAssignment(OldAssignment);
	OnSeatAssignmentChanged.Broadcast(this);
}

void AWDCharacter::ApplySeatAssignment(const FWDSeatAssignment& OldAssignment)
{
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const FWDVehicleSeat* Seat = SeatAssignment.SeatComponent ? SeatAssignment.SeatComponent->GetSeat(SeatAssignment.SeatIndex) : nullptr;

	if (Seat)
	{
		// Movement stays off while seated so the attachment, not the movement component, places the character
		Movement->StopMovementImmediately();
		Movement->DisableMovement();
		Movement->SetComponentTickEnabled(false);
		// The capsule would fight the vehicle; the body stays shootable unless the seat hides it
		GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SetActorEnableCollision(!Seat->bHideOccupant);
		bUseControllerRotationYaw = false;

		AttachToComponent(SeatAssignment.SeatComponent->GetOwner()->GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		SetActorRelativeTransform(FTransform(Seat->Rotation, Seat->Location));
		SetActorHiddenInGame(Seat->bHideOccupant);
		return;
	}

	if (!OldAssignment.SeatComponent)
	{
		return;
	}

	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	GetCapsuleComponent()->SetCollisionEnabled(GetClass()->GetDefaultObject<AWDCharacter>()->GetCapsuleComponent()->GetCollisionEnabled());
	bUseControllerRotationYaw = GetClass()->GetDefaultObject<AWDCharacter>()->bUseControllerRotationYaw;

	SetActorLocationAndRotation(SeatAssignment.ExitLocation, FRotator(0.f, GetActorRotation().Yaw, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
	Movement->SetComponentTickEnabled(true);
	Movement->SetMovementMode(MOVE_Falling);
}

void AWDCharacter::InitAbilitySystem()
{
	AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	if (!WDPlayerState)
	{
		return;
	}

	UAbilitySystemComponent* AbilitySystemComponent = WDPlayerState->GetAbilitySystemComponent();
	AbilitySystemComponent->InitAbilityActorInfo(WDPlayerState, this);
	BindStamina(AbilitySystemComponent);

	if (HasAuthority() && !IsDead())
	{
		BindHealthSet(WDPlayerState->GetAttributeSet());
	}

	UE_LOGF(LogMultiFPS, Log, "[%ls] Ability system initialized for %ls (team %d)",
		HasAuthority() ? TEXT("Server") : TEXT("Client"), *WDPlayerState->GetPlayerName(), WDPlayerState->GetTeamIndex());
}

void AWDCharacter::GrantDefaultAbilities()
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!HasAuthority() || !AbilitySystem)
	{
		return;
	}

	for (const TSubclassOf<UGameplayAbility>& AbilityClass : DefaultAbilities)
	{
		if (AbilityClass && !AbilitySystem->FindAbilitySpecFromClass(AbilityClass))
		{
			AbilitySystem->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, this));
		}
	}
}

void AWDCharacter::BindHealthSet(UWDAttributeSet* HealthSet)
{
	UnbindHealthSet();

	if (HealthSet)
	{
		HealthSet->OnOutOfHealth.AddUObject(this, &ThisClass::HandleOutOfHealth);
		HealthSet->OnDamaged.AddUObject(this, &ThisClass::HandleDamaged);
		BoundHealthSet = HealthSet;
	}
}

void AWDCharacter::BindStamina(UAbilitySystemComponent* AbilitySystem)
{
	UnbindStamina();

	StaminaAbilitySystem = AbilitySystem;
	StaminaChangedHandle = AbilitySystem->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetStaminaAttribute())
		.AddUObject(this, &ThisClass::HandleStaminaChanged);
}

void AWDCharacter::UnbindStamina()
{
	if (UAbilitySystemComponent* AbilitySystem = StaminaAbilitySystem.Get())
	{
		AbilitySystem->GetGameplayAttributeValueChangeDelegate(UWDAttributeSet::GetStaminaAttribute()).Remove(StaminaChangedHandle);
	}
	StaminaAbilitySystem.Reset();
	StaminaChangedHandle.Reset();
}

void AWDCharacter::HandleStaminaChanged(const FOnAttributeChangeData& Data)
{
	// The owner's client hears the replicated value; others take no sprint input
	if (Data.NewValue <= 0.f && IsLocallyControlled())
	{
		GetWDMovement()->SetWantsToSprint(false);
	}
}

void AWDCharacter::UnbindHealthSet()
{
	if (UWDAttributeSet* HealthSet = BoundHealthSet.Get())
	{
		HealthSet->OnOutOfHealth.RemoveAll(this);
		HealthSet->OnDamaged.RemoveAll(this);
	}
	BoundHealthSet.Reset();
}

void AWDCharacter::HandleDamaged(AActor* DamageInstigator, AActor* DamageCauser, float Damage)
{
	if (IsDead())
	{
		return;
	}

	// Through the PlayerState, since a seated driver's controller possesses the vehicle
	const AWDPlayerState* VictimState = GetWDPlayerState();
	if (AWDPlayerController* VictimController = VictimState ? Cast<AWDPlayerController>(VictimState->GetPlayerController()) : nullptr)
	{
		VictimController->ClientReceivedDamage(DamageCauser ? DamageCauser->GetActorLocation() : GetActorLocation(), Damage);
	}

	// No hit marker for hurting yourself
	const AWDPlayerState* AttackerState = Cast<AWDPlayerState>(DamageInstigator);
	AWDPlayerController* AttackerController = AttackerState ? Cast<AWDPlayerController>(AttackerState->GetPlayerController()) : nullptr;
	if (AttackerController && AttackerState != VictimState)
	{
		const UWDAttributeSet* HealthSet = BoundHealthSet.Get();
		AttackerController->ClientConfirmedHit(HealthSet && HealthSet->GetHealth() <= 0.f);
	}

	// Tells a bot who hurt it. Reported for the pawn its controller possesses, the vehicle while it drives
	APawn* AttackerPawn = AttackerState ? AttackerState->GetPawn() : nullptr;
	if (HasAuthority() && AttackerPawn && AttackerState != VictimState)
	{
		APawn* VictimPawn = VictimState && VictimState->GetPawn() ? VictimState->GetPawn() : this;
		UAISense_Damage::ReportDamageEvent(this, VictimPawn, AttackerPawn, Damage, AttackerPawn->GetActorLocation(), GetActorLocation());
	}

	// Any damage finishes off a downed character
	if (IsDowned())
	{
		Die(DamageInstigator, DamageCauser);
	}
}

void AWDCharacter::HandleOutOfHealth(AActor* DamageInstigator, AActor* DamageCauser)
{
	if (!IsUp())
	{
		return;
	}

	// Nobody can reach a seated passenger, so a vehicle seat kills outright
	if (!IsSeated() && BleedOutDuration > 0.f)
	{
		EnterDowned(DamageInstigator, DamageCauser);
		return;
	}
	Die(DamageInstigator, DamageCauser);
}

void AWDCharacter::EnterDowned(AActor* DamageInstigator, AActor* DamageCauser)
{
	StopReviving();
	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent())
	{
		AbilitySystem->CancelAllAbilities();
	}

	DownedInstigator = DamageInstigator;
	DownedCauser = DamageCauser;

	FWDDownedState NewState;
	NewState.bIsDowned = true;
	NewState.BleedOutTime = WDCharacter::GetServerTime(GetWorld()) + BleedOutDuration;
	GetWorldTimerManager().SetTimer(BleedOutTimer, this, &ThisClass::BleedOut, BleedOutDuration, false);

	SetDownedState(NewState);

	UE_LOGF(LogMultiFPS, Log, "%ls is down", *GetName());
}

void AWDCharacter::BleedOut()
{
	if (IsDowned() && !IsDead())
	{
		Die(DownedInstigator.Get(), DownedCauser.Get());
	}
}

void AWDCharacter::GiveUp()
{
	if (HasAuthority() && Reviver.IsValid())
	{
		// Being revived; giving up now would only waste the teammate's effort
		return;
	}
	BleedOut();
}

AWDCharacter* AWDCharacter::FindRevivableTeammate() const
{
	const FGenericTeamId Team = GetGenericTeamId();
	if (!IsUp() || IsSeated() || Team == FGenericTeamId::NoTeam)
	{
		return nullptr;
	}

	const UWDDownedRegistry* Registry = GetWorld()->GetSubsystem<UWDDownedRegistry>();
	if (!Registry)
	{
		return nullptr;
	}

	// Only the few downed characters, so no world query
	AWDCharacter* Best = nullptr;
	float BestDistanceSquared = FMath::Square(ReviveRange);
	for (const TWeakObjectPtr<AWDCharacter>& Entry : Registry->GetDownedCharacters())
	{
		AWDCharacter* Candidate = Entry.Get();
		// A revive in progress shows on the downed side, so clients can skip it too
		if (!Candidate || Candidate == this || !Candidate->IsDowned() || Candidate->IsDead() || Candidate->DownedState.ReviveTime > 0.0
			|| Candidate->GetGenericTeamId() != Team)
		{
			continue;
		}

		const float DistanceSquared = FVector::DistSquared(GetActorLocation(), Candidate->GetActorLocation());
		if (DistanceSquared <= BestDistanceSquared)
		{
			BestDistanceSquared = DistanceSquared;
			Best = Candidate;
		}
	}
	return Best;
}

bool AWDCharacter::StartReviving(AWDCharacter* Target)
{
	if (!HasAuthority() || !Target || Target == this || ReviveTarget || !IsUp() || IsSeated()
		|| !Target->IsDowned() || Target->IsDead() || Target->Reviver.IsValid())
	{
		return false;
	}
	if (GetGenericTeamId() == FGenericTeamId::NoTeam || Target->GetGenericTeamId() != GetGenericTeamId()
		|| FVector::DistSquared(GetActorLocation(), Target->GetActorLocation()) > FMath::Square(ReviveRange))
	{
		return false;
	}

	SetReviveTarget(Target);
	Target->Reviver = this;
	SetAiming(false);

	// The bleed-out waits while the revive runs
	FTimerManager& TimerManager = GetWorldTimerManager();
	const double Now = WDCharacter::GetServerTime(GetWorld());
	Target->PausedBleedOutRemaining = FMath::Max(static_cast<float>(Target->DownedState.BleedOutTime - Now), 0.f);
	TimerManager.ClearTimer(Target->BleedOutTimer);

	TimerManager.SetTimer(Target->ReviveTimer, Target, &ThisClass::CompleteRevive, FMath::Max(Target->ReviveDuration, KINDA_SMALL_NUMBER), false);

	FWDDownedState TargetState = Target->DownedState;
	TargetState.ReviveTime = Now + Target->ReviveDuration;
	Target->SetDownedState(TargetState);
	return true;
}

void AWDCharacter::StopReviving()
{
	if (ReviveTarget)
	{
		ReviveTarget->CancelRevive();
	}
	SetReviveTarget(nullptr);
}

void AWDCharacter::CancelRevive()
{
	if (AWDCharacter* RevivedBy = Reviver.Get())
	{
		RevivedBy->SetReviveTarget(nullptr);
	}
	Reviver.Reset();

	FTimerManager& TimerManager = GetWorldTimerManager();
	if (!TimerManager.IsTimerActive(ReviveTimer))
	{
		return;
	}
	TimerManager.ClearTimer(ReviveTimer);

	FWDDownedState NewState = DownedState;
	NewState.ReviveTime = 0.0;
	if (IsDowned() && !IsDead())
	{
		// The bleed-out picks up where it stopped
		NewState.BleedOutTime = WDCharacter::GetServerTime(GetWorld()) + PausedBleedOutRemaining;
		TimerManager.SetTimer(BleedOutTimer, this, &ThisClass::BleedOut, FMath::Max(PausedBleedOutRemaining, KINDA_SMALL_NUMBER), false);
	}
	SetDownedState(NewState);
}

void AWDCharacter::CompleteRevive()
{
	AWDCharacter* RevivedBy = Reviver.Get();
	if (RevivedBy)
	{
		RevivedBy->SetReviveTarget(nullptr);
		UE_LOGF(LogMultiFPS, Log, "%ls revived %ls", *RevivedBy->GetName(), *GetName());
	}
	Reviver.Reset();
	GetWorldTimerManager().ClearTimer(BleedOutTimer);
	DownedInstigator.Reset();
	DownedCauser.Reset();

	if (!IsDowned() || IsDead())
	{
		return;
	}

	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent())
	{
		const float MaxHealth = AbilitySystem->GetNumericAttribute(UWDAttributeSet::GetMaxHealthAttribute());
		AbilitySystem->SetNumericAttributeBase(UWDAttributeSet::GetHealthAttribute(), FMath::Min(ReviveHealth, MaxHealth));
	}

	SetDownedState(FWDDownedState());

	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->CharacterRevived(this, RevivedBy);
	}
}

void AWDCharacter::OnRep_DownedState(const FWDDownedState& OldState)
{
	ApplyDownedState(OldState.bIsDowned);
	OnDownedStateChanged.Broadcast(this);
}

void AWDCharacter::SetDownedState(const FWDDownedState& NewState)
{
	const FWDDownedState OldState = DownedState;
	DownedState = NewState;
	OnRep_DownedState(OldState);
	ForceNetUpdate();
}

void AWDCharacter::OnRep_ReviveTarget()
{
	OnReviveTargetChanged.Broadcast(this);
}

void AWDCharacter::SetReviveTarget(AWDCharacter* NewTarget)
{
	if (ReviveTarget == NewTarget)
	{
		return;
	}
	ReviveTarget = NewTarget;
	OnRep_ReviveTarget();
	ForceNetUpdate();
}

void AWDCharacter::ApplyDownedState(bool bWasDowned)
{
	UpdateDownedRegistration();

	// Death takes the body over from here
	if (IsDead() || IsDowned() == bWasDowned)
	{
		return;
	}

	AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	if (IsDowned())
	{
		bWantsToFire = false;
		bWantsToAim = false;
		LeanInput = 0;
		if (Weapon)
		{
			Weapon->SetEquipped(false);
		}
		FirstPersonMesh->SetVisibility(false, true);

		// Crouch is predicted by the owner, so the owner has to ask for it
		if (IsLocallyControlled())
		{
			GetWDMovement()->SetWantsToSprint(false);
			Crouch();
		}
		return;
	}

	if (Weapon)
	{
		Weapon->SetEquipped(true);
	}
	FirstPersonMesh->SetVisibility(true, true);
	if (IsLocallyControlled())
	{
		UnCrouch();
	}
}

void AWDCharacter::UpdateDownedRegistration(bool bInPlay)
{
	if (UWDDownedRegistry* Registry = GetWorld()->GetSubsystem<UWDDownedRegistry>())
	{
		Registry->SetDowned(this, bInPlay && IsDowned() && !IsDead());
	}
}

void AWDCharacter::Die(AActor* DamageInstigator, AActor* DamageCauser)
{
	if (IsDead())
	{
		return;
	}

	StopReviving();
	CancelRevive();
	GetWorldTimerManager().ClearTimer(BleedOutTimer);

	// Out of the vehicle first, so a driver's controller comes back to this pawn for the respawn
	if (SeatAssignment.SeatComponent)
	{
		SeatAssignment.SeatComponent->ExitSeat(this);
	}

	// The PlayerState's ability system outlives this pawn; the next pawn binds again
	UnbindHealthSet();
	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent())
	{
		AbilitySystem->CancelAllAbilities();
	}
	RemoveStaminaEffect();

	FVector FallDirection = DamageCauser ? (GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
	if (FallDirection.IsNearlyZero())
	{
		FallDirection = -GetActorForwardVector();
	}

	DeathState.bIsDead = true;
	DeathState.FallDirection = FallDirection;
	ApplyDeath();
	OnDied.Broadcast(this);
	ForceNetUpdate();

	if (AWDGameMode* GameMode = GetWorld()->GetAuthGameMode<AWDGameMode>())
	{
		GameMode->CharacterDied(this, DamageInstigator, DamageCauser);
	}
}

void AWDCharacter::OnRep_DeathState()
{
	if (DeathState.bIsDead)
	{
		ApplyDeath();
		OnDied.Broadcast(this);
	}
}

void AWDCharacter::ApplyDeath()
{
	UpdateDownedRegistration();

	bWantsToFire = false;
	bWantsToAim = false;
	LeanInput = 0;
	LeanAmount = 0.f;
	FirstPersonCamera->ViewRoll = 0.f;

	UCharacterMovementComponent* Movement = GetCharacterMovement();
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	Movement->SetComponentTickEnabled(false);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bUseControllerRotationYaw = false;

	if (AWDWeapon* Weapon = Equipment->GetCurrentWeapon())
	{
		Weapon->SetEquipped(false);
	}
	FirstPersonMesh->SetVisibility(false, true);

	if (IsLocallyControlled() && IsPlayerControlled())
	{
		FirstPersonCamera->Deactivate();
		DeathCamera->Activate();
	}

	// Ragdolls when the mesh has a physics asset
	USkeletalMeshComponent* Body = GetMesh();
	if (!Body->GetSkeletalMeshAsset() || !Body->GetPhysicsAsset())
	{
		return;
	}

	// The owner sees its own body too now that the view is third person
	Body->SetOwnerNoSee(false);
	Body->SetCollisionProfileName(TEXT("Ragdoll"));
	// Shots pass through bodies, and the death camera does not snap in front of its own body
	Body->SetCollisionResponseToChannel(WD_TRACE_CHANNEL_WEAPON, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	Body->SetSimulatePhysics(true);

	Body->AddImpulseToAllBodiesBelow(DeathState.FallDirection * DeathImpulse, NAME_None, true);
}

void AWDCharacter::TryFire()
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	if (AbilitySystem && Weapon && Weapon->FireAbility)
	{
		AbilitySystem->TryActivateAbilityByClass(Weapon->FireAbility);
	}
}

void AWDCharacter::UpdateStaminaEffect()
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!AbilitySystem)
	{
		return;
	}

	const bool bShouldDrain = GetWDMovement()->IsSprinting();
	if (StaminaEffectHandle.IsValid() && bShouldDrain == bStaminaDrainActive)
	{
		return;
	}

	RemoveStaminaEffect();

	const UGameplayEffect* Effect = bShouldDrain
		? GetDefault<UWDGameplayEffect_StaminaDrain>()
		: static_cast<const UGameplayEffect*>(GetDefault<UWDGameplayEffect_StaminaRegen>());

	FGameplayEffectContextHandle Context = AbilitySystem->MakeEffectContext();
	Context.AddSourceObject(this);
	StaminaEffectHandle = AbilitySystem->ApplyGameplayEffectToSelf(Effect, 1.f, Context);
	bStaminaDrainActive = bShouldDrain;
}

void AWDCharacter::RemoveStaminaEffect()
{
	if (!StaminaEffectHandle.IsValid())
	{
		return;
	}

	if (UAbilitySystemComponent* AbilitySystem = StaminaEffectHandle.GetOwningAbilitySystemComponent())
	{
		AbilitySystem->RemoveActiveGameplayEffect(StaminaEffectHandle);
	}
	StaminaEffectHandle.Invalidate();
}

UWDCharacterInputConfig* AWDCharacter::LoadInputConfig()
{
	if (!LoadedInputConfig)
	{
		LoadedInputConfig = WDInput::LoadConfig(InputConfig, GetDefault<UWDInputSettings>()->CharacterInput, *this);
	}
	return LoadedInputConfig;
}

void AWDCharacter::Input_Move(const FInputActionValue& Value)
{
	if (IsSeated() || IsDead())
	{
		return;
	}

	const FVector2D Axis = Value.Get<FVector2D>();
	AddMovementInput(GetActorForwardVector(), Axis.Y);
	AddMovementInput(GetActorRightVector(), Axis.X);
}

void AWDCharacter::Input_Look(const FInputActionValue& Value)
{
	FVector2D Axis = Value.Get<FVector2D>();
	if (const UWDGameUserSettings* Settings = UWDGameUserSettings::Get())
	{
		Axis = Settings->ScaleLookInput(Axis, IsAiming());
	}
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(Axis.Y);
}

void AWDCharacter::Input_Jump()
{
	// Dead: deploys
	if (AWDPlayerController* DeadPlayer = IsDead() ? Cast<AWDPlayerController>(GetController()) : nullptr)
	{
		DeadPlayer->RequestDeploy();
		return;
	}
	if (IsSeated() || !IsUp())
	{
		return;
	}

	// Jump stands up first when crouched
	if (bIsCrouched)
	{
		UnCrouch();
		return;
	}
	Jump();
}

void AWDCharacter::Input_StopJumping()
{
	StopJumping();
}

void AWDCharacter::Input_StartSprint()
{
	// Exhausted until some stamina comes back
	const UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (IsSeated() || !IsUp() || (AbilitySystem && AbilitySystem->GetNumericAttribute(UWDAttributeSet::GetStaminaAttribute()) <= 0.f))
	{
		return;
	}

	if (bIsCrouched)
	{
		UnCrouch();
	}
	GetWDMovement()->SetWantsToSprint(true);
}

void AWDCharacter::Input_StopSprint()
{
	GetWDMovement()->SetWantsToSprint(false);
}

void AWDCharacter::Input_ToggleCrouch()
{
	if (IsSeated() || !IsUp())
	{
		return;
	}

	if (bIsCrouched)
	{
		UnCrouch();
	}
	else
	{
		Crouch();
	}
}

void AWDCharacter::StartFiring()
{
	if (!CanUseWeapons())
	{
		return;
	}

	bWantsToFire = true;

	// An empty magazine reloads instead
	const AWDWeapon* Weapon = Equipment->GetCurrentWeapon();
	if (Weapon && Weapon->bUsesAmmo && Weapon->GetAmmo() <= 0)
	{
		Reload();
		return;
	}
	TryFire();
}

void AWDCharacter::StopFiring()
{
	bWantsToFire = false;
}

void AWDCharacter::Reload()
{
	if (UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent())
	{
		AbilitySystem->TryActivateAbilityByClass(UWDGameplayAbility_Reload::StaticClass());
	}
}

void AWDCharacter::Input_StartFire()
{
	// Dead: watches the next teammate
	if (AWDPlayerController* DeadPlayer = IsDead() ? Cast<AWDPlayerController>(GetController()) : nullptr)
	{
		DeadPlayer->CycleSpectate(1);
		return;
	}
	StartFiring();
}

void AWDCharacter::Input_StopFire()
{
	StopFiring();
}

void AWDCharacter::Input_Reload()
{
	Reload();
}

void AWDCharacter::Input_CycleWeapon(const FInputActionValue& Value)
{
	if (!CanUseWeapons())
	{
		return;
	}

	// Wheel up selects the previous slot, as in most shooters
	Equipment->CycleWeapon(Value.Get<float>() > 0.f ? -1 : 1);
}

void AWDCharacter::Input_StartAim()
{
	// Dead: watches the previous teammate
	if (AWDPlayerController* DeadPlayer = IsDead() ? Cast<AWDPlayerController>(GetController()) : nullptr)
	{
		DeadPlayer->CycleSpectate(-1);
		return;
	}
	if (!CanUseWeapons())
	{
		return;
	}
	SetAiming(true);
}

void AWDCharacter::Input_StopAim()
{
	SetAiming(false);
}

void AWDCharacter::Input_Lean(const FInputActionValue& Value)
{
	if (IsSeated() || !IsUp())
	{
		return;
	}

	const float Axis = Value.Get<float>();
	SetLean(Axis > 0.5f ? 1 : (Axis < -0.5f ? -1 : 0));
}

void AWDCharacter::Input_StopLean()
{
	SetLean(0);
}

UAISense_Sight::EVisibilityResult AWDCharacter::CanBeSeenFrom(const FCanBeSeenFromContext& Context, FVector& OutSeenLocation,
	int32& OutNumberOfLoSChecksPerformed, int32& OutNumberOfAsyncLosCheckRequested, float& OutSightStrength,
	int32* UserData, const FOnPendingVisibilityQueryProcessedDelegate* Delegate)
{
	OutNumberOfLoSChecksPerformed = 0;
	OutNumberOfAsyncLosCheckRequested = 0;
	OutSightStrength = 0.f;

	const FVector TargetLocation = GetActorLocation();
	const UWDSmokeSubsystem* Smoke = GetWorld()->GetSubsystem<UWDSmokeSubsystem>();
	if (Smoke && Smoke->BlocksSight(Context.ObserverLocation, TargetLocation))
	{
		return UAISense_Sight::EVisibilityResult::NotVisible;
	}

	// The engine's own test: seen unless something other than this character is in the way
	FHitResult Hit;
	const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Context.ObserverLocation, TargetLocation,
		GetDefault<UAISystem>()->DefaultSightCollisionChannel, FCollisionQueryParams(SCENE_QUERY_STAT(WDSightTarget), true, Context.IgnoreActor));
	OutNumberOfLoSChecksPerformed = 1;
	if (bHit && !(Hit.GetActor() && Hit.GetActor()->IsOwnedBy(this)))
	{
		return UAISense_Sight::EVisibilityResult::NotVisible;
	}
	OutSeenLocation = TargetLocation;
	OutSightStrength = 1.f;
	return UAISense_Sight::EVisibilityResult::Visible;
}

void AWDCharacter::Blind(float Duration)
{
	UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	if (!HasAuthority() || !AbilitySystem || Duration <= 0.f)
	{
		return;
	}

	FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(UWDGameplayEffect_Blinded::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
	Spec.Data->SetSetByCallerMagnitude(UWDGameplayEffect_Blinded::DurationDataName, Duration);
	AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data);
	UE_LOGF(LogMultiFPS, Log, "%ls blinded for %.1f s", *GetName(), Duration);

	if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(GetController()))
	{
		PlayerController->ClientFlashed(Duration);
	}
}

bool AWDCharacter::IsBlinded() const
{
	const UAbilitySystemComponent* AbilitySystem = GetAbilitySystemComponent();
	return AbilitySystem && AbilitySystem->HasMatchingGameplayTag(WDGameplayTags::State_Blinded);
}
