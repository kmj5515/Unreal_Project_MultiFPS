// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDGameMode.h"
#include "AI/WDBotController.h"
#include "Character/WDAgentDefinition.h"
#include "Character/WDCharacter.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "EngineUtils.h"
#include "Game/WDGameState.h"
#include "Game/WDLobbyGameMode.h"
#include "Game/WDMapSettings.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "TimerManager.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDHUD.h"
#include "MultiFPS.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDProjectile.h"
#include "Weapon/WDLoadout.h"
#include "Weapon/WDWeaponCatalog.h"
#include "Weapon/WDShieldWall.h"
#include "Weapon/WDWeaponPickup.h"
#include "Weapon/WDWeapon.h"

TOptional<EWDBuyResult> AWDGameMode::CheckTrader(const AWDCharacter& Character, AWDPlayerState*& OutTrader) const
{
	const AWDGameState* WDGameState = GetWDGameState();
	OutTrader = Character.GetPlayerState<AWDPlayerState>();
	if (!WDGameState || !WDGameState->IsBuyPhase())
	{
		return EWDBuyResult::NotBuyPhase;
	}
	if (!OutTrader || Character.IsDead())
	{
		return EWDBuyResult::NotAlive;
	}
	return {};
}

EWDBuyResult AWDGameMode::BuyWeapon(AWDCharacter& Character, TSubclassOf<AWDWeapon> WeaponClass)
{
	AWDPlayerState* Buyer = nullptr;
	if (const TOptional<EWDBuyResult> Refused = CheckTrader(Character, Buyer); Refused.IsSet())
	{
		return Refused.GetValue();
	}
	const UWDWeaponCatalog* Catalog = GetWDGameState()->GetWeaponCatalog();
	const FWDWeaponShopItem* Item = Catalog && WeaponClass ? Catalog->FindItem(WeaponClass) : nullptr;
	if (!Item)
	{
		return EWDBuyResult::NotForSale;
	}

	UWDEquipmentComponent* Equipment = Character.GetEquipment();
	const AWDWeapon* Carried = Equipment->GetWeapon(GetDefault<AWDWeapon>(WeaponClass)->Slot);
	if (Carried && Carried->GetClass() == WeaponClass)
	{
		return EWDBuyResult::AlreadyOwned;
	}
	// A weapon bought this buy phase is paid back, and what it replaced stays the one a sale gives back
	const int32 Refund = Carried ? Carried->GetRefundPrice() : 0;
	const TSubclassOf<AWDWeapon> Replaced = !Carried ? nullptr : Refund > 0 ? Carried->GetReplacedClass() : TSubclassOf<AWDWeapon>(Carried->GetClass());
	if (Buyer->GetMoney() + Refund < Item->Price)
	{
		return EWDBuyResult::NotEnoughMoney;
	}

	Buyer->SetMoney(Buyer->GetMoney() + Refund - Item->Price);
	if (AWDWeapon* Weapon = Equipment->GiveWeapon(WeaponClass))
	{
		Weapon->SetPurchase(Item->Price, Replaced);
	}
	return EWDBuyResult::Bought;
}

EWDBuyResult AWDGameMode::SellWeapon(AWDCharacter& Character, EWDWeaponSlot Slot)
{
	AWDPlayerState* Seller = nullptr;
	if (const TOptional<EWDBuyResult> Refused = CheckTrader(Character, Seller); Refused.IsSet())
	{
		return Refused.GetValue();
	}

	UWDEquipmentComponent* Equipment = Character.GetEquipment();
	const AWDWeapon* Weapon = Equipment->GetWeapon(Slot);
	const int32 Refund = Weapon ? Weapon->GetRefundPrice() : 0;
	if (Refund <= 0)
	{
		return EWDBuyResult::NothingToSell;
	}
	const TSubclassOf<AWDWeapon> Replaced = Weapon->GetReplacedClass();
	Seller->SetMoney(Seller->GetMoney() + Refund);
	if (Replaced)
	{
		Equipment->GiveWeapon(Replaced);
	}
	else
	{
		Equipment->RemoveWeapon(Slot);
	}
	return EWDBuyResult::Sold;
}

