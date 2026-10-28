// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AbilitySystemInterface.h"
#include "ActiveGameplayEffectHandle.h"
#include "GenericTeamAgentInterface.h"
#include "Perception/AISightTargetInterface.h"
#include "WDCharacter.generated.h"

class UAbilitySystemComponent;
class UAnimSequence;
class UGameplayAbility;
class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UWDAttributeSet;
class UWDCharacterInputConfig;
class UWDCharacterMovementComponent;
class UWDEquipmentComponent;
class UWDFirstPersonAnimComponent;
class UWDFirstPersonCameraComponent;
class UWDVehicleSeatComponent;
struct FInputActionValue;
struct FOnAttributeChangeData;

/** Which vehicle seat a character occupies. Replicated so every machine attaches the character the same way. */
USTRUCT()
struct FWDSeatAssignment
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UWDVehicleSeatComponent> SeatComponent;

	UPROPERTY()
	int8 SeatIndex = INDEX_NONE;

	/** Where the character was placed when it last left a seat. */
	UPROPERTY()
	FVector_NetQuantize ExitLocation = FVector::ZeroVector;
};

/** Replicated so every machine turns the body into a ragdoll falling the same way. */
USTRUCT()
struct FWDDeathState
{
	GENERATED_BODY()

	UPROPERTY()
	bool bIsDead = false;

	/** Horizontal direction the body is pushed, away from the killer. */
	UPROPERTY()
	FVector_NetQuantizeNormal FallDirection = FVector::ZeroVector;
};

/** Replicated so every machine shows the character downed, and how long until it bleeds out or is back up. */
USTRUCT()
struct FWDDownedState
{
	GENERATED_BODY()

	UPROPERTY()
	bool bIsDowned = false;

	/** Server world time the character bleeds out. Not counting down while a revive has the bleed-out paused. */
	UPROPERTY()
	double BleedOutTime = 0.0;

	/** Server world time a revive in progress completes, 0 when nobody is reviving. */
	UPROPERTY()
	double ReviveTime = 0.0;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnSeatAssignmentChanged, AWDCharacter* /*Character*/);
DECLARE_MULTICAST_DELEGATE_OneParam(FWDOnCharacterStateChanged, AWDCharacter* /*Character*/);

/**
 * Base player character. The AbilitySystemComponent lives on AWDPlayerState; this pawn is its avatar.
 *
 * View: the owner sees FirstPersonMesh through FirstPersonCamera, everyone else sees the body mesh.
 * The arms and held weapon hang off FirstPersonRig, which UWDFirstPersonAnimComponent moves procedurally.
 */
