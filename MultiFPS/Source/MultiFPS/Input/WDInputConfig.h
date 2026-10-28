// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "WDInputConfig.generated.h"

class UInputAction;
class UInputMappingContext;

/**
 * Input of one kind of controllable: the mapping context added while it is controlled and the actions its code binds.
 * The keys live in the mapping context asset, so rebinding needs no code change.
 */
UCLASS(Abstract, BlueprintType)
class MULTIFPS_API UWDInputConfig : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> MappingContext;
};

/** On foot: AWDCharacter. */
UCLASS()
class MULTIFPS_API UWDCharacterInputConfig : public UWDInputConfig
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> MoveAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> LookAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> JumpAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> SprintAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> CrouchAction;

	/** Axis: negative leans left. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> LeanAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> FireAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> AimAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> ReloadAction;

	/** Axis: the sign picks the next or previous weapon. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Weapon")
	TObjectPtr<UInputAction> CycleWeaponAction;
};

/** Whatever the player controls: AWDPlayerController. */
UCLASS()
class MULTIFPS_API UWDPlayerInputConfig : public UWDInputConfig
{
	GENERATED_BODY()

public:
	/** Enters and leaves vehicles, revives teammates and gives up while downed. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	/** Held to show the scoreboard. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ScoreboardAction;

	/** Opens and closes the vehicle shop. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ShopAction;

	/** Opens and closes the squad menu. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> SquadAction;

	/** Opens and closes the loadout screen. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> LoadoutAction;

	/** Opens and closes the map. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MapAction;

	/** Pings what the player looks at for their team. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> PingAction;

	/** Shows and hides the frame rate and timing overlay. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> DebugStatsAction;

	/** Opens the chat box. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ChatAction;

	/** Opens and closes the game menu (settings, leaving the match). */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MenuAction;

	/** One action per weapon slot on foot or seat in a vehicle, in slot order. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TArray<TObjectPtr<UInputAction>> SlotActions;
};

/** The driver's input shared by every vehicle: AWDVehiclePawn. */
UCLASS(Abstract)
class MULTIFPS_API UWDVehicleInputConfig : public UWDInputConfig
{
	GENERATED_BODY()

public:
	/** Switches between the third- and first-person camera. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Camera")
	TObjectPtr<UInputAction> ToggleCameraAction;

	/** Turns the camera around the vehicle; only bound on vehicles with free look. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Camera")
	TObjectPtr<UInputAction> LookAction;
};

/** AWDWheeledVehicle. */
UCLASS()
class MULTIFPS_API UWDGroundVehicleInputConfig : public UWDVehicleInputConfig
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Input|Driving")
	TObjectPtr<UInputAction> ThrottleAction;

	/** Reverses once stopped. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Driving")
	TObjectPtr<UInputAction> BrakeAction;

	/** Axis: negative steers left. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Driving")
	TObjectPtr<UInputAction> SteeringAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Driving")
	TObjectPtr<UInputAction> HandbrakeAction;
};

/** AWDAircraft. */
UCLASS()
class MULTIFPS_API UWDAircraftInputConfig : public UWDVehicleInputConfig
{
	GENERATED_BODY()

public:
	/** Axis: positive raises the throttle, negative lowers it. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Flight")
	TObjectPtr<UInputAction> ThrottleAction;

	/** Axis: negative yaws left. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Flight")
	TObjectPtr<UInputAction> YawAction;

	/** 2D mouse motion deflecting the virtual stick: X rolls, Y pitches. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Flight")
	TObjectPtr<UInputAction> StickAction;
};
