// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "WDPingTypes.generated.h"

class AWDPlayerState;

/** What a ping marks, decided by the server from what it hit. */
UENUM()
enum class EWDPingKind : uint8
{
	/** A spot on the ground or a wall: go here, look here. */
	Location,
	/** An enemy soldier, or a vehicle with enemies in it. The marker follows them while they reach this machine. */
	Enemy,
	/** A vehicle without enemies in it. */
	Vehicle,
};

/** A ping one player put on the world, sent by the server to everyone in their team. */
USTRUCT()
struct FWDPing
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AWDPlayerState> Pinger;

	UPROPERTY()
	EWDPingKind Kind = EWDPingKind::Location;

	/** Where it was placed; an Enemy or Vehicle ping shows at its Target instead while the target is on this machine. */
	UPROPERTY()
	FVector_NetQuantize Location = FVector::ZeroVector;

	/** The enemy or vehicle marked; null for a Location ping, or when the target does not reach this machine. */
	UPROPERTY()
	TWeakObjectPtr<AActor> Target;

	/** Seconds it stays up. */
	UPROPERTY()
	float Lifetime = 0.f;

	/**
	 * Where to show it now: above its target while the target is on this machine, else where it was placed.
	 * False once a marked enemy is dead, as there is nothing left to point at.
	 */
	bool GetShownLocation(FVector& OutLocation) const;
};
