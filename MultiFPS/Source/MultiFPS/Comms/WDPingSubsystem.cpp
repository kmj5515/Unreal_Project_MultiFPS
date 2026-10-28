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
	// A spot stays until the team has had time to act on it; an enemy moves, so their mark is short
	constexpr float LocationLifetime = 12.f;
	constexpr float EnemyLifetime = 6.f;

	// At most SpamCount pings in SpamWindow seconds per player
	constexpr int32 SpamCount = 3;
	constexpr double SpamWindow = 3.0;

	// Pinging this close to one's own spot takes it down
	constexpr float CancelRadius = 300.f;

	// The client traces from its camera, a little away from the pawn's eyes the server checks from
	constexpr float ViewTolerance = 1000.f;

	// A bot calls out no more often than this, its team's bots together no more often than BotTeamCalloutInterval,
	// and not an enemy this close to one the team already marks
	constexpr double BotCalloutInterval = 15.0;
	constexpr double BotTeamCalloutInterval = 5.0;
	constexpr float BotCalloutSpacing = 1500.f;

	// A ping this close to the dropped or planted bomb marks it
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
	// Only what the pinger sees gets followed; anything else is marked where the ping landed
	if (Target && !CanSee(*Pinger, ViewLocation, Location, *Target))
	{
		Kind = EWDPingKind::Location;
		Target = nullptr;
	}

	// Pinging their own spot again takes it down; pinging the same target again moves the mark to where it is now
	const bool bLive = Entry.ExpireTime > Now;
	if (bLive && !Target && !Entry.Ping.Target.IsValid() && FVector::DistSquared(Entry.Ping.Location, Location) < FMath::Square(WDPing::CancelRadius))
	{
		Entry.ExpireTime = 0.0;
		Broadcast(*Pinger, nullptr);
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

	// The bomb is small: a ping that lands near it marks it. A carried bomb is marked as its carrier
	if (AWDGameState* WDGameState = GetWorld()->GetGameState<AWDGameState>())
	{
		AWDBomb* Bomb = WDGameState->GetBomb();
		if (Bomb && !Bomb->GetCarrier() && (Bomb == HitActor || FVector::DistSquared(Bomb->GetActorLocation(), Location) < FMath::Square(WDPing::BombRadius)))
		{
			OutTarget = Bomb;
			return EWDPingKind::Bomb;
		}
	}

	// A hit on a weapon or other attachment counts for the soldier carrying it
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

	// Stops short of the spot on the target's surface, so the target itself need not block the trace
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
