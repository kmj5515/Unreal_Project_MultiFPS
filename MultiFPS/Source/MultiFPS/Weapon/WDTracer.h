// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDTracer.generated.h"

class UStaticMesh;
class UStaticMeshComponent;

/**
 * A glowing streak riding a bullet. UWDBallistics moves it with the bullet and removes it when the bullet stops.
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

	/** Puts the streak's head at Head, trailing back along Direction. Hidden until the bullet has flown its length. */
	void PlaceHead(const FVector& Head, const FVector& Direction, float Flown);

	/** How far a bullet flies before its tracer, which leaves the muzzle, has joined the bullet's path. */
	static constexpr float ConvergeDistance = 2000.f;

protected:
	UPROPERTY(VisibleAnywhere, Category = "Tracer")
	TObjectPtr<UStaticMeshComponent> Mesh;

private:
	float HalfLength = 0.f;
};
