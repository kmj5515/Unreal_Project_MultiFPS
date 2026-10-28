// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "UObject/Interface.h"
#include "WDVehicleInterface.generated.h"

class UWDVehicleHealthComponent;
class UWDVehicleHUDWidget;
class UWDVehicleSeatComponent;

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UWDVehicleInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * Anything players can ride: ground vehicles and aircraft. Lets systems such as the HUD treat every vehicle the
 * same way without knowing its class.
 */
class MULTIFPS_API IWDVehicleInterface
{
	GENERATED_BODY()

public:
	virtual UWDVehicleSeatComponent* GetVehicleSeats() const = 0;
	virtual UWDVehicleHealthComponent* GetVehicleHealth() const = 0;

	/** Widget shown to the local player while aboard. None shows no vehicle HUD. */
	virtual TSubclassOf<UWDVehicleHUDWidget> GetHUDWidgetClass() const = 0;
	virtual FText GetVehicleDisplayName() const = 0;
};
