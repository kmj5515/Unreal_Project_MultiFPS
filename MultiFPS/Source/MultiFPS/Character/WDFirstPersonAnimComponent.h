// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "WDFirstPersonAnimComponent.generated.h"

class AWDCharacter;
class AWDWeapon;

/** Damped spring pulling Value back to zero. Used for kicks that settle on their own (recoil, landing). */
struct FWDSpringVector
{
	FVector Value = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;

	void Update(float DeltaTime, float Stiffness, float Damping);
	void Reset() { Value = Velocity = FVector::ZeroVector; }
};

/**
 * Procedural first-person motion. Each frame it places the character's first-person rig (arms and held weapon)
 * relative to the camera and sets the view FOV. No animation assets are used.
 *
 * Layers, summed: breathing, walk bob, look sway, jump and landing, aim, recoil, reload, weapon raise.
 * Runs only for the locally controlled character; nothing here is replicated. Everything is visual except the aim recoil,
 * which turns the control rotation and so where shots go.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDFirstPersonAnimComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDFirstPersonAnimComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** 0 at the hip, 1 fully aimed. */
	float GetAimAlpha() const { return AimAlpha; }

	/** GetAimAlpha started moving after holding still; it moves until it reaches 0 or 1. */
	FSimpleMulticastDelegate OnAimAlphaMoving;

	/** Shakes the view, for a nearby explosion. Strength 1 is a blast at point blank; repeated shakes add up to that. */
	void AddViewShake(float Strength);

	/** Rotations are taken around this point of the rig instead of the eye, roughly where the weapon is held. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person", meta = (Units = "cm"))
	FVector RotationPivot = FVector(30.f, 12.f, -14.f);

	/** Distance in front of the eye the weapon's sight sits when fully aimed. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim", meta = (Units = "cm"))
	float AimSightDistance = 30.f;

	/** How much of the bob, breathing and sway remains while aimed. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float AimMotionScale = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim", meta = (ClampMin = "0", ClampMax = "1"))
	float AimRecoilScale = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Idle", meta = (Units = "cm"))
	float BreathAmplitude = 0.25f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Idle", meta = (Units = "Hz"))
	float BreathFrequency = 0.3f;

	/** Side to side bob at walking speed. Grows a little with speed. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Movement", meta = (Units = "cm"))
	float BobHorizontal = 0.6f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Movement", meta = (Units = "cm"))
	float BobVertical = 0.4f;

	/** Bob cycles per second at walking speed; faster movement bobs faster. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Movement", meta = (Units = "Hz"))
	float BobFrequency = 1.8f;

	/** Weapon lag behind the view, in degrees per degree/s of look speed. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Sway")
	float LookSwayScale = 0.012f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Sway", meta = (Units = "deg"))
	float MaxLookSway = 4.f;

	/** Weapon drop per cm/s of vertical speed while in the air. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Jump")
	float AirborneOffsetScale = 0.004f;

	/** Downward kick speed on landing per cm/s of fall speed. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Jump")
	float LandingKickScale = 0.08f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Reload", meta = (Units = "cm"))
	FVector ReloadOffset = FVector(-4.f, -6.f, -10.f);

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Reload")
	FRotator ReloadRotation = FRotator(15.f, -10.f, -35.f);

	/** Point of the reload, as a fraction of its length, where the new magazine goes in with a jolt. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Reload", meta = (ClampMin = "0", ClampMax = "1"))
	float ReloadInsertTime = 0.6f;

	/** Time to bring a newly selected weapon up from below the view. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Equip", meta = (ClampMin = "0.01", Units = "s"))
	float EquipTime = 0.35f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Equip", meta = (Units = "cm"))
	FVector LoweredOffset = FVector(0.f, 0.f, -25.f);

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Equip")
	FRotator LoweredRotation = FRotator(-40.f, 0.f, 0.f);

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Springs")
	float RecoilStiffness = 250.f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Springs")
	float RecoilDamping = 22.f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Springs")
	float LandingStiffness = 120.f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|Springs")
	float LandingDamping = 14.f;

	/** How quickly each shot's aim kick is applied; higher is snappier. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim Recoil", meta = (ClampMin = "1"))
	float AimRecoilApplySpeed = 30.f;

	/** The aim starts settling back this long after the last shot. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim Recoil", meta = (ClampMin = "0", Units = "s"))
	float AimRecoilRecoveryDelay = 0.15f;

	/** How quickly the raised aim settles back; higher is faster. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|Aim Recoil", meta = (ClampMin = "0"))
	float AimRecoilRecoverySpeed = 6.f;

	/** Largest view turn from a shake at full strength. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|View Shake", meta = (ClampMin = "0", Units = "deg"))
	float MaxViewShake = 6.f;

	UPROPERTY(EditDefaultsOnly, Category = "First Person|View Shake", meta = (ClampMin = "0", Units = "Hz"))
	float ViewShakeFrequency = 18.f;

	/** Shake strength lost per second. */
	UPROPERTY(EditDefaultsOnly, Category = "First Person|View Shake", meta = (ClampMin = "0"))
	float ViewShakeDecay = 0.8f;

