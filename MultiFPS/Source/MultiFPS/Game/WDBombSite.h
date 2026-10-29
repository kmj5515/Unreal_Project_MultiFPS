// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDBombSite.generated.h"

class UBoxComponent;

/**
 * Where attackers may plant the bomb (AWDBomb): the volume of a box placed in the level. Every machine loads it with
 * the level, so nothing about it replicates.
 */
UCLASS()
class MULTIFPS_API AWDBombSite : public AActor
{
	GENERATED_BODY()

public:
	AWDBombSite();

	/** The site's name players see, such as A or B. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Bomb Site")
	FText SiteName;

	/** Whether Location is inside the site's box. */
	bool Contains(const FVector& Location) const;

	/** The site Location is in, or null. */
	static AWDBombSite* FindAt(const UWorld* World, const FVector& Location);

	/** The level's sites in a fixed order, by name, the same on every machine. */
	static TArray<AWDBombSite*> GetAll(const UWorld* World);

	/** Whether the level has any site; without one there is no bomb. */
	static bool HasAny(const UWorld* World);

private:
	UPROPERTY(VisibleAnywhere, Category = "Bomb Site")
	TObjectPtr<UBoxComponent> Area;
};
