// Copyright Epic Games, Inc. All Rights Reserved.

#include "AI/WDBotSquad.h"
#include "AI/WDBotController.h"
#include "Character/WDCharacter.h"
#include "WDPingTypes.h"
#include "Engine/World.h"
#include "Game/WDBomb.h"
#include "Game/WDBombSite.h"
#include "Game/WDGameState.h"
#include "Player/WDPlayerState.h"
#include "TimerManager.h"
#include "MultiFPS.h"

AWDBombSite* UWDBotSquad::GetCalledSite() const
{
	return CalledSite.Get();
}

void UWDBotSquad::HandlePlayerPinged(APlayerState& PingerState, const FWDPing* Ping)
{
	AWDPlayerState* PingerPtr = Cast<AWDPlayerState>(&PingerState);
	const AWDGameState* WDGameState = GameState.Get();
	if (!PingerPtr || !WDGameState)
	{
		return;
	}
	AWDPlayerState& Pinger = *PingerPtr;
	if (Pinger.GetTeamIndex() != Team || Cast<AWDBotController>(Pinger.GetOwningController())
		|| WDGameState->GetRound().Phase != EWDRoundPhase::Combat || !HasTeamTactics())
	{
		return;
	}
	if (!Ping)
	{
		EndPingFollow(Pinger);
		return;
	}
	switch (Ping->Kind)
	{
	case EWDPingKind::Enemy:
		if (const AWDCharacter* Enemy = Cast<AWDCharacter>(Ping->Target.Get()))
		{
			NoteEnemy(nullptr, *Enemy, Ping->Location, true);
		}
		break;
	case EWDPingKind::Location:
		FollowPing(Pinger, Ping->Location);
		break;
	default:
		// 떨어진 폭탄은 이미 분대가 주우러 간다
		break;
	}
}

void UWDBotSquad::FollowPing(AWDPlayerState& Pinger, const FVector& Location)
{
	// 같은 사람의 새 핑은 이전 핑을 대신한다
	EndPingFollow(Pinger);

	const AWDGameState* WDGameState = GameState.Get();
	if (WDGameState->IsAttacking(Team))
	{
		if (AWDBombSite* Site = FindSiteNear(Location))
		{
			CallSite(*Site);
		}
	}

	// 폭탄을 줍거나 해체하는 봇, 사람 소지자 호위는 그대로 둔다
	TArray<AWDBotController*> Candidates = GetLivingMembers().FilterByPredicate([this](const AWDBotController* Bot)
	{
		const FWDBotOrder* Order = Orders.Find(Bot);
		const EWDBotRole Role = Order ? Order->Role : EWDBotRole::None;
		return Role != EWDBotRole::Retriever && Role != EWDBotRole::Defuser && !(Role == EWDBotRole::Escort && Order->Follow.IsValid());
	});
	for (int32 Count = 0; Count < PingFollowers && !Candidates.IsEmpty(); ++Count)
	{
		AWDBotController* Bot = PopNearest(Candidates, Location);
		Candidates.Remove(Bot);

		// 다른 사람 핑을 따르던 봇이면 처음 역할을 그대로 들고 간다(핑 역할을 Previous로 덮으면 못 돌아간다)
		FWDPingFollow* Follow = PingFollows.Find(Bot);
		if (!Follow)
		{
			Follow = &PingFollows.Add(Bot);
			if (const FWDBotOrder* Previous = Orders.Find(Bot))
			{
				Follow->Previous = *Previous;
			}
		}
		Follow->Pinger = &Pinger;
		Follow->EndTime = GetWorld()->GetTimeSeconds() + PingFollowTime;

		FWDBotOrder Order;
		Order.Role = EWDBotRole::FollowPing;
		Order.Location = Location;
		Order.Radius = PingFollowRadius;
		Orders.Add(Bot, Order);
		LogOrder(*Bot, Order, TEXT("follows a player's ping"));
	}
	ExpirePingFollows();
}

