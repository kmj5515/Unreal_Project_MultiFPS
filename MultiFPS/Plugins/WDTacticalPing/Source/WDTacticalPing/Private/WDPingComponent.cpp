#include "WDPingComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "WDPingSubsystem.h"
#include "WDPingTarget.h"

namespace WDPing
{
	/** 플레이어가 핑을 찍는 기준 폰. 살아 있는 폰이 없으면 null(죽은 폰은 IWDPingTarget::IsPingMarkable이 false). */
	const APawn* GetLivingPawn(const AController& Controller)
	{
		const APawn* Pawn = Controller.GetPawn();
		const IWDPingTarget* PingTarget = Cast<IWDPingTarget>(Pawn);
		return Pawn && !(PingTarget && !PingTarget->IsPingMarkable()) ? Pawn : nullptr;
	}
}

UWDPingComponent::UWDPingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UWDPingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ExpireTimer);
	}
	Super::EndPlay(EndPlayReason);
}

void UWDPingComponent::RequestPing()
{
	const APlayerController* Controller = GetOwner<APlayerController>();
	const APawn* Pawn = Controller && Controller->IsLocalController() ? WDPing::GetLivingPawn(*Controller) : nullptr;
	if (!Pawn)
	{
		return;
	}

	FVector ViewLocation;
	FRotator ViewRotation;
	Controller->GetPlayerViewPoint(ViewLocation, ViewRotation);

	// 플레이어 자신의 몸과 무기는 지나친다
	FCollisionQueryParams Params(SCENE_QUERY_STAT(WDPing), false);
	Params.AddIgnoredActor(Pawn);
	Params.AddIgnoredActor(Pawn->GetAttachParentActor());
	TArray<AActor*> Attached;
	Pawn->GetAttachedActors(Attached, true, true);
	Params.AddIgnoredActors(Attached);

	FHitResult Hit;
	if (GetWorld()->LineTraceSingleByChannel(Hit, ViewLocation, ViewLocation + ViewRotation.Vector() * UWDPingSubsystem::MaxDistance, ECC_Visibility, Params))
	{
		ServerPing(Hit.ImpactPoint, Hit.GetActor());
	}
}

void UWDPingComponent::ServerPing_Implementation(FVector_NetQuantize Location, AActor* HitActor)
{
	// 클라이언트가 보낸 건 맞힌 곳뿐이다. 무엇을 가리키는지, 볼 수 있었는지는 서버가 폰 눈 위치에서 다시 정한다
	const AController* Controller = GetOwner<AController>();
	APlayerState* Pinger = Controller ? Controller->PlayerState.Get() : nullptr;
	const APawn* Pawn = Controller ? WDPing::GetLivingPawn(*Controller) : nullptr;
	UWDPingSubsystem* Subsystem = GetWorld()->GetSubsystem<UWDPingSubsystem>();
	if (Pinger && Pawn && Subsystem)
	{
		Subsystem->Ping(Pinger, Pawn->GetPawnViewLocation(), Location, HitActor);
	}
}

void UWDPingComponent::ClientReceivePing_Implementation(const FWDPing& Ping)
{
	const APlayerController* Controller = Cast<APlayerController>(GetOwner());
	if (Controller && Ping.Pinger.Get() != Controller->PlayerState && ReceiveFilter.IsBound() && !ReceiveFilter.Execute(Ping))
	{
		return;
	}
	Pings.RemoveAll([&Ping](const FShownPing& Shown) { return Shown.Ping.Pinger == Ping.Pinger; });
	Pings.Add({ Ping, GetWorld()->GetTimeSeconds() + Ping.Lifetime });

	USoundBase* Sound = Ping.Kind == EWDPingKind::Enemy && EnemyPingSound ? EnemyPingSound.Get() : PingSound.Get();
	if (UAudioComponent* Audio = UGameplayStatics::CreateSound2D(this, Sound))
	{
		Audio->SoundClassOverride = SoundClass;
		Audio->Play();
	}

	PruneExpired();
	OnPingsChanged.Broadcast();
}

void UWDPingComponent::ClientClearPing_Implementation(APlayerState* Pinger)
{
	if (Pings.RemoveAll([Pinger](const FShownPing& Shown) { return Shown.Ping.Pinger == Pinger; }) > 0)
	{
		PruneExpired();
		OnPingsChanged.Broadcast();
	}
}

void UWDPingComponent::PruneExpired()
{
	const double Now = GetWorld()->GetTimeSeconds();
	const int32 Removed = Pings.RemoveAll([Now](const FShownPing& Shown) { return Shown.ExpireTime <= Now; });

	double NextExpiry = TNumericLimits<double>::Max();
	for (const FShownPing& Shown : Pings)
	{
		NextExpiry = FMath::Min(NextExpiry, Shown.ExpireTime);
	}
	FTimerManager& Timers = GetWorld()->GetTimerManager();
	if (Pings.IsEmpty())
	{
		Timers.ClearTimer(ExpireTimer);
	}
	else
	{
		Timers.SetTimer(ExpireTimer, this, &ThisClass::PruneExpired, static_cast<float>(NextExpiry - Now));
	}

	if (Removed > 0)
	{
		OnPingsChanged.Broadcast();
	}
}
