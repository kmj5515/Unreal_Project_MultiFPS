// Copyright Epic Games, Inc. All Rights Reserved.

#include "Comms/WDPingTypes.h"
#include "Character/WDCharacter.h"
#include "Game/WDBomb.h"

namespace WDPing
{
	// 표시한 지점이나 대상 꼭대기 위에 두어 마커가 파묻히지 않게 한다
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
	// 주워졌다. 표시하면 소지자의 위치가 드러난다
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
