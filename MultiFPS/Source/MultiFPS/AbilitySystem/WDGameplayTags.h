// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

namespace WDGameplayTags
{
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Fire);
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Reload);
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Launch);
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Use);

	/** Owned while a reload is in progress; blocks firing. */
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Reloading);
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Blinded);
}
