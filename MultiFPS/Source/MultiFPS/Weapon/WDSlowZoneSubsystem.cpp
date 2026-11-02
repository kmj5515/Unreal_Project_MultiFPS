// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDSlowZoneSubsystem.h"
#include "Weapon/WDSlowZone.h"

void UWDSlowZoneSubsystem::Register(AWDSlowZone* Zone)
{
	Zones.AddUnique(Zone);
}

void UWDSlowZoneSubsystem::Unregister(AWDSlowZone* Zone)
{
	Zones.Remove(Zone);
}

const AWDSlowZone* UWDSlowZoneSubsystem::FindStrongest(const FVector& Location, FGenericTeamId Team) const
{
	const AWDSlowZone* Strongest = nullptr;
	for (const TWeakObjectPtr<AWDSlowZone>& Zone : Zones)
	{
		if (Zone.IsValid() && Zone->Affects(Location, Team) && (!Strongest || Zone->MoveSpeedScale < Strongest->MoveSpeedScale))
		{
			Strongest = Zone.Get();
		}
	}
	return Strongest;
}
