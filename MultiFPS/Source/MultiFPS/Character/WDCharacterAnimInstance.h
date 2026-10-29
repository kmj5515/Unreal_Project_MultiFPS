// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "WDCharacterAnimInstance.generated.h"

class UAnimSequence;
class UWDCharacterAnimInstance;
class UWDThirdPersonAnimSet;
struct FWDDirectionalClips;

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
	float TimeSinceEquip = BIG_NUMBER;
	float ReloadTime = 1.f;

	/** The weapon's clips; without them the grip is posed from Location and TorsoYaw. */
	const UWDThirdPersonAnimSet* AnimSet = nullptr;
	// Measured from AnimSet's clips on the game thread
	float WalkSpeed = 0.f;
	float RunSpeed = 0.f;
	float WalkCycleLength = 0.f;
	float RunCycleLength = 0.f;
	float CrouchCycleLength = 0.f;
	/** Forward along the aim, right, up. */
	FVector HoldOffset = FVector::ZeroVector;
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
	/** Lowers the hips by the crouch and bends the legs to keep the feet in place; returns how far the hips went down. */
	float CrouchLegs(FCSPose<FCompactPose>& Pose) const;
	/** Turns the chest from the legs to the view and pitches it and the head with the aim. */
	void TurnSpine(FCSPose<FCompactPose>& Pose) const;
	/** Holds the weapon along the view and puts the hands on it, with the hips CrouchDrop down. */
	void PlaceHandsOnWeapon(FCSPose<FCompactPose>& Pose, float CrouchDrop) const;

	/** The weapon's stepping, crouching and falling clips, blended by speed and direction. */
	void EvaluateArmedLocomotion(FPoseContext& Output) const;
	/** Blends the four clips by the direction of travel, all at Phase through their cycle. */
	void SampleDirectional(const FWDDirectionalClips& Clips, float Phase, FPoseContext& Output) const;
	/** Aiming, equipping, reloading and firing over the upper body. Returns how far an action has taken the hands. */
	float ApplyArmedActions(FPoseContext& Output) const;
	/** Aim pitch, the weapon turned along the view and the left hand on it, fading out while ActionAlpha has the hands. */
	void ApplyArmedPose(FPoseContext& Output, float ActionAlpha) const;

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
	/** 1 stepping forward, -1 stepping backward. */
	float StrideDirection = 1.f;
	FVector HoldLocation = FVector::ZeroVector;
	/** Direction of travel relative to the body, forward and right; kept while standing still. */
	FVector2D MoveDirection = FVector2D(1.f, 0.f);
};

/**
 * Third-person body animation without an anim graph. The stepping clips are blended by speed and played at the
 * rate the character moves. A weapon with a UWDThirdPersonAnimSet moves the body with its clips, stepping in the
 * direction of travel; otherwise turning, crouching, aiming and holding the weapon are posed in code.
 */
UCLASS(Transient, NotBlueprintable)
class MULTIFPS_API UWDCharacterAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	friend struct FWDCharacterAnimInstanceProxy;
};
