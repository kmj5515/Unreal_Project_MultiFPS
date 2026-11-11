// Copyright Epic Games, Inc. All Rights Reserved.

#include "Comms/WDPingSubsystem.h"
#include "Character/WDCharacter.h"
#include "Comms/WDPingComponent.h"
#include "Engine/World.h"
#include "Game/WDBomb.h"
#include "Game/WDGameState.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "MultiFPS.h"

namespace WDPing
{
	// 지점 핑은 팀이 행동할 시간 동안 유지된다. 적은 움직이므로 표시를 짧게 한다
	constexpr float LocationLifetime = 12.f;
	constexpr float EnemyLifetime = 6.f;

	// 플레이어당 SpamWindow초 동안 최대 SpamCount개의 핑
	constexpr int32 SpamCount = 3;
	constexpr double SpamWindow = 3.0;

	// 자기 지점 근처에 다시 찍으면 그 핑을 내린다
	constexpr float CancelRadius = 300.f;

	// 클라이언트는 서버가 검사하는 폰 눈 위치에서 조금 떨어진 카메라에서 트레이스한다
	constexpr float ViewTolerance = 1000.f;

	// 봇은 이 간격보다 자주 알리지 않고, 같은 팀 봇 전체로는 BotTeamCalloutInterval보다 자주 알리지 않는다.
	// 팀이 이미 표시한 적과 이 거리 안에 있는 적도 알리지 않는다
	constexpr double BotCalloutInterval = 15.0;
	constexpr double BotTeamCalloutInterval = 5.0;
	constexpr float BotCalloutSpacing = 1500.f;

	// 떨어졌거나 설치된 폭탄에 이만큼 가까운 핑은 폭탄을 가리킨다
	constexpr float BombRadius = 200.f;

	float GetLifetime(EWDPingKind Kind)
	{
		switch (Kind)
		{
		case EWDPingKind::Enemy:
			return EnemyLifetime;
		default:
			return LocationLifetime;
		}
	}
}

bool UWDPingSubsystem::Ping(AWDPlayerState* Pinger, const FVector& ViewLocation, const FVector& Location, AActor* HitActor)
{
	if (!Pinger || Pinger->GetTeamIndex() == INDEX_NONE
		|| FVector::DistSquared(ViewLocation, Location) > FMath::Square(MaxDistance + WDPing::ViewTolerance))
	{
		return false;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	FActivePing& Entry = FindOrAddEntry(Pinger);
	if (!ConsumeAllowance(Entry, Now))
	{
		return false;
	}

	AActor* Target = nullptr;
	EWDPingKind Kind = Classify(HitActor, Location, *Pinger, Target);
	// 핑을 찍은 사람이 보는 대상만 따라간다. 그렇지 않으면 핑이 닿은 자리에 표시한다
	if (Target && !CanSee(*Pinger, ViewLocation, Location, *Target))
	{
		Kind = EWDPingKind::Location;
		Target = nullptr;
	}

	// 자기 지점에 다시 찍으면 내리고, 같은 대상에 다시 찍으면 표시를 현재 위치로 옮긴다
	const bool bLive = Entry.ExpireTime > Now;
	if (bLive && !Target && !Entry.Ping.Target.IsValid() && FVector::DistSquared(Entry.Ping.Location, Location) < FMath::Square(WDPing::CancelRadius))
	{
		Entry.ExpireTime = 0.0;
		Broadcast(*Pinger, nullptr);
		OnPlayerPinged.Broadcast(*Pinger, nullptr);
		return true;
	}

	Entry.Ping.Pinger = Pinger;
	Entry.Ping.Kind = Kind;
	Entry.Ping.Location = Location;
	Entry.Ping.Target = Target;
	Entry.Ping.Lifetime = WDPing::GetLifetime(Kind);
	Entry.ExpireTime = Now + Entry.Ping.Lifetime;
	UE_LOGF(LogMultiFPS, Verbose, "%ls pinged %ls (kind %d)", *Pinger->GetPlayerName(), *GetNameSafe(Target ? Target : HitActor), static_cast<int32>(Kind));
	Broadcast(*Pinger, &Entry.Ping);
	OnPlayerPinged.Broadcast(*Pinger, &Entry.Ping);
	return true;
}

void UWDPingSubsystem::PingEnemy(AWDPlayerState* Pinger, AActor* Enemy)
{
	if (!Pinger || !Enemy || Pinger->GetTeamIndex() == INDEX_NONE)
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const int32 Team = Pinger->GetTeamIndex();
	const FVector EnemyLocation = Enemy->GetActorLocation();
	for (const TPair<TWeakObjectPtr<AWDPlayerState>, FActivePing>& Other : Pings)
	{
		const AWDPlayerState* OtherPinger = Other.Key.Get();
		const AActor* Marked = Other.Value.Ping.Target.Get();
		if (OtherPinger && OtherPinger->GetTeamIndex() == Team && Other.Value.ExpireTime > Now && Other.Value.Ping.Kind == EWDPingKind::Enemy
			&& Marked && FVector::DistSquared(Marked->GetActorLocation(), EnemyLocation) < FMath::Square(WDPing::BotCalloutSpacing))
		{
			return;
		}
	}

	double& TeamCalloutTime = LastBotCalloutTimes.FindOrAdd(Team, -UE_BIG_NUMBER);
	FActivePing& Entry = FindOrAddEntry(Pinger);
	if (Now - TeamCalloutTime < WDPing::BotTeamCalloutInterval
		|| (!Entry.RecentTimes.IsEmpty() && Now - Entry.RecentTimes.Last() < WDPing::BotCalloutInterval))
	{
		return;
	}
	TeamCalloutTime = Now;
	Entry.RecentTimes.Reset();
	Entry.RecentTimes.Add(Now);

	Entry.Ping.Pinger = Pinger;
	Entry.Ping.Kind = EWDPingKind::Enemy;
	Entry.Ping.Location = EnemyLocation;
	Entry.Ping.Target = Enemy;
	Entry.Ping.Lifetime = WDPing::EnemyLifetime;
	Entry.ExpireTime = Now + Entry.Ping.Lifetime;
	UE_LOGF(LogMultiFPS, Verbose, "%ls called out %ls", *Pinger->GetPlayerName(), *Enemy->GetName());
	Broadcast(*Pinger, &Entry.Ping);
}

UWDPingSubsystem::FActivePing& UWDPingSubsystem::FindOrAddEntry(AWDPlayerState* Pinger)
{
	for (auto It = Pings.CreateIterator(); It; ++It)
	{
		if (!It->Key.IsValid())
		{
			It.RemoveCurrent();
		}
	}
	return Pings.FindOrAdd(Pinger);
}

bool UWDPingSubsystem::ConsumeAllowance(FActivePing& Entry, double Now)
{
	Entry.RecentTimes.RemoveAll([Now](double Time) { return Now - Time >= WDPing::SpamWindow; });
	if (Entry.RecentTimes.Num() >= WDPing::SpamCount)
	{
		return false;
	}
	Entry.RecentTimes.Add(Now);
	return true;
}

void UWDPingSubsystem::Broadcast(AWDPlayerState& Pinger, const FWDPing* Ping) const
{
	const int32 Team = Pinger.GetTeamIndex();
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		AWDPlayerController* Controller = Cast<AWDPlayerController>(It->Get());
		const AWDPlayerState* ListenerState = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
		UWDPingComponent* Listener = Controller ? Controller->GetPingComponent() : nullptr;
		if (!Listener || !ListenerState || ListenerState->GetTeamIndex() != Team)
		{
			continue;
		}
		if (Ping)
		{
			Listener->ClientReceivePing(*Ping);
		}
		else
		{
			Listener->ClientClearPing(&Pinger);
		}
	}
}

