// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "WDInputSettings.generated.h"

class UWDAircraftInputConfig;
class UWDCharacterInputConfig;
class UWDGroundVehicleInputConfig;
class UWDPlayerInputConfig;

/**
 * Project-wide input configs, under Project Settings > Game > MultiFPS Input and saved to DefaultInput.ini.
 * A class can override its config with its own InputConfig property.
 */
UCLASS(Config = Input, DefaultConfig, meta = (DisplayName = "MultiFPS Input"))
class MULTIFPS_API UWDInputSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UWDPlayerInputConfig> PlayerInput;

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UWDCharacterInputConfig> CharacterInput;

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UWDGroundVehicleInputConfig> GroundVehicleInput;

	UPROPERTY(Config, EditAnywhere, Category = "Input")
	TSoftObjectPtr<UWDAircraftInputConfig> AircraftInput;
};
