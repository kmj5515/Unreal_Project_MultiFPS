// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotSquad.h"
#include "AI/WDBotController.h"
#include "Character/WDCharacter.h"
#include "Game/WDGameMode.h"
#include "Game/WDGameState.h"
#include "Player/WDPlayerState.h"
#include "Weapon/WDEquipmentComponent.h"
#include "Weapon/WDWeapon.h"
#include "Weapon/WDWeaponCatalog.h"
#include "MultiFPS.h"

namespace WDBotEconomy
{
	const TCHAR* GetStyleName(EWDBuyStyle Style)
	{
		switch (Style)
		{
		case EWDBuyStyle::Eco:
			return TEXT("eco");
		case EWDBuyStyle::Half:
			return TEXT("half buy");
		case EWDBuyStyle::Full:
			return TEXT("full buy");
		case EWDBuyStyle::Force:
			return TEXT("force buy");
		}
		return TEXT("?");
	}

	const AWDWeapon* GetPrimary(const AWDPlayerState& Player)
	{
		const AWDCharacter* Soldier = Cast<AWDCharacter>(Player.GetPawn());
		return Soldier && !Soldier->IsDead() ? Soldier->GetEquipment()->GetWeapon(EWDWeaponSlot::Primary) : nullptr;
	}
}

const TCHAR* UWDBotSquad::GetMustSpendReason() const
{
	const AWDGameMode* Mode = GameMode.Get();
	const AWDGameState* State = GameState.Get();
	if (!Mode || !State)
	{
		return nullptr;
	}
	const FWDRoundRules& Rules = Mode->GetRules();
	const int32 Number = State->GetRound().Number;
	// 연장전은 라운드마다 같은 돈으로 새로 시작하고, 하프 마지막 라운드 뒤엔 진영을 바꾸며 돈이 새로 시작한다
	if (State->GetRound().bOvertime)
	{
		return TEXT("overtime");
	}
	if (Number == Rules.RoundsPerHalf || Number == 2 * Rules.RoundsPerHalf)
	{
		return TEXT("last round of half");
	}
	if (Rules.MaxRounds > 0 && Number >= Rules.MaxRounds)
	{
		return TEXT("last round");
	}
	for (int32 Other = 0; Other < State->GetNumTeams(); ++Other)
	{
		if (Other != Team && State->GetTeamScore(Other) >= State->GetScoreToWin() - 1)
		{
			return TEXT("enemy match point");
		}
	}
	return nullptr;
}

