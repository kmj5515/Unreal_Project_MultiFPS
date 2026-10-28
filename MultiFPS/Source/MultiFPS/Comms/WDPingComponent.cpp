// Copyright Epic Games, Inc. All Rights Reserved.

#include "Comms/WDPingComponent.h"
#include "Character/WDCharacter.h"
#include "Comms/WDPingSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Player/WDPlayerState.h"
#include "Sound/SoundBase.h"

namespace WDPing
{
	/** The pawn the player pings from, or null while they have no living one. */
	const APawn* GetLivingPawn(const AController& Controller)
	{
		const APawn* Pawn = Controller.GetPawn();
		const AWDCharacter* Character = Cast<AWDCharacter>(Pawn);
		return Pawn && !(Character && Character->IsDead()) ? Pawn : nullptr;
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

	// Past the player's own body, weapon and vehicle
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
	const AController* Controller = GetOwner<AController>();
	AWDPlayerState* Pinger = Controller ? Controller->GetPlayerState<AWDPlayerState>() : nullptr;
	const APawn* Pawn = Controller ? WDPing::GetLivingPawn(*Controller) : nullptr;
	UWDPingSubsystem* Subsystem = GetWorld()->GetSubsystem<UWDPingSubsystem>();
	if (Pinger && Pawn && Subsystem)
	{
		Subsystem->Ping(Pinger, Pawn->GetPawnViewLocation(), Location, HitActor);
	}
}

void UWDPingComponent::ClientReceivePing_Implementation(const FWDPing& Ping)
{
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

void UWDPingComponent::ClientClearPing_Implementation(AWDPlayerState* Pinger)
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
