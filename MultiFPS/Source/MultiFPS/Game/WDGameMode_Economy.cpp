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
	if (!WDGameState || !WDGameState->CanTrade())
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
	// 이번 구매 단계에 산 무기는 환불하고, 그것이 대체한 무기는 되팔 때 돌려받는 무기로 남긴다
	const int32 Refund = Carried ? Carried->GetRefundPrice() : 0;
	const TSubclassOf<AWDWeapon> Replaced = !Carried ? nullptr : Refund > 0 ? Carried->GetReplacedClass() : TSubclassOf<AWDWeapon>(Carried->GetClass());
	if (Buyer->GetMoney() + Refund < Item->Price)
	{
		return EWDBuyResult::NotEnoughMoney;
	}

	SettleMoney(*Buyer, Buyer->GetMoney() + Refund - Item->Price);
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
	AWDWeapon* Weapon = Equipment->GetWeapon(Slot);
	const int32 Refund = Weapon ? Weapon->GetRefundPrice() : 0;
	if (Refund <= 0)
	{
		return EWDBuyResult::NothingToSell;
	}
	if (WDWeaponSlots::IsAbility(Slot))
	{
		// 능력 무기는 그대로 두고 이번에 산 충전을 한 번에 1회씩 돌려받는다. 구매 단계엔 능력을 못 써서 산 만큼 남아 있다
		const UWDAgentDefinition* Agent = Seller->GetAgent();
		const FWDAgentAbility* Ability = Agent ? Agent->FindAbility(Slot) : nullptr;
		const int32 Price = Ability ? FMath::Min(Ability->Price, Refund) : Refund;
		if (Price <= 0)
		{
			return EWDBuyResult::NothingToSell;
		}
		SettleMoney(*Seller, Seller->GetMoney() + Price);
		Weapon->SetAmmo(Weapon->GetAmmo() - 1);
		Weapon->SetPurchase(Refund - Price, nullptr);
		return EWDBuyResult::Sold;
	}
	const TSubclassOf<AWDWeapon> Replaced = Weapon->GetReplacedClass();
	SettleMoney(*Seller, Seller->GetMoney() + Refund);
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

EWDBuyResult AWDGameMode::BuyAbilityCharge(AWDCharacter& Character, EWDWeaponSlot Slot)
{
	AWDPlayerState* Buyer = nullptr;
	if (const TOptional<EWDBuyResult> Refused = CheckTrader(Character, Buyer); Refused.IsSet())
	{
		return Refused.GetValue();
	}
	const UWDAgentDefinition* Agent = Buyer->GetAgent();
	const FWDAgentAbility* Ability = Agent && WDWeaponSlots::IsAbility(Slot) ? Agent->FindAbility(Slot) : nullptr;
	AWDWeapon* Weapon = Character.GetEquipment()->GetWeapon(Slot);
	if (!Ability || Ability->Price <= 0 || Ability->UltimateCost > 0 || !Weapon)
	{
		return EWDBuyResult::NotForSale;
	}
	if (Weapon->GetAmmo() >= Weapon->MagazineSize)
	{
		return EWDBuyResult::AlreadyOwned;
	}
	if (Buyer->GetMoney() < Ability->Price)
	{
		return EWDBuyResult::NotEnoughMoney;
	}

	SettleMoney(*Buyer, Buyer->GetMoney() - Ability->Price);
	Weapon->SetAmmo(Weapon->GetAmmo() + 1);
	// 되팔 값은 이번 구매 단계에 이 능력에 낸 돈 전부
	Weapon->SetPurchase(Weapon->GetRefundPrice() + Ability->Price, nullptr);
	UE_LOGF(LogMultiFPS, Verbose, "%ls bought %ls charge, now %d/%d", *Buyer->GetPlayerName(), *Weapon->GetName(), Weapon->GetAmmo(), Weapon->MagazineSize);
	return EWDBuyResult::Bought;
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

	// 이번 구매 단계에 산 방어구는 환불하고, 그 전의 방어구는 되팔 때 돌려받는 방어구로 남긴다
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
		SettleMoney(*Buyer, Buyer->GetMoney() + Refund);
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

	SettleMoney(*Buyer, Buyer->GetMoney() - Item.Price);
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
	SettleMoney(*Seller, Seller->GetMoney() + Catalog->Armors[Purchased].Price);
	Seller->UndoArmorPurchase();
	return EWDBuyResult::Sold;
}

EWDBuyResult AWDGameMode::BuyWeaponFor(AWDCharacter& Buyer, AWDCharacter& Recipient, TSubclassOf<AWDWeapon> WeaponClass)
{
	AWDPlayerState* Payer = nullptr;
	AWDPlayerState* Receiver = nullptr;
	if (const TOptional<EWDBuyResult> Refused = CheckTrader(Buyer, Payer); Refused.IsSet())
	{
		return Refused.GetValue();
	}
	if (const TOptional<EWDBuyResult> Refused = CheckTrader(Recipient, Receiver); Refused.IsSet())
	{
		return Refused.GetValue();
	}
	const UWDWeaponCatalog* Catalog = GetWDGameState()->GetWeaponCatalog();
	const FWDWeaponShopItem* Item = Catalog && WeaponClass ? Catalog->FindItem(WeaponClass) : nullptr;
	if (!Item || &Buyer == &Recipient || Payer->GetTeamIndex() != Receiver->GetTeamIndex())
	{
		return EWDBuyResult::NotForSale;
	}
	UWDEquipmentComponent* Equipment = Recipient.GetEquipment();
	if (Equipment->GetWeapon(GetDefault<AWDWeapon>(WeaponClass)->Slot))
	{
		return EWDBuyResult::AlreadyOwned;
	}
	if (Payer->GetMoney() < Item->Price)
	{
		return EWDBuyResult::NotEnoughMoney;
	}
	SettleMoney(*Payer, Payer->GetMoney() - Item->Price);
	Equipment->GiveWeapon(WeaponClass);
	UE_LOGF(LogMultiFPS, Log, "%ls bought %ls for %ls", *Payer->GetPlayerName(), *GetNameSafe(WeaponClass), *Receiver->GetPlayerName());
	return EWDBuyResult::Bought;
}

int32 AWDGameMode::GetLossIncome(int32 Team) const
{
	// 지면 연패가 하나 늘어나고, PayRoundIncome은 직전까지의 연패 수만큼 보너스를 준다
	const int32 Streak = Team >= 0 && Team < NumTeams ? LossStreaks[Team] : 0;
	return RoundLossReward + FMath::Clamp(Streak, 0, MaxLossStreakBonuses) * LossStreakBonus;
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

	// 돈 한도를 넘어도 횟수와 경험치는 센다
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
		// 킬은 PlayerState에 센다
		Progress.Experience = KillExperience;
		break;
	default:
		break;
	}
	return Progress;
}
