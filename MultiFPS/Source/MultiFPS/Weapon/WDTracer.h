// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDTracer.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * A glowing streak from the muzzle to where a bullet stopped. UWDShotEffects flies it and removes it at the end.
 * The mesh lies along its X axis.
 *
 * Local to each machine; not replicated.
 */
UCLASS(NotBlueprintable)
class MULTIFPS_API AWDTracer : public AActor
{
	GENERATED_BODY()

public:
	AWDTracer();

	void SetMesh(UStaticMesh* InMesh);

	/** Puts the streak's head at Head, trailing back along Direction. Hidden until it has flown its length. */
	void PlaceHead(const FVector& Head, const FVector& Direction, float Flown);

protected:
	UPROPERTY(VisibleAnywhere, Category = "Tracer")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	float HalfLength = 0.f;
};
