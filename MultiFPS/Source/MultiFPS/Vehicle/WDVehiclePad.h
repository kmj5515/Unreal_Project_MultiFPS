// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "WDVehiclePad.generated.h"

class AWDVehiclePawn;
class UArrowComponent;

/**
 * Where a team's bought vehicles appear: a parking spot, a helipad or a runway start, told apart by PadType.
 * Place it where the vehicle's origin should be, facing the way the vehicle should face.
 * Always loaded, so a base far from every player can still take purchases.
 */
UCLASS()
class MULTIFPS_API AWDVehiclePad : public AActor
{
	GENERATED_BODY()

public:
	AWDVehiclePad();

	int32 GetTeam() const { return Team; }
	const FGameplayTag& GetPadType() const { return PadType; }

	/** Whether vehicles that need ItemPadType may appear here for InTeam. */
	bool Accepts(int32 InTeam, const FGameplayTag& ItemPadType) const;

	/** Server: spawns VehicleClass here. Null when something is in the way. */
	AWDVehiclePawn* SpawnVehicle(TSubclassOf<AWDVehiclePawn> VehicleClass) const;

protected:
	UPROPERTY(EditInstanceOnly, Category = "Pad", meta = (ClampMin = "0"))
	int32 Team = 0;

	UPROPERTY(EditInstanceOnly, Category = "Pad", meta = (Categories = "Vehicle.Pad"))
	FGameplayTag PadType;

#if WITH_EDITORONLY_DATA
	UPROPERTY()
	TObjectPtr<UArrowComponent> Arrow;
#endif
};
