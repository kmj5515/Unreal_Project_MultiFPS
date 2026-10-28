// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Weapon/WDProjectile.h"
#include "WDFlashProjectile.generated.h"

/**
 * A flash grenade. When it goes off, the server blinds every character within FlashRadius who has a clear line to it,
 * the thrower and teammates too: longer the closer they are and the more they face it (AWDCharacter::Blind).
 */
UCLASS()
class MULTIFPS_API AWDFlashProjectile : public AWDProjectile
{
	GENERATED_BODY()

public:
	AWDFlashProjectile();

	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", Units = "cm"))
	float FlashRadius = 1500.f;

	/** Blindness right next to it, looking at it. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", Units = "s"))
	float MaxBlindTime = 5.f;

	/** Fraction of the blindness left at the edge of FlashRadius. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float MinDistanceFraction = 0.3f;

	/** Fraction of the blindness for one looking straight away from it; full at 60° off the view or less. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", ClampMax = "1"))
	float LookingAwayFraction = 0.25f;

	/** Blindness shorter than this is not applied at all. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", Units = "s"))
	float MinBlindTime = 0.5f;

	/** Bots within this hear the bang and come to look. */
	UPROPERTY(EditDefaultsOnly, Category = "Projectile|Flash", meta = (ClampMin = "0", Units = "cm"))
	float NoiseRange = 10000.f;

protected:
	virtual void Detonate() override;
};