private:
	/** Weapon switches, shots and reload progress for the current weapon. */
	void UpdateWeaponEvents(const AWDWeapon* Weapon, bool bReloading, float DeltaTime);
	/** Turns the control rotation by the shots' aim kick, then settles it back. */
	void UpdateAimRecoil(float DeltaTime);
	void UpdateViewShake(float DeltaTime);
	/** Eases toward the sight while aiming; returns the eased blend, 0 at the hip and 1 on the sight. */
	float UpdateAim(const AWDCharacter& OwnerCharacter, const AWDWeapon* Weapon, bool bReloading, float DeltaTime);
	/** Breathing and the walk bob, Scale strong. */
	void AddBreathingAndBob(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FVector& Location, FRotator& Rotation);
	/** The weapon trailing the view as it turns, Scale strong. */
	void AddLookSway(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FRotator& Rotation);
	/** The weapon lagging vertical speed in the air and dipping on landing, Scale strong. */
	void AddJump(const AWDCharacter& OwnerCharacter, float DeltaTime, float Scale, FVector& Location, FRotator& Rotation);

	TWeakObjectPtr<AWDCharacter> Character;

	float BaseFieldOfView = 90.f;
	float Time = 0.f;
	float BobPhase = 0.f;
	/** Bob strength from movement speed, 0 when standing or in the air. */
	float BobWeight = 0.f;
	float AimAlpha = 0.f;
	bool bAimAlphaMoving = false;
	float ReloadWeight = 0.f;
	float EquipAlpha = 1.f;

	FRotator LastControlRotation = FRotator::ZeroRotator;
	FRotator LookSway = FRotator::ZeroRotator;
	float AirborneOffset = 0.f;
	bool bWasFalling = false;
	float LastVerticalSpeed = 0.f;

	/** X back, Y side, Z up in rig space. */
	FWDSpringVector RecoilLocation;
	/** X pitch, Y yaw, Z roll in degrees. */
	FWDSpringVector RecoilRotation;
	FWDSpringVector LandingKick;

	TWeakObjectPtr<const AWDWeapon> LastWeapon;
	double LastFireTime = -1.0;
	bool bWasReloading = false;
	float ReloadElapsed = 0.f;
	bool bReloadInsertDone = false;

	/** Aim kick from shots not yet turned into the control rotation. X pitch, Y yaw. */
	FVector2D PendingAimRecoil = FVector2D::ZeroVector;
	/** Pitch the shots raised the aim by that has not settled back or been pulled down by the player. */
	float RaisedAimPitch = 0.f;
	/** Control pitch after this component last turned it, to tell the player's own look input apart. */
	float LastRecoilControlPitch = 0.f;
	float ViewShakeStrength = 0.f;
};
