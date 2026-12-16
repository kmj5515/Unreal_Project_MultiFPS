// Copyright Epic Games, Inc. All Rights Reserved.

#include "Character/WDAgentDefinition.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

#define LOCTEXT_NAMESPACE "WDAgentDefinition"

const FWDAgentAbility* UWDAgentDefinition::FindAbility(EWDWeaponSlot Slot) const
{
	return Abilities.FindByPredicate([Slot](const FWDAgentAbility& Ability)
	{
		return Ability.WeaponClass && GetDefault<AWDWeapon>(Ability.WeaponClass)->Slot == Slot;
	});
}

int32 UWDAgentDefinition::FindAbilityIndex(const AWDWeapon& Weapon) const
{
	return Abilities.IndexOfByPredicate([&Weapon](const FWDAgentAbility& Ability)
	{
		return Ability.WeaponClass && Weapon.IsA(Ability.WeaponClass);
	});
}

int32 UWDAgentDefinition::GetUltimateCost() const
{
	const FWDAgentAbility* Ultimate = FindAbility(EWDWeaponSlot::Ultimate);
	return Ultimate ? Ultimate->UltimateCost : 0;
}

FText UWDAgentDefinition::GetRoleName(EWDAgentRole Role)
{
	switch (Role)
	{
	case EWDAgentRole::Entry:
		return LOCTEXT("RoleEntry", "Entry");
	case EWDAgentRole::Recon:
		return LOCTEXT("RoleRecon", "Recon");
	case EWDAgentRole::Strategist:
		return LOCTEXT("RoleStrategist", "Strategist");
	case EWDAgentRole::Guardian:
		return LOCTEXT("RoleGuardian", "Guardian");
	}
	return FText::GetEmpty();
}

FLinearColor UWDAgentDefinition::GetRoleColor(EWDAgentRole Role)
{
	switch (Role)
	{
	case EWDAgentRole::Entry:
		return FLinearColor(1.f, 0.66f, 0.18f);
	case EWDAgentRole::Recon:
		return FLinearColor(0.35f, 0.8f, 0.45f);
	case EWDAgentRole::Strategist:
		return FLinearColor(0.62f, 0.45f, 1.f);
	case EWDAgentRole::Guardian:
		return FLinearColor(0.35f, 0.72f, 1.f);
	}
	return FLinearColor::Gray;
}

#if WITH_EDITOR
EDataValidationResult UWDAgentDefinition::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);
	TSet<EWDWeaponSlot> UsedSlots;
	for (const FWDAgentAbility& Ability : Abilities)
	{
		const AWDWeapon* Weapon = Ability.WeaponClass ? GetDefault<AWDWeapon>(Ability.WeaponClass) : nullptr;
		if (!Weapon)
		{
			Context.AddError(LOCTEXT("NoWeapon", "An ability has no weapon class."));
			Result = EDataValidationResult::Invalid;
			continue;
		}
		if (!WDWeaponSlots::IsAbility(Weapon->Slot))
		{
			Context.AddError(FText::Format(LOCTEXT("NotAbilitySlot", "{0} is not carried in an ability slot."), Weapon->DisplayName));
			Result = EDataValidationResult::Invalid;
		}
		bool bAlreadyUsed = false;
		UsedSlots.Add(Weapon->Slot, &bAlreadyUsed);
		if (bAlreadyUsed)
		{
			Context.AddError(FText::Format(LOCTEXT("SlotTaken", "{0} shares its slot with another ability."), Weapon->DisplayName));
			Result = EDataValidationResult::Invalid;
		}
	}
	return Result;
}
#endif

#undef LOCTEXT_NAMESPACE
