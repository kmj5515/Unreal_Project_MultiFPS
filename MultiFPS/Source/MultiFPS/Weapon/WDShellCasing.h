// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDShellCasing.generated.h"

class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * A spent cartridge thrown out of a weapon. Falls and bounces off the world, passes through characters,
 * then disappears.
 *
 * Local to each machine; not replicated.
 */
UCLASS(NotBlueprintable)
class MULTIFPS_API AWDShellCasing : public AActor
{
	GENERATED_BODY()

public:
	AWDShellCasing();

	/**
	 * Shows Mesh, which lies along its Z axis, along the actor's X axis and throws it.
	 * AngularVelocity is in degrees per second.
	 */
	void Eject(UStaticMesh* Mesh, const FVector& Velocity, const FVector& AngularVelocity);

protected:
	/** Fitted around the mesh in Eject. */
	UPROPERTY(VisibleAnywhere, Category = "Shell")
	TObjectPtr<UBoxComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Shell")
	TObjectPtr<UStaticMeshComponent> Mesh;
};
