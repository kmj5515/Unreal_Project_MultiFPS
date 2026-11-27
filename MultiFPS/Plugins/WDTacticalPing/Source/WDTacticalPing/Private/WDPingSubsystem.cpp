#include "WDPingSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "WDPingComponent.h"
#include "WDPingTarget.h"
#include "WDTacticalPing.h"

namespace WDPing
{
	// 지점 핑은 팀이 행동할 시간 동안 유지된다. 적은 움직이므로 표시를 짧게 한다
	constexpr float LocationLifetime = 12.f;
	constexpr float EnemyLifetime = 6.f;

	// 플레이어당 SpamWindow초 동안 최대 SpamCount개의 핑
	constexpr int32 SpamCount = 3;
	constexpr double SpamWindow = 3.0;

	// 자기 지점 근처(cm)에 다시 찍으면 그 핑을 내린다
	constexpr float CancelRadius = 300.f;

	// 클라이언트는 서버가 검사하는 폰 눈 위치에서 조금 떨어진 카메라에서 트레이스한다
	constexpr float ViewTolerance = 1000.f;

	// 봇은 이 간격보다 자주 알리지 않고, 같은 팀 봇 전체로는 BotTeamCalloutInterval보다 자주 알리지 않는다.
	// 팀이 이미 표시한 적과 이 거리 안에 있는 적도 알리지 않는다
	constexpr double BotCalloutInterval = 15.0;
	constexpr double BotTeamCalloutInterval = 5.0;
	constexpr float BotCalloutSpacing = 1500.f;

	float GetLifetime(EWDPingKind Kind)
	{
		return Kind == EWDPingKind::Enemy ? EnemyLifetime : LocationLifetime;
	}

	FGenericTeamId GetTeam(const AActor* Actor)
	{
		return FGenericTeamId::GetTeamIdentifier(Actor);
	}
}

bool WDPingRules::ConsumeAllowance(TArray<double, TInlineAllocator<4>>& RecentTimes, double Now, int32 Count, double Window)
{
	RecentTimes.RemoveAll([Now, Window](double Time) { return Now - Time >= Window; });
	if (RecentTimes.Num() >= Count)
	{
		return false;
	}
	RecentTimes.Add(Now);
	return true;
}

bool UWDPingSubsystem::Ping(APlayerState* Pinger, const FVector& ViewLocation, const FVector& Location, AActor* HitActor)
{
	const FGenericTeamId Team = WDPing::GetTeam(Pinger);
	if (!Pinger || Team == FGenericTeamId::NoTeam
		|| FVector::DistSquared(ViewLocation, Location) > FMath::Square(MaxDistance + WDPing::ViewTolerance))
	{
		return false;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	FActivePing& Entry = FindOrAddEntry(Pinger);
	if (!WDPingRules::ConsumeAllowance(Entry.RecentTimes, Now, WDPing::SpamCount, WDPing::SpamWindow))
	{
		return false;
	}

	AActor* Target = nullptr;
	EWDPingKind Kind = Classify(HitActor, Location, Team, Target);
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
	UE_LOGF(LogWDPing, Verbose, "%ls pinged %ls (kind %d)", *Pinger->GetPlayerName(), *GetNameSafe(Target ? Target : HitActor), static_cast<int32>(Kind));
	Broadcast(*Pinger, &Entry.Ping);
	OnPlayerPinged.Broadcast(*Pinger, &Entry.Ping);
	return true;
}

void UWDPingSubsystem::PingEnemy(APlayerState* Pinger, AActor* Enemy)
{
	const FGenericTeamId Team = WDPing::GetTeam(Pinger);
	if (!Pinger || !Enemy || Team == FGenericTeamId::NoTeam)
	{
		return;
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const FVector EnemyLocation = Enemy->GetActorLocation();
	for (const TPair<TWeakObjectPtr<APlayerState>, FActivePing>& Other : Pings)
	{
		const APlayerState* OtherPinger = Other.Key.Get();
		const AActor* Marked = Other.Value.Ping.Target.Get();
		if (OtherPinger && WDPing::GetTeam(OtherPinger) == Team && Other.Value.ExpireTime > Now && Other.Value.Ping.Kind == EWDPingKind::Enemy
			&& Marked && FVector::DistSquared(Marked->GetActorLocation(), EnemyLocation) < FMath::Square(WDPing::BotCalloutSpacing))
		{
			return;
		}
	}

	double& TeamCalloutTime = LastBotCalloutTimes.FindOrAdd(Team.GetId(), -UE_BIG_NUMBER);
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
	UE_LOGF(LogWDPing, Verbose, "%ls called out %ls", *Pinger->GetPlayerName(), *Enemy->GetName());
	Broadcast(*Pinger, &Entry.Ping);
}

void UWDPingSubsystem::RegisterSnapTarget(AActor* Target)
{
	if (Target && Cast<IWDPingTarget>(Target))
	{
		SnapTargets.AddUnique(Target);
	}
}

void UWDPingSubsystem::UnregisterSnapTarget(AActor* Target)
{
	SnapTargets.RemoveAll([Target](const TWeakObjectPtr<AActor>& Entry) { return !Entry.IsValid() || Entry.Get() == Target; });
}

UWDPingSubsystem::FActivePing& UWDPingSubsystem::FindOrAddEntry(APlayerState* Pinger)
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

void UWDPingSubsystem::Broadcast(APlayerState& Pinger, const FWDPing* Ping) const
{
	const FGenericTeamId Team = WDPing::GetTeam(&Pinger);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* Controller = It->Get();
		UWDPingComponent* Listener = Controller ? Controller->FindComponentByClass<UWDPingComponent>() : nullptr;
		if (!Listener || !Controller->PlayerState || WDPing::GetTeam(Controller->PlayerState) != Team)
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

EWDPingKind UWDPingSubsystem::Classify(AActor* HitActor, const FVector& Location, FGenericTeamId PingerTeam, AActor*& OutTarget) const
{
	OutTarget = nullptr;

	// 작은 목표물은 근처에 닿은 핑도 가리킨다
	for (const TWeakObjectPtr<AActor>& Entry : SnapTargets)
	{
		AActor* Actor = Entry.Get();
		const IWDPingTarget* Snap = Cast<IWDPingTarget>(Actor);
		if (!Snap || !Snap->IsPingMarkable())
		{
			continue;
		}
		const EWDPingKind Kind = Snap->GetPingKind(PingerTeam);
		if (Kind != EWDPingKind::Location
			&& (Actor == HitActor || FVector::DistSquared(Actor->GetActorLocation(), Location) < FMath::Square(Snap->GetPingSnapRadius())))
		{
			OutTarget = Actor;
			return Kind;
		}
	}

	// 무기 등 부착물을 맞힌 것은 들고 있는 쪽에 친 것으로 센다
	for (AActor* Actor = HitActor; Actor; Actor = Actor->GetAttachParentActor())
	{
		const IWDPingTarget* PingTarget = Cast<IWDPingTarget>(Actor);
		const EWDPingKind Kind = PingTarget && PingTarget->IsPingMarkable() ? PingTarget->GetPingKind(PingerTeam) : EWDPingKind::Location;
		if (Kind != EWDPingKind::Location)
		{
			OutTarget = Actor;
			return Kind;
		}
	}
	return EWDPingKind::Location;
}

bool UWDPingSubsystem::CanSee(const APlayerState& Pinger, const FVector& ViewLocation, const FVector& Location, const AActor& Target) const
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