EWDBuyResult AWDGameMode::BuyArmor(AWDCharacter& Character, int32 Index)
{
	AWDPlayerState* Buyer = nullptr;
	if (const TOptional<EWDBuyResult> Refused = CheckTrader(Character, Buyer); Refused.IsSet())
	{
		return Refused.GetValue();
	}
	const UWDWeaponCatalog* Catalog = GetWDGameState()->GetWeaponCatalog();
	if (!Catalog || !Catalog->Armors.IsValidIndex(Index))
	{
		return EWDBuyResult::NotForSale;
	}
	const FWDArmorShopItem& Item = Catalog->Armors[Index];

	// Armor bought this buy phase is paid back, and the armor before it stays the one a sale gives back
	if (Buyer->GetPurchasedArmorIndex() != INDEX_NONE)
	{
		const int32 Purchased = Buyer->GetPurchasedArmorIndex();
		const int32 Refund = Catalog->Armors.IsValidIndex(Purchased) ? Catalog->Armors[Purchased].Price : 0;
		if (Purchased == Index)
		{
			return EWDBuyResult::AlreadyOwned;
		}
		if (Buyer->GetMoney() + Refund < Item.Price)
		{
			return EWDBuyResult::NotEnoughMoney;
		}
		Buyer->SetMoney(Buyer->GetMoney() + Refund);
		Buyer->UndoArmorPurchase();
	}
	if (Buyer->GetArmor() >= Item.Armor)
	{
		return EWDBuyResult::AlreadyOwned;
	}
	if (Buyer->GetMoney() < Item.Price)
	{
		return EWDBuyResult::NotEnoughMoney;
	}

	Buyer->SetMoney(Buyer->GetMoney() - Item.Price);
	Buyer->SetArmorPurchase(Index, Buyer->GetArmor(), Buyer->GetMaxArmor());
	Buyer->SetArmor(Item.Armor, Item.Armor);
	return EWDBuyResult::Bought;
}

EWDBuyResult AWDGameMode::SellArmor(AWDCharacter& Character)
{
	AWDPlayerState* Seller = nullptr;
	if (const TOptional<EWDBuyResult> Refused = CheckTrader(Character, Seller); Refused.IsSet())
	{
		return Refused.GetValue();
	}
	const UWDWeaponCatalog* Catalog = GetWDGameState()->GetWeaponCatalog();
	const int32 Purchased = Seller->GetPurchasedArmorIndex();
	if (!Catalog || !Catalog->Armors.IsValidIndex(Purchased))
	{
		return EWDBuyResult::NothingToSell;
	}
	Seller->SetMoney(Seller->GetMoney() + Catalog->Armors[Purchased].Price);
	Seller->UndoArmorPurchase();
	return EWDBuyResult::Sold;
}

void AWDGameMode::PayRoundIncome(int32 Winner)
{
	for (int32 Team = 0; Team < NumTeams; ++Team)
	{
		LossStreaks[Team] = Team == Winner ? 0 : LossStreaks[Team] + 1;
	}
	for (APlayerState* Player : GameState->PlayerArray)
	{
		AWDPlayerState* WDPlayer = Cast<AWDPlayerState>(Player);
		const int32 Team = WDPlayer ? WDPlayer->GetTeamIndex() : INDEX_NONE;
		if (Team < 0 || Team >= NumTeams)
		{
			continue;
		}
		if (Team == Winner)
		{
			PayPlayer(WDPlayer, EWDRewardReason::RoundWon, RoundWinReward);
		}
		else
		{
			const int32 Bonuses = FMath::Clamp(LossStreaks[Team] - 1, 0, MaxLossStreakBonuses);
			PayPlayer(WDPlayer, EWDRewardReason::RoundLost, RoundLossReward + Bonuses * LossStreakBonus);
		}
	}
}

void AWDGameMode::RewardPlayer(AWDPlayerState* Player, EWDRewardReason Reason)
{
	PayPlayer(Player, Reason, GetReward(Reason));
}

void AWDGameMode::PayPlayer(AWDPlayerState* Player, EWDRewardReason Reason, int32 Amount)
{
	if (!Player)
	{
		return;
	}

	// Counted and worth experience past the money cap too
	const FWDMatchProgress Progress = GetRewardProgress(Reason);
	Player->AddMatchProgress(Progress);

	const int32 OldMoney = Player->GetMoney();
	Player->SetMoney(FMath::Max(OldMoney, FMath::Min(OldMoney + Amount, MaxMoney)));
	const int32 Earned = Player->GetMoney() - OldMoney;
	if (Earned <= 0 && Progress.Experience <= 0)
	{
		return;
	}

	if (AWDPlayerController* PlayerController = Cast<AWDPlayerController>(Player->GetOwningController()))
	{
		PlayerController->ClientReceivedReward(Reason, Earned, Progress.Experience);
	}
}

int32 AWDGameMode::GetReward(EWDRewardReason Reason) const
{
	switch (Reason)
	{
	case EWDRewardReason::Kill:
		return KillReward;
	case EWDRewardReason::RoundWon:
		return RoundWinReward;
	case EWDRewardReason::RoundLost:
		return RoundLossReward;
	case EWDRewardReason::BombPlanted:
		return BombPlantReward;
	}
	return 0;
}

FWDMatchProgress AWDGameMode::GetRewardProgress(EWDRewardReason Reason) const
{
	FWDMatchProgress Progress;
	switch (Reason)
	{
	case EWDRewardReason::Kill:
		// Kills are counted on the player state
		Progress.Experience = KillExperience;
		break;
	default:
		break;
	}
	return Progress;
}
