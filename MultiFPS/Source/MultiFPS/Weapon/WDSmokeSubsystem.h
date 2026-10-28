// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WDSmokeSubsystem.generated.h"

class AWDSmokeProjectile;

/**
 * The smoke clouds in the world, each a sphere that grows and thins over its life, so sight tests can be blocked by
 * them. Players are hidden by the particles themselves; bots test through AWDCharacter::CanBeSeenFrom.
 */
UCLASS()
class MULTIFPS_API UWDSmokeSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(AWDSmokeProjectile* Smoke);
	void Unregister(AWDSmokeProjectile* Smoke);

	/** True if the line from From to To passes through a cloud, or starts or ends inside one. */
	bool BlocksSight(const FVector& From, const FVector& To) const;

private:
	TArray<TWeakObjectPtr<AWDSmokeProjectile>> Clouds;
};
