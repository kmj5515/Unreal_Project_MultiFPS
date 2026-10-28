// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "WDFirstPersonArmsAnimInstance.generated.h"

/** Worker-thread side of UWDFirstPersonArmsAnimInstance. Puts the hands on the held weapon. */
struct FWDFirstPersonArmsAnimInstanceProxy : public FAnimInstanceProxy
{
	FWDFirstPersonArmsAnimInstanceProxy() = default;
	explicit FWDFirstPersonArmsAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual void PreUpdate(UAnimInstance* InAnimInstance, float DeltaSeconds) override;
	virtual bool Evaluate(FPoseContext& Output) override;

private:
	// Game-thread state copied in PreUpdate
	bool bHasWeapon = false;
	bool bTwoHanded = false;
	/** The weapon's first-person mesh in the arms' component space. */
	FTransform Weapon = FTransform::Identity;
	/** Where the left hand grips, in weapon mesh space. */
	FVector LeftHandGrip = FVector::ZeroVector;
	FTransform WeaponSocket = FTransform::Identity;
};

/**
 * First-person arms without an anim graph. The arms hang off the first-person rig with the weapon, so the rig's sway
 * and recoil move both; this only bends the arms so the hands stay on the grip.
 */
UCLASS(Transient, NotBlueprintable)
class MULTIFPS_API UWDFirstPersonArmsAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};
