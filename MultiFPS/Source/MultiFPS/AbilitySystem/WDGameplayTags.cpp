// Copyright Epic Games, Inc. All Rights Reserved.

#include "AbilitySystem/WDGameplayTags.h"

namespace WDGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Weapon_Fire, "Ability.Weapon.Fire", "Fires the equipped weapon once.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Weapon_Reload, "Ability.Weapon.Reload", "Reloads the equipped weapon.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Weapon_Launch, "Ability.Weapon.Launch", "Throws or launches a projectile of the held weapon.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Reloading, "State.Reloading", "A reload is in progress.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Blinded, "State.Blinded", "Blinded by a flash: bots pick no targets.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Vehicle_Pad_Ground, "Vehicle.Pad.Ground", "Parking spot for ground vehicles.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Vehicle_Pad_Helipad, "Vehicle.Pad.Helipad", "Helipad for helicopters.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Vehicle_Pad_Runway, "Vehicle.Pad.Runway", "Runway start for fixed-wing aircraft.");
}
