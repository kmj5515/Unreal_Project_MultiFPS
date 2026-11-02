// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

namespace WDGameplayTags
{
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Fire);
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Reload);
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Launch);
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Weapon_Use);

	/** 재장전 중에 갖고 있으며 발사를 막는다. */
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Reloading);
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Blinded);
	/** 시간에 걸친 회복(UWDGameplayEffect_Heal)을 받는 중. */
	MULTIFPS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Healing);
}