EWDPingKind UWDPingSubsystem::Classify(AActor* HitActor, const FVector& Location, const AWDPlayerState& Pinger, AActor*& OutTarget) const
{
	OutTarget = nullptr;
	const FGenericTeamId PingerTeam = Pinger.GetGenericTeamId();

	// 폭탄은 작으므로 근처에 닿은 핑이 폭탄을 가리킨다. 들고 있는 폭탄은 소지자를 표시한다
	if (AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>())
	{
		AWDBomb* Bomb = WDGameState->GetBomb();
		if (Bomb && !Bomb->GetCarrier() && (Bomb == HitActor || FVector::DistSquared(Bomb->GetActorLocation(), Location) < FMath::Square(WDPing::BombRadius)))
		{
			OutTarget = Bomb;
			return EWDPingKind::Bomb;
		}
	}

	// 무기 등 부착물을 맞힌 것은 들고 있는 병사에게 친 것으로 센다
	for (AActor* Actor = HitActor; Actor; Actor = Actor->GetAttachParentActor())
	{
		if (const AWDCharacter* Character = Cast<AWDCharacter>(Actor))
		{
			const FGenericTeamId Team = FGenericTeamId::GetTeamIdentifier(Character);
			if (Character->IsDead() || Team == FGenericTeamId::NoTeam || Team == PingerTeam)
			{
				return EWDPingKind::Location;
			}
			OutTarget = Actor;
			return EWDPingKind::Enemy;
		}
	}
	return EWDPingKind::Location;
}

bool UWDPingSubsystem::CanSee(const AWDPlayerState& Pinger, const FVector& ViewLocation, const FVector& Location, const AActor& Target) const
{
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDPingSight), false);
	if (const APawn* Pawn = Pinger.GetPawn())
	{
		Params.AddIgnoredActor(Pawn);
		Params.AddIgnoredActor(Pawn->GetAttachParentActor());
	}

	// 대상 표면의 지점 앞에서 멈춰 대상 자체가 트레이스를 막지 않게 한다
	constexpr float ShortOfSurface = 30.f;
	const FVector End = Location - (Location - ViewLocation).GetSafeNormal() * ShortOfSurface;
	FHitResult Hit;
	if (!GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, End, ECC_Visibility, Params))
	{
		return true;
	}
	const AActor* Blocker = Hit.GetActor();
	return Blocker && (Blocker == &Target || Blocker->IsAttachedTo(&Target));
}
