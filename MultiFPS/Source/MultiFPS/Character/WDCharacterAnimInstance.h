// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "WDCharacterAnimInstance.generated.h"

class UAnimSequence;
class UWDCharacterAnimInstance;

/** How the held weapon is carried, copied from the weapon each frame. */
struct FWDThirdPersonHold
{
	bool bHasWeapon = false;
	bool bTwoHanded = false;
	/** Weapon grip relative to the feet: forward, right, up. */
	FVector Location = FVector::ZeroVector;
	/** Where the left hand grips, in weapon mesh space. */
	FVector LeftHandGrip = FVector::ZeroVector;
	/** The torso turns this far right so the left hand reaches a long weapon. */
	float TorsoYaw = 0.f;
	/** Seconds since the weapon last fired and reloaded here, or a large number. */
	float TimeSinceFire = BIG_NUMBER;
	float TimeSinceReload = BIG_NUMBER;
	float ReloadTime = 1.f;
};

/** Worker-thread side of UWDCharacterAnimInstance. Blends the locomotion clips and poses the body procedurally. */
struct FWDCharacterAnimInstanceProxy : public FAnimInstanceProxy
{
	FWDCharacterAnimInstanceProxy() = default;
	explicit FWDCharacterAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual void Update(float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	/** Puts the stepping clips and the fall loop into Output, with the root left at the origin. */
	void EvaluateLocomotion(FPoseContext& Output) const;
	/** Crouch, body turn, aim pitch and the hands on the weapon, in component space. */
	void ApplyProceduralPose(FPoseContext& Output) const;

	// Clips, copied from the character
	const UAnimSequence* IdleClip = nullptr;
	const UAnimSequence* WalkClip = nullptr;
	const UAnimSequence* RunClip = nullptr;
	const UAnimSequence* FallClip = nullptr;

	// Game-thread state copied in PreUpdate
	FVector LocalVelocity = FVector::ZeroVector;
	bool bFalling = false;
	bool bCrouched = false;
	bool bAiming = false;
	bool bDead = false;
	bool bSeated = false;
	float TargetAimPitch = 0.f;
	FWDThirdPersonHold Hold;
	FTransform WeaponSocket = FTransform::Identity;

	// Smoothed state advanced in Update
	float IdleTime = 0.f;
	float FallTime = 0.f;
	/** 0 to 1 through one walk or run cycle. */
	float StridePhase = 0.f;
	float Speed = 0.f;
	float LegYaw = 0.f;
	float FallAlpha = 0.f;
	float CrouchAlpha = 0.f;
	float AimAlpha = 0.f;
	float AimPitch = 0.f;
	float TorsoYaw = 0.f;
	float SeatAlpha = 0.f;
	/** 1 stepping forward, -1 stepping backward. */
	float StrideDirection = 1.f;
	FVector HoldLocation = FVector::ZeroVector;
};

/**
 * Third-person body animation without an anim graph. The stepping clips are blended by speed and played at the
 * rate the character moves; turning, crouching, aiming and holding the weapon are posed in code.
 */
UCLASS(Transient, NotBlueprintable)
class MULTIFPS_API UWDCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	friend struct FWDCharacterAnimInstanceProxy;
};
