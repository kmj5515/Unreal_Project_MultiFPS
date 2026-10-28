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

	/** Held to walk slowly and silently. */
	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> WalkAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Movement")
	TObjectPtr<UInputAction> CrouchAction;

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
	/** The use key, held to defuse the bomb. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> InteractAction;

	/** Drops the weapon or bomb in hand. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> DropAction;

	/** Held to show the scoreboard. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ScoreboardAction;

	/** Opens and closes the buy menu. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> ShopAction;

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

	/** One action per EWDWeaponSlot, in slot order: the arms, the bomb, then the abilities. */
	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TArray<TObjectPtr<UInputAction>> SlotActions;
};

