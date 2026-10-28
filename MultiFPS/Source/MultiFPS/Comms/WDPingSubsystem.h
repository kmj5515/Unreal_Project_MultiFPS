// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Comms/WDPingTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDPingSubsystem.generated.h"

class AWDPlayerState;

/**
 * Server: the pings in play, one per player. Decides what a ping marks, holds back spam, and sends each ping to the
 * pinger's team (UWDPingComponent::ClientReceivePing). Players ping through their controller's UWDPingComponent;
 * bots call out the enemies they find (PingEnemy).
 */
UCLASS()
class MULTIFPS_API UWDPingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/**
	 * Pinger marks Location, on HitActor when it hit one, seen from ViewLocation. An enemy or vehicle the view does
	 * not reach is marked as a spot. Pinging their own spot again takes it down. False when held back as spam.
	 */
	bool Ping(AWDPlayerState* Pinger, const FVector& ViewLocation, const FVector& Location, AActor* HitActor);

	/** Pinger, a bot, calls out Enemy unless someone in its team already marks them or it called out one lately. */
	void PingEnemy(AWDPlayerState* Pinger, AActor* Enemy);

	/** The farthest a player can ping. */
	static constexpr float MaxDistance = 100000.f;

private:
	struct FActivePing
	{
		FWDPing Ping;
		double ExpireTime = 0.0;
		/** When this player's last few pings went out, for the spam limit. */
		TArray<double, TInlineAllocator<4>> RecentTimes;
	};

	/** Pinger's entry, made on first use; drops entries of players who left. */
	FActivePing& FindOrAddEntry(AWDPlayerState* Pinger);
	/** Under the spam limit at Now; records the ping when it is. */
	static bool ConsumeAllowance(FActivePing& Entry, double Now);

	/** Sends Ping to the pinger's team; null takes the pinger's ping down. */
	void Broadcast(AWDPlayerState& Pinger, const FWDPing* Ping) const;

	/** What a ping hitting HitActor at Location marks for Pinger, and the soldier or bomb to follow; null OutTarget for a spot. */
	EWDPingKind Classify(AActor* HitActor, const FVector& Location, const AWDPlayerState& Pinger, AActor*& OutTarget) const;

	/** Nothing but Target, or the pinger's own pawn and vehicle, stands between ViewLocation and Location. */
	bool CanSee(const AWDPlayerState& Pinger, const FVector& ViewLocation, const FVector& Location, const AActor& Target) const;

	TMap<TWeakObjectPtr<AWDPlayerState>, FActivePing> Pings;

	/** When each team's bots last called out an enemy. */
	TMap<int32, double> LastBotCalloutTimes;
};
