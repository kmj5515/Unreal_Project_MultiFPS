// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDVehicleShopTypes.h"
#include "Vehicle/WDVehiclePawn.h"

FText UWDVehicleCatalog::GetItemDisplayName(int32 ItemIndex) const
{
	const FWDVehicleShopItem* Item = GetItem(ItemIndex);
	if (!Item)
	{
		return FText::GetEmpty();
	}
	if (!Item->DisplayName.IsEmpty() || !Item->VehicleClass)
	{
		return Item->DisplayName;
	}
	return GetDefault<AWDVehiclePawn>(Item->VehicleClass)->GetVehicleDisplayName();
}
