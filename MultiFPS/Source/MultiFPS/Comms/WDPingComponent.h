// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Comms/WDPingTypes.h"
#include "TimerManager.h"
#include "WDPingComponent.generated.h"

class AWDPlayerState;
class USoundBase;
class USoundClass;

DECLARE_MULTICAST_DELEGATE(FWDOnPingsChanged);

/**
 * On AWDPlayerController. The local player pings what they look at (RequestPing); the server works out what that
 * marks (UWDPingSubsystem) and sends it to the team, whose controllers keep the team's pings here, one per teammate,
 * until each runs out. The HUD draws GetPings and listens to OnPingsChanged.
 */
UCLASS(ClassGroup = (MultiFPS), meta = (BlueprintSpawnableComponent))
class MULTIFPS_API UWDPingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UWDPingComponent();

	/** Local: pings whatever the view points at, up to UWDPingSubsystem::MaxDistance away. */
	void RequestPing();

	/** A teammate's ping, replacing their last one. */
	UFUNCTION(Client, Reliable)
	void ClientReceivePing(const FWDPing& Ping);

	/** Pinger took their ping down. */
	UFUNCTION(Client, Reliable)
	void ClientClearPing(AWDPlayerState* Pinger);

	struct FShownPing
	{
		FWDPing Ping;
		/** On this machine's clock. */
		double ExpireTime = 0.0;
	};

	/** The team's live pings, one per pinger. Pingers are weak; skip any that left. */
	const TArray<FShownPing>& GetPings() const { return Pings; }

	/** A ping was added, replaced or removed. */
	FWDOnPingsChanged OnPingsChanged;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Played when a teammate's ping arrives; an enemy ping plays EnemyPingSound instead when set. */
	UPROPERTY(EditDefaultsOnly, Category = "Ping")
	TObjectPtr<USoundBase> PingSound;

	UPROPERTY(EditDefaultsOnly, Category = "Ping")
	TObjectPtr<USoundBase> EnemyPingSound;

	/** The ping sounds play in this class whatever their own, so they follow its volume (the interface's). */
	UPROPERTY(EditDefaultsOnly, Category = "Ping")
	TObjectPtr<USoundClass> SoundClass;

private:
	UFUNCTION(Server, Reliable)
	void ServerPing(FVector_NetQuantize Location, AActor* HitActor);

	/** Drops pings that ran out, then waits for the next one to run out. */
	void PruneExpired();

	TArray<FShownPing> Pings;
	FTimerHandle ExpireTimer;
};
