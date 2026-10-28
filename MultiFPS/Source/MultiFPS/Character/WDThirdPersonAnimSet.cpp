// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDThirdPersonAnimSet.h"
#include "Animation/AnimSequence.h"

namespace WDThirdPersonAnimSet
{
	// Assumed for a clip without root motion
	constexpr float DefaultWalkSpeed = 160.f;
	constexpr float DefaultRunSpeed = 400.f;
	constexpr float DefaultCrouchSpeed = 150.f;

	/** Speed and distance per cycle of a clip, from the root's travel over the whole clip. */
	void Measure(const UAnimSequence* Clip, float DefaultSpeed, float& OutSpeed, float& OutCycleLength)
	{
		OutSpeed = DefaultSpeed;
		OutCycleLength = 0.f;
		const float Length = Clip ? Clip->GetPlayLength() : 0.f;
		if (Length <= KINDA_SMALL_NUMBER)
		{
			return;
		}

		const float Travel = Clip->ExtractRootMotionFromRange(0.0, Length, FAnimExtractContext()).GetTranslation().Size2D();
		if (Travel > 1.f)
		{
			OutSpeed = Travel / Length;
		}
		OutCycleLength = OutSpeed * Length;
	}
}

void UWDThirdPersonAnimSet::CacheCycleLengths() const
{
	if (bCycleLengthsCached)
	{
		return;
	}
	bCycleLengthsCached = true;

	float CrouchSpeed = 0.f;
	WDThirdPersonAnimSet::Measure(Walk.Forward, WDThirdPersonAnimSet::DefaultWalkSpeed, WalkSpeed, WalkCycleLength);
	WDThirdPersonAnimSet::Measure(Run.Forward, WDThirdPersonAnimSet::DefaultRunSpeed, RunSpeed, RunCycleLength);
	WDThirdPersonAnimSet::Measure(CrouchWalk.Forward, WDThirdPersonAnimSet::DefaultCrouchSpeed, CrouchSpeed, CrouchCycleLength);
	RunSpeed = FMath::Max(RunSpeed, WalkSpeed + 1.f);
}