void UWDBotSquad::EndPingFollow(const AWDPlayerState& Pinger)
{
	for (auto It = PingFollows.CreateIterator(); It; ++It)
	{
		if (It.Value().Pinger.Get() == &Pinger)
		{
			RestorePingFollower(It.Key().Get(), It.Value().Previous);
			It.RemoveCurrent();
		}
	}
}

void UWDBotSquad::ExpirePingFollows()
{
	const double Now = GetWorld()->GetTimeSeconds();
	double NextEnd = TNumericLimits<double>::Max();
	for (auto It = PingFollows.CreateIterator(); It; ++It)
	{
		if (It.Value().EndTime <= Now)
		{
			RestorePingFollower(It.Key().Get(), It.Value().Previous);
			It.RemoveCurrent();
		}
		else
		{
			NextEnd = FMath::Min(NextEnd, It.Value().EndTime);
		}
	}
	FTimerManager& TimerManager = GetWorld()->GetTimerManager();
	if (PingFollows.IsEmpty())
	{
		TimerManager.ClearTimer(PingTimer);
	}
	else
	{
		TimerManager.SetTimer(PingTimer, this, &ThisClass::ExpirePingFollows, FMath::Max(NextEnd - Now, KINDA_SMALL_NUMBER), false);
	}
}

void UWDBotSquad::RestorePingFollower(const AWDBotController* Bot, const TOptional<FWDBotOrder>& Previous)
{
	const FWDBotOrder* Current = Bot ? Orders.Find(Bot) : nullptr;
	if (!Current || Current->Role != EWDBotRole::FollowPing)
	{
		return;
	}
	if (Previous.IsSet())
	{
		Orders.Add(Bot, Previous.GetValue());
		LogOrder(*Bot, Previous.GetValue(), TEXT("stops following a ping and returns"));
	}
	else
	{
		Orders.Remove(Bot);
		const AWDPlayerState* BotState = Bot->GetPlayerState<AWDPlayerState>();
		UE_LOGF(LogMultiFPS, Log, "Squad %d: %ls stops following a ping and acts on its own", Team, BotState ? *BotState->GetPlayerName() : *Bot->GetName());
	}
}

void UWDBotSquad::CallSite(AWDBombSite& Site)
{
	if (CalledSite.Get() == &Site)
	{
		return;
	}
	CalledSite = &Site;
	UE_LOGF(LogMultiFPS, Log, "Squad %d: a player called %ls", Team, *Site.GetName());

	const AWDGameState* WDGameState = GameState.Get();
	const AWDBomb* Bomb = WDGameState ? WDGameState->GetBomb() : nullptr;
	const AWDCharacter* Carrier = Bomb ? Bomb->GetCarrier() : nullptr;
	if (AWDBotController* CarrierBot = Carrier ? Cast<AWDBotController>(Carrier->GetController()) : nullptr)
	{
		CarrierBot->SetObjectiveSite(&Site);
	}
	// 모이던 자리는 다른 지점의 것일 수 있어 바로 들어간다
	if (!bAttackGo && AttackStyle != EWDAttackStyle::Undecided)
	{
		AttackSite = &Site;
		Go(TEXT("a player called a site"));
	}
}

void UWDBotSquad::AssignEscortHuman(const AWDCharacter& Carrier, const TArray<AWDBotController*>& Members)
{
	// 가까운 몇 명만 붙는다. 나머지는 봇 혼자 판단으로 지점에 먼저 간다(사람이 부른 지점이 있으면 거기)
	TArray<AWDBotController*> Others = Members;
	const FVector CarrierLocation = Carrier.GetActorLocation();
	for (int32 Count = 0; Count < HumanEscortCount && !Others.IsEmpty(); ++Count)
	{
		AWDBotController* Escort = PopNearest(Others, CarrierLocation);
		Others.Remove(Escort);

		FWDBotOrder Order;
		Order.Role = EWDBotRole::Escort;
		Order.Location = CarrierLocation;
		Order.Radius = HumanEscortRadius;
		Order.Follow = &Carrier;
		Orders.Add(Escort, Order);
		LogOrder(*Escort, Order, TEXT("escorts the player carrying the bomb"));
	}
}