void UWDBotSquad::BuyForRound(bool bFreshStart)
{
	AWDGameMode* Mode = GameMode.Get();
	const AWDGameState* State = GameState.Get();
	const UWDWeaponCatalog* Catalog = State ? State->GetWeaponCatalog() : nullptr;
	TArray<AWDBotController*> Bots = GetLivingMembers();
	if (!Mode || !Catalog || Bots.IsEmpty())
	{
		return;
	}

	// 기본 소총은 설정값. 카탈로그에 없으면 가장 비싼 주무기 바로 아래 값의 주무기
	const TSubclassOf<AWDWeapon> RifleClass = FullBuyWeapon.LoadSynchronous();
	const FWDWeaponShopItem* Rifle = RifleClass ? Catalog->FindItem(RifleClass) : nullptr;
	const bool bConfiguredRifle = Rifle != nullptr;
	int32 TopPrimaryPrice = 0;
	for (const FWDWeaponShopItem& Item : Catalog->Items)
	{
		const AWDWeapon* Weapon = Item.WeaponClass ? GetDefault<AWDWeapon>(Item.WeaponClass) : nullptr;
		if (!Weapon || Weapon->Slot != EWDWeaponSlot::Primary)
		{
			continue;
		}
		TopPrimaryPrice = FMath::Max(TopPrimaryPrice, Item.Price);
	}
	for (const FWDWeaponShopItem& Item : Catalog->Items)
	{
		const AWDWeapon* Weapon = !bConfiguredRifle && Item.WeaponClass ? GetDefault<AWDWeapon>(Item.WeaponClass) : nullptr;
		if (Weapon && Weapon->Slot == EWDWeaponSlot::Primary && Item.Price < TopPrimaryPrice && (!Rifle || Item.Price > Rifle->Price))
		{
			Rifle = &Item;
		}
	}
	const int32 RiflePrice = Rifle ? Rifle->Price : TopPrimaryPrice;
	const int32 HalfBuyMaxPrimary = FMath::RoundToInt32(RiflePrice * HalfBuyPrimaryRatio);
	const int32 HalfBuyMinMoney = FMath::RoundToInt32(RiflePrice * HalfBuyMoneyRatio);
	const float BestArmor = Catalog->Armors.IsEmpty() ? 0.f : Catalog->Armors.Last().Armor;
	const int32 ArmorPrice = Catalog->Armors.IsEmpty() ? 0 : Catalog->Armors.Last().Price;
	// 풀바이까지 모자란 돈. 살아남아 가진 주무기 · 방어구는 사지 않아도 된다
	auto GetNeed = [&](const AWDPlayerState& Player)
	{
		return (WDBotEconomy::GetPrimary(Player) ? 0 : RiflePrice) + (Player.GetArmor() >= BestArmor ? 0 : ArmorPrice) + AbilityReserve;
	};
	auto IsPremium = [&](const AWDWeapon* Weapon)
	{
		const FWDWeaponShopItem* Item = Weapon ? Catalog->FindItem(Weapon->GetClass()) : nullptr;
		return Item && Item->Price > RiflePrice;
	};

	// 사람도 팀 판단에 센다(사람이 따르지는 않지만 풀바이 가능한 인원 · 평균 돈에 들어감)
	const int32 LossIncome = Mode->GetLossIncome(Team);
	int32 NumMembers = 0;
	int32 CanFull = 0;
	int32 CanFullNext = 0;
	int32 TotalMoney = 0;
	int32 Gifts = 0;
	int32 Receivers = 0;
	int32 Premiums = 0;
	for (APlayerState* Player : State->PlayerArray)
	{
		const AWDPlayerState* Member = Cast<AWDPlayerState>(Player);
		if (!Member || Member->IsOnlyASpectator() || Member->GetTeamIndex() != Team)
		{
			continue;
		}
		const bool bBot = Cast<AWDBotController>(Member->GetOwningController()) != nullptr;
		const int32 Money = Member->GetMoney();
		const int32 Need = GetNeed(*Member);
		const AWDWeapon* Primary = WDBotEconomy::GetPrimary(*Member);
		++NumMembers;
		TotalMoney += Money;
		CanFullNext += Money + LossIncome >= Need ? 1 : 0;
		Premiums += IsPremium(Primary) ? 1 : 0;
		if (Money >= Need)
		{
			++CanFull;
			Gifts += bBot && Rifle && RiflePrice > 0 ? (Money - Need) / RiflePrice : 0;
		}
		else if (bBot && !Primary)
		{
			// 소총을 받으면 남은 돈으로 방어구까지 산다
			Receivers += Money >= Need - RiflePrice ? 1 : 0;
		}
	}
	if (NumMembers == 0)
	{
		return;
	}
	const int32 Needed = FMath::CeilToInt32(NumMembers * FullBuyRatio);
	const int32 FullWithGifts = CanFull + FMath::Min(Gifts, Receivers);
	const int32 AverageMoney = TotalMoney / NumMembers;
	const bool bWonLast = !bFreshStart && Mode->GetLossStreak(Team) == 0;

	const TCHAR* Reason = nullptr;
	if (bFreshStart)
	{
		BuyStyle = EWDBuyStyle::Force;
		Reason = TEXT("first round of half");
	}
	else if (const TCHAR* MustSpend = GetMustSpendReason())
	{
		BuyStyle = EWDBuyStyle::Force;
		Reason = MustSpend;
	}
	else if (FullWithGifts >= Needed)
	{
		BuyStyle = EWDBuyStyle::Full;
		Reason = TEXT("team can full buy");
	}
	else if (bWonLast && AverageMoney >= HalfBuyMinMoney)
	{
		// 이긴 다음 라운드는 진 쪽이 돈이 없을 때가 많다. 아끼기보다 싼 무기로 밀어붙인다
		BuyStyle = EWDBuyStyle::Half;
		Reason = TEXT("won last round");
	}
	else if (CanFullNext >= Needed)
	{
		BuyStyle = EWDBuyStyle::Eco;
		Reason = TEXT("save for next full buy");
	}
	else if (AverageMoney >= HalfBuyMinMoney)
	{
		BuyStyle = EWDBuyStyle::Half;
		Reason = TEXT("cannot full buy next round either");
	}
	else
	{
		BuyStyle = EWDBuyStyle::Eco;
		Reason = TEXT("low money");
	}

	// 풀바이 · 포스바이: 돈 남는 봇이 소총 없는 봇에게 사 준다. 사 주는 봇은 자기 풀바이 돈을 남긴다
	int32 Gifted = 0;
	if (Rifle && (BuyStyle == EWDBuyStyle::Full || BuyStyle == EWDBuyStyle::Force))
	{
		TArray<AWDBotController*> Poor = Bots.FilterByPredicate([&](const AWDBotController* Bot)
		{
			const AWDPlayerState* BotState = Bot->GetPlayerState<AWDPlayerState>();
			return BotState && !WDBotEconomy::GetPrimary(*BotState) && BotState->GetMoney() < GetNeed(*BotState);
		});
		// 돈이 많은 쪽부터 받는다: 소총만 받으면 방어구까지 갖춘다
		Poor.Sort([](const AWDBotController& A, const AWDBotController& B)
		{
			return A.GetPlayerState<AWDPlayerState>()->GetMoney() > B.GetPlayerState<AWDPlayerState>()->GetMoney();
		});
		for (AWDBotController* Receiver : Poor)
		{
			for (AWDBotController* Donor : Bots)
			{
				const AWDPlayerState* DonorState = Donor->GetPlayerState<AWDPlayerState>();
				if (Donor != Receiver && DonorState && DonorState->GetMoney() - GetNeed(*DonorState) >= RiflePrice
					&& Mode->BuyWeaponFor(*Donor->GetBotCharacter(), *Receiver->GetBotCharacter(), Rifle->WeaponClass) == EWDBuyResult::Bought)
				{
					++Gifted;
					break;
				}
			}
		}
	}

	for (AWDBotController* Bot : Bots)
	{
		const AWDPlayerState* BotState = Bot->GetPlayerState<AWDPlayerState>();
		if (!BotState)
		{
			continue;
		}
		FWDBuyBudget Budget;
		switch (BuyStyle)
		{
		case EWDBuyStyle::Eco:
			// 지더라도 다음 라운드에 풀바이할 돈은 남긴다
			Budget.KeepMoney = FMath::Max(0, GetNeed(*BotState) - LossIncome);
			Budget.MaxPrimaryPrice = HalfBuyMaxPrimary;
			break;
		case EWDBuyStyle::Half:
			Budget.MaxPrimaryPrice = HalfBuyMaxPrimary;
			break;
		case EWDBuyStyle::Full:
		case EWDBuyStyle::Force:
			Budget.MaxPrimaryPrice = RiflePrice;
			Budget.PreferredPrimary = Rifle ? Rifle->WeaponClass : nullptr;
			if (BuyStyle == EWDBuyStyle::Full && Premiums < PremiumLimit && !WDBotEconomy::GetPrimary(*BotState)
				&& BotState->GetMoney() >= TopPrimaryPrice + ArmorPrice + AbilityReserve && FMath::FRand() < PremiumChance)
			{
				Budget.MaxPrimaryPrice = MAX_int32;
				Budget.PreferredPrimary = nullptr;
				++Premiums;
			}
			break;
		}
		Bot->BuyLoadout(Budget);
	}

	UE_LOGF(LogMultiFPS, Log, "%ls buys %ls (%ls): average $%d, full buy %d/%d (+%d gifted), full next round %d, loss income $%d",
		*AWDGameState::GetTeamName(Team).ToString(), WDBotEconomy::GetStyleName(BuyStyle), Reason, AverageMoney, CanFull, NumMembers, Gifted, CanFullNext, LossIncome);
}