UCLASS()
class MULTIFPS_API AWDCharacter : public ACharacter, public IAbilitySystemInterface, public IGenericTeamAgentInterface,
	public IAISightTargetInterface
{
	GENERATED_BODY()

public:
	AWDCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void OnRep_PlayerState() override;
	virtual void NotifyControllerChanged() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	// IAbilitySystemInterface
	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	// IGenericTeamAgentInterface
	virtual FGenericTeamId GetGenericTeamId() const override;

	// IAISightTargetInterface: as the default sight test, but smoke between hides this character from bots
	virtual UAISense_Sight::EVisibilityResult CanBeSeenFrom(const FCanBeSeenFromContext& Context, FVector& OutSeenLocation,
		int32& OutNumberOfLoSChecksPerformed, int32& OutNumberOfAsyncLosCheckRequested, float& OutSightStrength,
		int32* UserData = nullptr, const FOnPendingVisibilityQueryProcessedDelegate* Delegate = nullptr) override;

	/** Server: blinded by a flash for Duration. A bot picks no targets meanwhile; a player's view goes white. */
	void Blind(float Duration);

	/** Blinded by a flash, on the server and the owning client. */
	bool IsBlinded() const;

	/** This character's PlayerState, also while driving, when the controller possesses the vehicle and this pawn has none. */
	class AWDPlayerState* GetWDPlayerState() const;

	UWDCharacterMovementComponent* GetWDMovement() const;
	UWDEquipmentComponent* GetEquipment() const { return Equipment; }
	UCameraComponent* GetFirstPersonCamera() const;

	/** Third-person locomotion clips, played by UWDCharacterAnimInstance. */
	const UAnimSequence* GetIdleClip() const { return IdleClip; }
	const UAnimSequence* GetWalkClip() const { return WalkClip; }
	const UAnimSequence* GetRunClip() const { return RunClip; }
	const UAnimSequence* GetFallClip() const { return FallClip; }
	/** Parent of the first-person arms and the held weapon. */
	USceneComponent* GetFirstPersonRig() const { return FirstPersonRig; }
	UWDFirstPersonAnimComponent* GetFirstPersonAnim() const { return FirstPersonAnim; }

	/** Server only. Called by UWDVehicleSeatComponent; use its EnterSeat / SwitchSeat / ExitSeat instead. */
	void SetSeatAssignment(UWDVehicleSeatComponent* SeatComponent, int32 SeatIndex);
	void ClearSeatAssignment(const FVector& ExitLocation, const FVector& ExitVelocity);

	bool IsSeated() const { return SeatAssignment.SeatComponent != nullptr; }
	UWDVehicleSeatComponent* GetVehicleSeats() const { return SeatAssignment.SeatComponent; }

	/** The character got in, switched seats or got out. Fires on every machine. */
	FWDOnSeatAssignmentChanged OnSeatAssignmentChanged;

	/** Went down, got back up, or a revive started or broke off (GetDownedState changed). Fires on every machine. */
	FWDOnCharacterStateChanged OnDownedStateChanged;

	/** The character died. Fires on every machine. */
	FWDOnCharacterStateChanged OnDied;

	/** GetReviveTarget changed. Fires on the server and the owning client. */
	FWDOnCharacterStateChanged OnReviveTargetChanged;

	/** Alive, and on foot or in a seat that allows firing its own weapons. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool CanUseWeapons() const;

	/** Pulls the trigger: fires, or reloads an empty magazine. Automatic weapons keep firing until StopFiring. */
	void StartFiring();
	void StopFiring();

	/** Reloads the held weapon if it can. */
	void Reload();

	/** Where shots go: the first-person camera's forward for players, the control rotation for bots, which have no view. */
	FVector GetAimDirection() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return DeathState.bIsDead; }

	/** Out of health but not dead yet: crawling, unarmed, bleeding out until a teammate revives it. */
	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDowned() const { return DownedState.bIsDowned; }

	/** Neither downed nor dead. */
	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsUp() const { return !IsDead() && !IsDowned(); }

	const FWDDownedState& GetDownedState() const { return DownedState; }

	/** Seconds a full revive takes. */
	float GetReviveDuration() const { return ReviveDuration; }
	float GetReviveRange() const { return ReviveRange; }

	/** The downed teammate this character is reviving. Known on the server and the owning client. */
	AWDCharacter* GetReviveTarget() const { return ReviveTarget; }

	/** Closest downed teammate within ReviveRange that nobody else is reviving. Works on clients too, for the prompt. */
	AWDCharacter* FindRevivableTeammate() const;

	/** Server: starts reviving Target. False when this character cannot revive Target now. */
	bool StartReviving(AWDCharacter* Target);

	/** Server: breaks off the revive in progress, if any. */
	void StopReviving();

	/** Server: a downed character gives up and dies, credited to whoever downed it. */
	void GiveUp();

	/** Aim input is held and nothing (sprinting, the seat, death) prevents aiming. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsAiming() const;

	/** -1 leaning left, 1 leaning right, in between while moving. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	float GetLeanAmount() const { return LeanAmount; }

	/** Damage scale for a hit on Bone of the body: BoneDamageMultipliers of the bone or its nearest listed parent, else 1. */
	float GetBoneDamageMultiplier(FName Bone) const;

	virtual void PostInitializeComponents() override;
	virtual void OnStartCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void OnEndCrouch(float HalfHeightAdjust, float ScaledHalfHeightAdjust) override;
	virtual void Landed(const FHitResult& Hit) override;

	/** The input config this locally controlled character set up; null before then. */
	const UWDCharacterInputConfig* GetInputConfig() const { return LoadedInputConfig; }

