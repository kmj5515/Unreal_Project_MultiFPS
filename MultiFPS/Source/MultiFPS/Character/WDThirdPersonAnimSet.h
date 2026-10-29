// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WDThirdPersonAnimSet.generated.h"

class UAnimSequence;

/** One stepping cycle in each direction relative to where the body faces. */
USTRUCT(BlueprintType)
struct FWDDirectionalClips
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> Forward;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> Backward;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> Left;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Animation")
	TObjectPtr<UAnimSequence> Right;

	bool IsComplete() const { return Forward && Backward && Left && Right; }
};

/**
 * How other players see the body move while holding a kind of weapon. Each weapon names a set; weapons without one
 * are held with a posed grip over the character's unarmed clips (UWDCharacterAnimInstance).
 *
 * The stepping clips carry root motion: the forward clip's speed sets how far one cycle travels, so the feet keep
 * pace with the character at any speed. The aim, reload and equip clips play over the upper body.
 */
UCLASS(BlueprintType)
class MULTIFPS_API UWDThirdPersonAnimSet : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand")
	TObjectPtr<UAnimSequence> Idle;

	/** The upper body takes this pose while aiming down the sight. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand")
	TObjectPtr<UAnimSequence> AimIdle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand")
	FWDDirectionalClips Walk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Stand")
	FWDDirectionalClips Run;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crouch")
	TObjectPtr<UAnimSequence> CrouchIdle;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Crouch")
	FWDDirectionalClips CrouchWalk;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Air")
	TObjectPtr<UAnimSequence> Fall;

	/** Each shot. A mesh-space additive clip adds its kick to the current pose; any other plays over the upper body. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	TObjectPtr<UAnimSequence> Fire;

	/** The fire clip moves the hands itself, as a swing or a throw does: while it plays the weapon follows the clip, not the view. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	bool bFireMovesHands = false;

	/** Stretched to the weapon's reload time. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	TObjectPtr<UAnimSequence> Reload;

	/** Bringing the weapon out. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Actions")
	TObjectPtr<UAnimSequence> Equip;

	/**
	 * Moves the held weapon this far from where the clips put the right hand: forward along the aim, right, up. The
	 * clips were made on a slimmer body, so without it the arms sink into a bulky chest. The arms reach after it.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Hold", meta = (Units = "cm"))
	FVector HoldOffset = FVector(10.f, 3.f, 0.f);

	/** True when there is a clip for standing, walking and running, which the rest falls back on. */
	bool CanAnimate() const { return Idle && Walk.IsComplete() && Run.IsComplete(); }
	bool CanCrouch() const { return CrouchIdle && CrouchWalk.IsComplete(); }

	/** Distance one cycle of a gait's forward clip travels, from its root motion. Game thread only. */
	float GetWalkCycleLength() const { CacheCycleLengths(); return WalkCycleLength; }
	float GetRunCycleLength() const { CacheCycleLengths(); return RunCycleLength; }
	float GetCrouchCycleLength() const { CacheCycleLengths(); return CrouchCycleLength; }
	/** Speed of a gait's forward clip. */
	float GetWalkSpeed() const { CacheCycleLengths(); return WalkSpeed; }
	float GetRunSpeed() const { CacheCycleLengths(); return RunSpeed; }

private:
	void CacheCycleLengths() const;

	mutable bool bCycleLengthsCached = false;
	mutable float WalkCycleLength = 0.f;
	mutable float RunCycleLength = 0.f;
	mutable float CrouchCycleLength = 0.f;
	mutable float WalkSpeed = 0.f;
	mutable float RunSpeed = 0.f;
};
