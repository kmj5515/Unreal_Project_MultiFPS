// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDThirdPersonAnimSet.h"
#include "Character/WDGait.h"

namespace WDThirdPersonAnimSet
{
	// 루트 모션이 없는 클립에 가정하는 값
	constexpr float DefaultWalkSpeed = 160.f;
	constexpr float DefaultRunSpeed = 400.f;
	constexpr float DefaultCrouchSpeed = 150.f;
}

void UWDThirdPersonAnimSet::CacheCycleLengths() const
{
	if (bCycleLengthsCached)
	{
		return;
	}
	bCycleLengthsCached = true;

	const WDGait::FCycle WalkCycle = WDGait::Measure(Walk.Forward, WDThirdPersonAnimSet::DefaultWalkSpeed);
	const WDGait::FCycle RunCycle = WDGait::Measure(Run.Forward, WDThirdPersonAnimSet::DefaultRunSpeed);
	WalkSpeed = WalkCycle.Speed;
	WalkCycleLength = WalkCycle.Length;
	RunSpeed = FMath::Max(RunCycle.Speed, WalkSpeed + 1.f);
	RunCycleLength = RunCycle.Length;
	CrouchCycleLength = WDGait::Measure(CrouchWalk.Forward, WDThirdPersonAnimSet::DefaultCrouchSpeed).Length;
}
