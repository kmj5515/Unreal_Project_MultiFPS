// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDKillfeedEntry.h"

#define LOCTEXT_NAMESPACE "WDKillfeed"

FText FWDKillfeedEntry::GetCauseText() const
{
	switch (Cause)
	{
	case EWDDeathCause::Weapon:
		return WeaponName;
	case EWDDeathCause::VehicleExplosion:
		return LOCTEXT("VehicleExplosion", "Vehicle Explosion");
	default:
		return LOCTEXT("Unknown", "Unknown");
	}
}

#undef LOCTEXT_NAMESPACE
