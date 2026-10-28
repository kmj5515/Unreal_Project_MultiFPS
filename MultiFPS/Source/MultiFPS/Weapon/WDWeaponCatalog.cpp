// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponCatalog.h"
#include "Weapon/WDWeapon.h"

const FWDWeaponShopItem* UWDWeaponCatalog::FindItem(TSubclassOf<AWDWeapon> WeaponClass) const
{
	return WeaponClass ? Items.FindByPredicate([WeaponClass](const FWDWeaponShopItem& Item) { return Item.WeaponClass == WeaponClass; }) : nullptr;
}
