// Copyright Epic Games, Inc. All Rights Reserved.

#include "Comms/WDPingTypes.h"
#include "Character/WDCharacter.h"
#include "Game/WDBomb.h"

namespace WDPing
{
	// Above the marked spot or the top of the target, so the marker does not sink into it
	constexpr float MarkerLift = 40.f;
}

bool FWDPing::GetShownLocation(FVector& OutLocation) const
{
	const AActor* Marked = Target.Get();
	if (!Marked)
	{
		OutLocation = Location + FVector(0.f, 0.f, WDPing::MarkerLift);
		return true;
	}
	if (const AWDCharacter* Character = Cast<AWDCharacter>(Marked); Character && Character->IsDead())
	{
		return false;
	}
	// Picked up: the mark would give its carrier away
	if (const AWDBomb* Bomb = Cast<AWDBomb>(Marked); Bomb && Bomb->GetCarrier())
	{
		return false;
	}
	FVector Origin;
	FVector Extent;
	Marked->GetActorBounds(true, Origin, Extent);
	OutLocation = FVector(Origin.X, Origin.Y, Origin.Z + Extent.Z + WDPing::MarkerLift);
	return true;
}
