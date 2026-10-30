// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "WDShellCasing.generated.h"

class UBoxComponent;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * 무기에서 튀어나온 탄피. 떨어져 월드에 튕기고 캐릭터는 통과하다 사라진다.
 *
 * 머신마다 로컬이며 복제하지 않는다.
 */
UCLASS(NotBlueprintable)
class MULTIFPS_API AWDShellCasing : public AActor
{
	GENERATED_BODY()

public:
	AWDShellCasing();

	/**
	 * Z축으로 누운 Mesh를 액터의 X축으로 눕혀 보여 주고 던진다.
	 * AngularVelocity는 deg/s.
	 */
	void Eject(UStaticMesh* Mesh, const FVector& Velocity, const FVector& AngularVelocity);

protected:
	/** Eject에서 메시에 맞춘다. */
	UPROPERTY(VisibleAnywhere, Category = "Shell")
	TObjectPtr<UBoxComponent> Collision;

	UPROPERTY(VisibleAnywhere, Category = "Shell")
	TObjectPtr<UStaticMeshComponent> Mesh;
};
