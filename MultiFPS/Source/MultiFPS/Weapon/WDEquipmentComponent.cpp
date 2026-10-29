// Copyright Epic Games, Inc. All Rights Reserved.

#include "Weapon/WDEquipmentComponent.h"
#include "AbilitySystem/WDGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Weapon/WDDeviceWeapon.h"
#include "Weapon/WDLoadout.h"
#include "Weapon/WDWeapon.h"
#include "MultiFPS.h"

UWDEquipmentComponent::UWDEquipmentComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWDEquipmentComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);

	DOREPLIFETIME(UWDEquipmentComponent, Weapons);
	DOREPLIFETIME(UWDEquipmentComponent, CurrentWeapon);
}

void UWDEquipmentComponent::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwner()->HasAuthority())
	{
		Weapons.SetNum(static_cast<int32>(EWDWeaponSlot::MAX));
	}
}

void UWDEquipmentComponent::GiveLoadout(const UWDLoadout* Loadout)
{
	GiveWeapons(Loadout ? TConstArrayView<TSubclassOf<AWDWeapon>>(Loadout->Weapons) : TConstArrayView<TSubclassOf<AWDWeapon>>());
}

void UWDEquipmentComponent::GiveWeapons(TConstArrayView<TSubclassOf<AWDWeapon>> WeaponClasses)
{
	AWDCharacter* Character = GetCharacter();
	if (!Character || !Character->HasAuthority())
	{
		return;
	}

	SetCurrentWeapon(nullptr);
	PreviousWeapon.Reset();
	for (AWDWeapon* OldWeapon : Weapons)
	{
		if (OldWeapon)
		{
			OldWeapon->Destroy();
		}
	}
	Weapons.Reset();
	Weapons.SetNum(static_cast<int32>(EWDWeaponSlot::MAX));

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Character;
	SpawnParams.Instigator = Character;
	for (const TSubclassOf<AWDWeapon>& WeaponClass : WeaponClasses)
	{
		if (!WeaponClass)
		{
			continue;
		}

		const int32 Slot = static_cast<int32>(WeaponClass->GetDefaultObject<AWDWeapon>()->Slot);
		if (Weapons[Slot])
		{
			UE_LOGF(LogMultiFPS, Warning, "%ls: %ls not given, its slot already holds %ls", *GetName(), *WeaponClass->GetName(), *Weapons[Slot]->GetName());
			continue;
		}

		if (AWDWeapon* Weapon = GetWorld()->SpawnActor<AWDWeapon>(WeaponClass, SpawnParams))
		{
			Weapon->AttachToCharacter(Character);
			Weapon->SetEquipped(false);
			Weapons[Slot] = Weapon;
		}
	}

	EquipPreviousWeapon();
	OnWeaponsChanged.Broadcast();
}

AWDWeapon* UWDEquipmentComponent::GiveWeapon(TSubclassOf<AWDWeapon> WeaponClass, bool bEquip)
{
	AWDCharacter* Character = GetCharacter();
	if (!WeaponClass || !Character || !Character->HasAuthority())
	{
		return nullptr;
	}

	Weapons.SetNum(static_cast<int32>(EWDWeaponSlot::MAX));
	const int32 Slot = static_cast<int32>(WeaponClass->GetDefaultObject<AWDWeapon>()->Slot);
	ClearSlot(Slot);

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Character;
	SpawnParams.Instigator = Character;
	AWDWeapon* Weapon = GetWorld()->SpawnActor<AWDWeapon>(WeaponClass, SpawnParams);
	if (Weapon)
	{
		Weapon->AttachToCharacter(Character);
		Weapon->SetEquipped(false);
		Weapons[Slot] = Weapon;
		if (bEquip)
		{
			EquipSlot(Slot);
		}
	}
	if (!CurrentWeapon)
	{
		EquipPreviousWeapon();
	}
	OnWeaponsChanged.Broadcast();
	return Weapon;
}

void UWDEquipmentComponent::RemoveWeapon(EWDWeaponSlot Slot)
{
	if (!GetOwner()->HasAuthority())
	{
		return;
	}
	ClearSlot(static_cast<int32>(Slot));
	if (!CurrentWeapon)
	{
		EquipPreviousWeapon();
	}
	OnWeaponsChanged.Broadcast();
}

AWDWeapon* UWDEquipmentComponent::GetWeapon(EWDWeaponSlot Slot) const
{
	const int32 Index = static_cast<int32>(Slot);
	return Weapons.IsValidIndex(Index) ? Weapons[Index].Get() : nullptr;
}

void UWDEquipmentComponent::ClearSlot(int32 Slot)
{
	AWDWeapon* Weapon = Weapons.IsValidIndex(Slot) ? Weapons[Slot].Get() : nullptr;
	if (!Weapon)
	{
		return;
	}
	if (Weapon == CurrentWeapon)
	{
		SetCurrentWeapon(nullptr);
	}
	if (PreviousWeapon == Weapon)
	{
		PreviousWeapon.Reset();
	}
	Weapons[Slot] = nullptr;
	Weapon->Destroy();
}

void UWDEquipmentComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GetOwner()->HasAuthority())
	{
		for (AWDWeapon* Weapon : Weapons)
		{
			if (Weapon)
			{
				Weapon->Destroy();
			}
		}
		Weapons.Reset();
	}

	Super::EndPlay(EndPlayReason);
}

void UWDEquipmentComponent::EquipSlot(int32 Slot)
{
	const AWDCharacter* Character = Cast<AWDCharacter>(GetOwner());
	if (Character && Character->IsDead())
	{
		return;
	}

	if (!CanEquip(Slot))
	{
		return;
	}

	SetCurrentWeapon(Weapons[Slot]);

	if (!GetOwner()->HasAuthority())
	{
		ServerEquipSlot(Slot);
	}
}

void UWDEquipmentComponent::CycleWeapon(int32 Direction)
{
	// Only the arms: the bomb and the abilities have keys of their own
	const int32 NumSlots = FMath::Min(Weapons.Num(), static_cast<int32>(EWDWeaponSlot::Melee) + 1);
	const int32 HeldSlot = Weapons.IndexOfByKey(CurrentWeapon);
	const int32 CurrentSlot = HeldSlot >= 0 && HeldSlot < NumSlots ? HeldSlot : 0;
	for (int32 Step = 1; Step < NumSlots; ++Step)
	{
		const int32 Slot = (CurrentSlot + Direction * Step + NumSlots * Step) % NumSlots;
		if (CanEquip(Slot))
		{
			EquipSlot(Slot);
			return;
		}
	}
}

void UWDEquipmentComponent::EquipPreviousWeapon()
{
	const int32 PreviousSlot = PreviousWeapon.IsValid() ? Weapons.IndexOfByKey(PreviousWeapon.Get()) : INDEX_NONE;
	if (CanEquip(PreviousSlot))
	{
		EquipSlot(PreviousSlot);
		return;
	}

	for (int32 Slot = 0; Slot < Weapons.Num() && WDWeaponSlots::IsArmament(static_cast<EWDWeaponSlot>(Slot)); ++Slot)
	{
		if (CanEquip(Slot))
		{
			EquipSlot(Slot);
			return;
		}
	}
}

bool UWDEquipmentComponent::CanEquip(int32 Slot) const
{
	const AWDWeapon* Weapon = Weapons.IsValidIndex(Slot) ? Weapons[Slot].Get() : nullptr;
	// One used at once is never in hand
	const AWDDeviceWeapon* Device = Cast<AWDDeviceWeapon>(Weapon);
	return Weapon && Weapon != CurrentWeapon && Weapon->HasAnyAmmo() && !(Device && Device->bUseAtOnce);
}

void UWDEquipmentComponent::ServerEquipSlot_Implementation(int32 Slot)
{
	EquipSlot(Slot);
}

void UWDEquipmentComponent::OnRep_Weapons()
{
	// Weapons can arrive after the character; attach them as they do
	if (AWDCharacter* Character = GetCharacter())
	{
		for (AWDWeapon* Weapon : Weapons)
		{
			if (Weapon)
			{
				Weapon->AttachToCharacter(Character);
				Weapon->SetEquipped(Weapon == CurrentWeapon);
			}
		}
	}
	OnWeaponsChanged.Broadcast();
}

void UWDEquipmentComponent::OnRep_CurrentWeapon(AWDWeapon* OldWeapon)
{
	ApplyCurrentWeapon(OldWeapon);
}

void UWDEquipmentComponent::SetCurrentWeapon(AWDWeapon* NewWeapon)
{
	AWDWeapon* OldWeapon = CurrentWeapon;
	CurrentWeapon = NewWeapon;
	ApplyCurrentWeapon(OldWeapon);
}

void UWDEquipmentComponent::ApplyCurrentWeapon(AWDWeapon* OldWeapon)
{
	if (OldWeapon == CurrentWeapon)
	{
		return;
	}

	if (OldWeapon)
	{
		OldWeapon->SetEquipped(false);
		if (WDWeaponSlots::IsArmament(OldWeapon->Slot))
		{
			PreviousWeapon = OldWeapon;
		}
	}
	if (CurrentWeapon)
	{
		if (AWDCharacter* Character = GetCharacter())
		{
			CurrentWeapon->AttachToCharacter(Character);
		}
		CurrentWeapon->SetEquipped(true);
	}

	// A reload belongs to the weapon being put away
	if (UAbilitySystemComponent* AbilitySystem = GetCharacter() ? GetCharacter()->GetAbilitySystemComponent() : nullptr)
	{
		const FGameplayTagContainer ReloadTags(WDGameplayTags::Ability_Weapon_Reload);
		AbilitySystem->CancelAbilities(&ReloadTags);
	}

	OnWeaponChanged.Broadcast(CurrentWeapon, OldWeapon);
}

AWDCharacter* UWDEquipmentComponent::GetCharacter() const
{
	return Cast<AWDCharacter>(GetOwner());
}
