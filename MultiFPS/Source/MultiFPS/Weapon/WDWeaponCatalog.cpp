// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDWeaponCatalog.h"
#include "Kismet/GameplayStatics.h"
#include "Weapon/WDWeapon.h"

namespace WDLoadoutSave
{
	const TCHAR* SlotName = TEXT("Loadouts");
	constexpr int32 UserIndex = 0;
}

const FWDWeaponShopItem* UWDWeaponCatalog::FindItem(TSubclassOf<AWDWeapon> WeaponClass) const
{
	return WeaponClass ? Items.FindByPredicate([WeaponClass](const FWDWeaponShopItem& Item) { return Item.WeaponClass == WeaponClass; }) : nullptr;
}

int32 UWDWeaponCatalog::GetLoadoutPrice(TConstArrayView<TSubclassOf<AWDWeapon>> Weapons) const
{
	int32 Price = 0;
	TArray<EWDWeaponSlot, TInlineAllocator<4>> UsedSlots;
	for (const TSubclassOf<AWDWeapon>& WeaponClass : Weapons)
	{
		const FWDWeaponShopItem* Item = FindItem(WeaponClass);
		if (!Item)
		{
			return INDEX_NONE;
		}
		const EWDWeaponSlot Slot = GetDefault<AWDWeapon>(WeaponClass)->Slot;
		if (UsedSlots.Contains(Slot))
		{
			return INDEX_NONE;
		}
		UsedSlots.Add(Slot);
		Price += Item->Price;
	}
	return Price;
}

bool UWDWeaponCatalog::AreUnlocked(TConstArrayView<TSubclassOf<AWDWeapon>> Weapons, int32 Level) const
{
	for (const TSubclassOf<AWDWeapon>& WeaponClass : Weapons)
	{
		const FWDWeaponShopItem* Item = FindItem(WeaponClass);
		if (!Item || Item->UnlockLevel > Level)
		{
			return false;
		}
	}
	return true;
}

UWDLoadoutSaveGame* UWDLoadoutSaveGame::Load()
{
	UWDLoadoutSaveGame* SaveGame = Cast<UWDLoadoutSaveGame>(UGameplayStatics::LoadGameFromSlot(WDLoadoutSave::SlotName, WDLoadoutSave::UserIndex));
	if (!SaveGame)
	{
		SaveGame = Cast<UWDLoadoutSaveGame>(UGameplayStatics::CreateSaveGameObject(StaticClass()));
	}
	SaveGame->Presets.SetNum(NumPresets);
	return SaveGame;
}

void UWDLoadoutSaveGame::Save()
{
	UGameplayStatics::SaveGameToSlot(this, WDLoadoutSave::SlotName, WDLoadoutSave::UserIndex);
}

FWDSavedLoadout UWDLoadoutSaveGame::ToSaved(TConstArrayView<TSubclassOf<AWDWeapon>> Weapons)
{
	FWDSavedLoadout Saved;
	for (const TSubclassOf<AWDWeapon>& WeaponClass : Weapons)
	{
		if (WeaponClass)
		{
			Saved.Weapons.Add(WeaponClass.Get());
		}
	}
	return Saved;
}

TArray<TSubclassOf<AWDWeapon>> UWDLoadoutSaveGame::FromSaved(const FWDSavedLoadout& Saved)
{
	TArray<TSubclassOf<AWDWeapon>> Weapons;
	for (const TSoftClassPtr<AWDWeapon>& WeaponClass : Saved.Weapons)
	{
		if (UClass* Loaded = WeaponClass.LoadSynchronous())
		{
			Weapons.Add(Loaded);
		}
	}
	return Weapons;
}
