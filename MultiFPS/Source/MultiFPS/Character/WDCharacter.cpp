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
#include "Game/WDBomb.h"
#include "Game/WDGameState.h"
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
}

AWDCharacter::AWDCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UWDCharacterMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	// Movement and traces only: in the physics simulation the capsule would be an immovable wall that debris piles up on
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

	// Who is an enemy depends on the local player's team and this character's, either of which can change
	AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	if (GetNetMode() != NM_DedicatedServer && WDGameState)
	{
		WDGameState->OnLocalTeamChanged.AddUObject(this, &ThisClass::HandleTeamsChanged);
		WDGameState->OnPlayersChanged.AddUObject(this, &ThisClass::HandleTeamsChanged);
	}
	UpdateTeamHighlight();
}

void AWDCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (IsDead())
	{
		return;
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
	UpdateTeamHighlight();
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
	UpdateTeamHighlight();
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
	EnhancedInput->BindAction(Config->CrouchAction, ETriggerEvent::Started, this, &ThisClass::Input_StartCrouch);
	EnhancedInput->BindAction(Config->CrouchAction, ETriggerEvent::Completed, this, &ThisClass::Input_StopCrouch);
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
	if (AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>())
	{
		WDGameState->OnLocalTeamChanged.RemoveAll(this);
		WDGameState->OnPlayersChanged.RemoveAll(this);
	}
	RemoveStaminaEffect();
	UnbindStamina();
	UnbindHealthSet();
	if (UWDLagCompensation* LagCompensation = GetWorld()->GetSubsystem<UWDLagCompensation>())
	{
		LagCompensation->Unregister(this);
	}

	Super::EndPlay(EndPlayReason);
}

void AWDCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(AWDCharacter, DeathState);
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
	return GetPlayerState<AWDPlayerState>();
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

void AWDCharacter::UpdateTeamHighlight()
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return;
	}
	const AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>();
	const AWDPlayerState* WDPlayerState = GetPlayerState<AWDPlayerState>();
	const int32 LocalTeam = WDGameState ? WDGameState->GetLocalTeam() : INDEX_NONE;
	const int32 Team = WDPlayerState ? WDPlayerState->GetTeamIndex() : INDEX_NONE;
	const bool bEnemy = !IsDead() && LocalTeam != INDEX_NONE && Team != INDEX_NONE && Team != LocalTeam;
	GetMesh()->SetOverlayMaterial(bEnemy ? EnemyHighlightMaterial.Get() : nullptr);
}

void AWDCharacter::HandleTeamsChanged(AWDGameState* GameState)
{
	UpdateTeamHighlight();
}

bool AWDCharacter::CanUseWeapons() const
{
	return !IsDead() && !IsHeldInPlace();
}

bool AWDCharacter::IsHeldInPlace() const
{
	const AWDGameState* WDGameState = GetWorld() ? GetWorld()->GetGameState<AWDGameState>() : nullptr;
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	return WDGameState && (WDGameState->IsBuyPhase() || (Bomb && Bomb->GetActionCharacter() == this));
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

	const bool bCanLean = !GetWDMovement()->IsSprinting();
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
}

void AWDCharacter::HandleOutOfHealth(AActor* DamageInstigator, AActor* DamageCauser)
{
	Die(DamageInstigator, DamageCauser);
}

void AWDCharacter::Die(AActor* DamageInstigator, AActor* DamageCauser)
{
	if (IsDead())
	{
		return;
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
	UpdateTeamHighlight();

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
	if (IsDead())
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
	if (IsDead())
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
	if (IsDead() || (AbilitySystem && AbilitySystem->GetNumericAttribute(UWDAttributeSet::GetStaminaAttribute()) <= 0.f))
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

void AWDCharacter::Input_StartCrouch()
{
	if (!IsDead())
	{
		Crouch();
	}
}

void AWDCharacter::Input_StopCrouch()
{
	UnCrouch();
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
	if (IsDead())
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
