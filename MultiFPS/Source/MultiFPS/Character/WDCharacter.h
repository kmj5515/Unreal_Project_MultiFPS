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
class AWDDeviceWeapon;
class AWDGameState;
class AWDPlayerState;
struct FGameplayEffectContextHandle;
class UGameplayAbility;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UWDAttributeSet;
class UWDCharacterInputConfig;
class UWDCharacterMovementComponent;
class UWDEquipmentComponent;
class UWDFirstPersonAnimComponent;
class UWDFootstepComponent;
class UWDFirstPersonCameraComponent;
struct FInputActionValue;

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
	UWDFootstepComponent* GetFootsteps() const { return Footsteps; }

	/** The character died. Fires on every machine. */
	FWDOnCharacterStateChanged OnDied;

	/** Alive, not held in place, and past the buy phase. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool CanUseWeapons() const;

	/** Kept still with weapons down while planting or defusing the bomb. */
	bool IsHeldInPlace() const;

	/** Pulls the trigger: fires, or reloads an empty magazine. Automatic weapons keep firing until StopFiring. */
	void StartFiring();
	void StopFiring();

	/** Reloads the held weapon if it can. */
	void Reload();

	/** Uses a device with bUseAtOnce without taking it out. Locally controlled; false when it cannot be used now. */
	bool UseDeviceAtOnce(const AWDDeviceWeapon& Device);

	/** The round's bomb is out in this character's hands. */
	bool IsHoldingBomb() const;

	/** The ground where something this character drops lands: a little ahead (bInFront), short of walls, or at the feet. */
	FVector FindDropSpot(bool bInFront) const;

	/** Where shots go: the first-person camera's forward for players, the control rotation for bots, which have no view. */
	FVector GetAimDirection() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const { return DeathState.bIsDead; }

	/** Server: shows the soldier on its enemies' minimaps for Duration seconds, as a scan does. */
	void Reveal(float Duration);
	/** Whether a scan shows the soldier to its enemies now. */
	bool IsRevealed() const;

	/** Server: the players who have hurt this soldier, other than its own, for assists. */
	const TArray<TWeakObjectPtr<AWDPlayerState>>& GetAttackers() const { return Attackers; }

	/** Aim input is held and nothing (death, the bomb) prevents aiming. */
	UFUNCTION(BlueprintPure, Category = "Combat")
	bool IsAiming() const;

	/**
	 * Damage scale for a hit on Bone of the body: HeadshotMultiplier on the head or below it, else BoneDamageMultipliers of
	 * the bone or its nearest listed parent, else 1.
	 */
	float GetBoneDamageMultiplier(FName Bone, float HeadshotMultiplier) const;
	/** Whether a hit on Bone is a headshot: HeadBone or below it. */
	bool IsHeadBone(FName Bone) const;

	/** Server: whether the last hit that hurt the soldier was a headshot, for the killfeed. */
	bool WasLastHitHeadshot() const { return bLastHitHeadshot; }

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

	/** Server: listens for the PlayerState's health reaching 0 while this pawn is its avatar. */
	void BindHealthSet(UWDAttributeSet* HealthSet);
	void UnbindHealthSet();
	void HandleOutOfHealth(AActor* DamageInstigator, AActor* DamageCauser);
	/** Server: tells the victim where the damage came from and the attacker that it landed. */
	void HandleDamaged(AActor* DamageInstigator, AActor* DamageCauser, float Damage);
	/** Server: notes whether the hit was a headshot. */
	void HandleDamageReceived(const FGameplayEffectContextHandle& Context, float Damage);

	UFUNCTION()
	void OnRep_DeathState();

	/** Stops the character and turns its body into a ragdoll. Runs on every machine. */
	void ApplyDeath();

	/** Server: kills the character for good and tells the game mode. */
	void Die(AActor* DamageInstigator, AActor* DamageCauser);

	/** Owning client sets this and tells the server, which passes it on to everyone else. */
	void SetAiming(bool bNewAiming);

	UFUNCTION(Server, Reliable)
	void ServerSetAiming(bool bNewAiming);

	/** Places the camera, easing out the crouch height change. Runs on every machine. */
	void UpdateCameraOffset(float DeltaSeconds);

	/** Keeps the eye where it was when crouching moves the capsule; UpdateCameraOffset eases it to the new height. */
	void AbsorbCrouchStep(float CapsuleStep);

	/** Loads the input config on first use; null when none is set up. */
	UWDCharacterInputConfig* LoadInputConfig();

	void Input_Move(const FInputActionValue& Value);
	void Input_Look(const FInputActionValue& Value);
	void Input_Jump();
	void Input_StopJumping();
	/** Walks slowly and silently while the key is held. */
	void Input_StartWalk();
	void Input_StopWalk();
	/** Crouches while the key is held. */
	void Input_StartCrouch();
	void Input_StopCrouch();
	void Input_StartFire();
	void Input_StopFire();
	void Input_Reload();
	void Input_CycleWeapon(const FInputActionValue& Value);
	void Input_StartAim();
	void Input_StopAim();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UWDFirstPersonCameraComponent> FirstPersonCamera;

	UPROPERTY(VisibleAnywhere, Category = "Mesh")
	TObjectPtr<USceneComponent> FirstPersonRig;

	UPROPERTY(VisibleAnywhere, Category = "Animation")
	TObjectPtr<UWDFirstPersonAnimComponent> FirstPersonAnim;

	UPROPERTY(VisibleAnywhere, Category = "Audio")
	TObjectPtr<UWDFootstepComponent> Footsteps;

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

	/**
	 * Drawn over the body of living enemies of the local player, so they stand out from teammates. Its Color
	 * parameter takes the enemy colour from the settings unless that is the first one, the material's own.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Team")
	TObjectPtr<UMaterialInterface> EnemyHighlightMaterial;

	/** EnemyHighlightMaterial in another colour; made when first needed. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> EnemyHighlightInstance;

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

	/** Landing faster than this hurts: FallDamagePerSpeed per cm/s above it. The default starts at a fall of about 6 m. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Fall", meta = (ClampMin = "0", Units = "cm/s"))
	float FallDamageMinSpeed = 1100.f;

	/** The default kills from full health at about 19 m. */
	UPROPERTY(EditDefaultsOnly, Category = "Health|Fall", meta = (ClampMin = "0"))
	float FallDamagePerSpeed = 0.12f;

	/** Hits on this bone or below it are headshots, scaled by the weapon's AWDWeapon::HeadshotMultiplier. */
	UPROPERTY(EditDefaultsOnly, Category = "Health")
	FName HeadBone = TEXT("head");

	/** Bullet and melee damage scale by the body part hit, below the head. A bone not listed takes its nearest listed parent's. */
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

	UPROPERTY(ReplicatedUsing = OnRep_DeathState)
	FWDDeathState DeathState;

	UPROPERTY(Replicated)
	bool bWantsToAim = false;

	/** Server: the players who have hurt this soldier, other than its own. */
	TArray<TWeakObjectPtr<AWDPlayerState>> Attackers;

	bool bLastHitHeadshot = false;

	/** Server world time (AGameStateBase::GetServerWorldTimeSeconds) a scan shows the soldier until. */
	UPROPERTY(Replicated)
	double RevealedUntil = 0.0;

private:
	/** Puts EnemyHighlightMaterial on the body when the local player sees an enemy in it, and takes it off otherwise. */
	void UpdateTeamHighlight();
	void HandleTeamsChanged(AWDGameState* GameState);

	TWeakObjectPtr<UWDAttributeSet> BoundHealthSet;
	bool bWantsToFire = false;
	/** The trigger went down with the bomb in hand, starting a plant, and has not come up yet. */
	bool bPlantingFromTrigger = false;
	FVector CameraBaseLocation = FVector::ZeroVector;
	/** Height the camera is still off its place after the capsule moved for a crouch, easing to 0. */
	float CrouchCameraOffset = 0.f;
};