protected:
	/** Binds this pawn as the avatar of the PlayerState's AbilitySystemComponent. Runs on server and owning client. */
	void InitAbilitySystem();

	/** Server: gives the PlayerState's ability system the DefaultAbilities it does not have yet. */
	void GrantDefaultAbilities();

	/** Activates the fire ability; it fails quietly until the weapon's fire interval has passed. */
	void TryFire();

	/** Server: keeps the stamina drain effect on while sprinting and the regen effect on otherwise. */
	void UpdateStaminaEffect();
	void RemoveStaminaEffect();

	/** Listens for stamina running out on the PlayerState's ability system while this pawn is its avatar. */
	void BindStamina(UAbilitySystemComponent* AbilitySystem);
	void UnbindStamina();
	/** Releases sprint on exhaustion so the player has to press it again once stamina refills. */
	void HandleStaminaChanged(const FOnAttributeChangeData& Data);

	/** Server: listens for the PlayerState's health reaching 0 while this pawn is its avatar. */
	void BindHealthSet(UWDAttributeSet* HealthSet);
	void UnbindHealthSet();
	void HandleOutOfHealth(AActor* DamageInstigator, AActor* DamageCauser);
	/** Server: tells the victim where the damage came from and the attacker that it landed. */
	void HandleDamaged(AActor* DamageInstigator, AActor* DamageCauser, float Damage);

	UFUNCTION()
	void OnRep_DeathState();

	/** Stops the character and turns its body into a ragdoll. Runs on every machine. */
	void ApplyDeath();

	/** Server: kills the character for good and tells the game mode. */
	void Die(AActor* DamageInstigator, AActor* DamageCauser);

	/** Server: health ran out on foot. Drops the character and starts the bleed-out. */
	void EnterDowned(AActor* DamageInstigator, AActor* DamageCauser);

	/** Server: a revive finished; back up with ReviveHealth. */
	void CompleteRevive();

	/** Server: the bleed-out ran out. */
	void BleedOut();

	/** Server: the reviver let go, strayed or went down; the bleed-out carries on. Clears both sides of the revive. */
	void CancelRevive();

	UFUNCTION()
	void OnRep_DownedState(const FWDDownedState& OldState);

	/** Server: replaces DownedState and applies it as a client would on replication. */
	void SetDownedState(const FWDDownedState& NewState);

	UFUNCTION()
	void OnRep_ReviveTarget();

	/** Server: the one place ReviveTarget changes. */
	void SetReviveTarget(AWDCharacter* NewTarget);

	/** Crawls with the weapon put away while downed, stands back up otherwise. Runs on every machine. */
	void ApplyDownedState(bool bWasDowned);
	/** Lists or unlists this character in the world's UWDDownedRegistry: listed while downed and alive. */
	void UpdateDownedRegistration(bool bInPlay = true);

	/** Owning client sets these and tells the server, which passes them on to everyone else. */
	void SetAiming(bool bNewAiming);
	void SetLean(int8 NewLean);

	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool bNewAiming);

	UFUNCTION(Server, Reliable)
	void ServerSetLean(int8 NewLean);

	/**
	 * Places the camera: eases out the crouch height change, and moves and rolls it toward the lean input,
	 * stopping short of walls. Runs on every machine.
	 */
	void UpdateCameraOffset(float DeltaSeconds);

	/** Keeps the eye where it was when crouching moves the capsule; UpdateCameraOffset eases it to the new height. */
	void AbsorbCrouchStep(float CapsuleStep);

	/** Loads the input config on first use; null when none is set up. */
	UWDCharacterInputConfig* LoadInputConfig();

	UFUNCTION()
	void OnRep_SeatAssignment(const FWDSeatAssignment& OldAssignment);

	/** Attaches to or detaches from the seat in SeatAssignment. Runs on every machine. */
	void ApplySeatAssignment(const FWDSeatAssignment& OldAssignment);

	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_Jump();
	void Input_StopJumping();
	void Input_StartSprint();
	void Input_StopSprint();
	void Input_ToggleCrouch();
	void Input_StartFire();
	void Input_StopFire();
	void Input_Reload();
	void Input_CycleWeapon(const FInputActionValue& Value);
	void Input_StartAim();
	void Input_StopAim();
	void Input_Lean(const FInputActionValue& Value);
	void Input_StopLean();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UWDFirstPersonCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<USceneComponent> FirstPersonRig;

	UPROPERTY(VisibleAnywhere, Category = "Animation")
	TObjectPtr<UWDFirstPersonAnimComponent> FirstPersonAnim;

	UPROPERTY(EditDefaultsOnly, Category = "Animation|Third Person")
	TObjectPtr<UAnimSequence> IdleClip;

	/** Forward walk with root motion. Its speed sets the cycle length. */
	UPROPERTY(EditDefaultsOnly, Category = "Animation|Third Person")
	TObjectPtr<UAnimSequence> WalkClip;

	/** Forward run with root motion. */
	UPROPERTY(EditDefaultsOnly, Category = "Animation|Third Person")
	TObjectPtr<UAnimSequence> RunClip;

	UPROPERTY(EditDefaultsOnly, Category = "Animation|Third Person")
	TObjectPtr<UAnimSequence> FallClip;

	/** How far the eye moves sideways at full lean. */
	UPROPERTY(EditDefaultsOnly, Category = "Lean", meta = (ClampMin = "0", Units = "cm"))
	float LeanDistance = 30.f;

	/** View roll at full lean. */
	UPROPERTY(EditDefaultsOnly, Category = "Lean", meta = (ClampMin = "0", Units = "deg"))
	float LeanAngle = 12.f;

	/** Rate the lean moves toward the input. */
	UPROPERTY(EditDefaultsOnly, Category = "Lean", meta = (ClampMin = "0"))
	float LeanSpeed = 8.f;

	/** Rate the eye moves to its new height after crouching or standing up. */
	UPROPERTY(EditDefaultsOnly, Category = "Camera", meta = (ClampMin = "0"))
	float CrouchCameraSpeed = 12.f;

	/** Third-person view of the body after death, until respawn. */
	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<USpringArmComponent> DeathCameraArm;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> DeathCamera;

	/** Speed the ragdoll is pushed away from the killer. */
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	float DeathImpulse = 300.f;

	/** Seconds a downed character lasts before bleeding out. 0 skips the downed state and kills outright. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Downed", meta = (ClampMin = "0", Units = "s"))
	float BleedOutDuration = 30.f;

	/** Landing faster than this hurts: FallDamagePerSpeed per cm/s above it. The default starts at a fall of about 6 m. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Fall", meta = (ClampMin = "0", Units = "cm/s"))
	float FallDamageMinSpeed = 1100.f;

	/** The default kills from full health at about 19 m. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Fall", meta = (ClampMin = "0"))
	float FallDamagePerSpeed = 0.12f;

	/** Seconds a teammate holds interact next to a downed character to revive it. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Downed", meta = (ClampMin = "0", Units = "s"))
	float ReviveDuration = 5.f;

	/** Health a revived character comes back with. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Downed", meta = (ClampMin = "1"))
	float ReviveHealth = 30.f;

	/** How close a teammate has to be to start a revive, and to stay while it runs. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Downed", meta = (ClampMin = "0", Units = "cm"))
	float ReviveRange = 200.f;

	/** Bullet and melee damage scale by the body part hit. A bone not listed takes its nearest listed parent's. */
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	TMap<FName, float> BoneDamageMultipliers;

	/** Forearms and hands seen only by the owner. Their anim instance keeps the hands on the held weapon. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> FirstPersonMesh;

	/** The shirt's sleeves over the first-person upper arms, posed by FirstPersonMesh. */
	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<USkeletalMeshComponent> FirstPersonSleeves;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Equipment")
	TObjectPtr<UWDEquipmentComponent> Equipment;

	/** Abilities granted on first possession. They live on the PlayerState and act on whichever character is the avatar. */
	UPROPERTY(EditDefaultsOnly, Category = "Abilities")
	TArray<TSubclassOf<UGameplayAbility>> DefaultAbilities;

	/** Overrides the project's character input (UWDInputSettings::CharacterInput) when set. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TSoftObjectPtr<UWDCharacterInputConfig> InputConfig;

	/** InputConfig once loaded by a locally controlled character. */
	UPROPERTY(Transient)
	TObjectPtr<UWDCharacterInputConfig> LoadedInputConfig;

	UPROPERTY(ReplicatedUsing = OnRep_SeatAssignment)
	FWDSeatAssignment SeatAssignment;

	UPROPERTY(ReplicatedUsing = OnRep_DeathState)
	FWDDeathState DeathState;

	UPROPERTY(ReplicatedUsing = OnRep_DownedState)
	FWDDownedState DownedState;

	/** Owner only, for the revive progress on its HUD. */
	UPROPERTY(ReplicatedUsing = OnRep_ReviveTarget)
	TObjectPtr<AWDCharacter> ReviveTarget;

	UPROPERTY(Replicated)
	bool bWantsToAim = false;

	/** -1, 0 or 1. Replicated because the server traces shots' line of sight from the leaned eye. */
	UPROPERTY(Replicated)
	int8 LeanInput = 0;

private:
	/** Server: who downed this character, credited if it bleeds out or gives up. */
	TWeakObjectPtr<AActor> DownedInstigator;
	TWeakObjectPtr<AActor> DownedCauser;
	/** Server: the teammate reviving this character. */
	TWeakObjectPtr<AWDCharacter> Reviver;
	FTimerHandle BleedOutTimer;
	FTimerHandle ReviveTimer;
	/** Server: bleed-out seconds left while a revive has it paused. */
	float PausedBleedOutRemaining = 0.f;

	TWeakObjectPtr<UWDAttributeSet> BoundHealthSet;
	TWeakObjectPtr<UAbilitySystemComponent> StaminaAbilitySystem;
	FDelegateHandle StaminaChangedHandle;
	FActiveGameplayEffectHandle StaminaEffectHandle;
	bool bStaminaDrainActive = false;
	bool bWantsToFire = false;
	float LeanAmount = 0.f;
	FVector CameraBaseLocation = FVector::ZeroVector;
	/** Height the camera is still off its place after the capsule moved for a crouch, easing to 0. */
	float CrouchCameraOffset = 0.f;
};
