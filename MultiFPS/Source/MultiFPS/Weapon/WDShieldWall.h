// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDShieldWall.generated.h"

class UStaticMeshComponent;

/**
 * A wall an agent puts down (AWDShieldDevice): it stops everyone and every bullet (WDWeaponHits::ImpenetrableTag)
 * until its life span runs out. Spawned by the server and replicated; the next round clears it away.
 */
UCLASS()
class MULTIFPS_API AWDShieldWall : public AActor
{
	GENERATED_BODY()

public:
	AWDShieldWall();

	/** Thickness along the actor's forward, width and height; it stands on the actor's location. */
	UPROPERTY(EditDefaultsOnly, Category = "Shield", meta = (Units = "cm"))
	FVector Size = FVector(20.f, 300.f, 200.f);

	virtual void OnConstruction(const FTransform& Transform) override;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Shield")
	TObjectPtr<UStaticMeshComponent> Mesh;
};
