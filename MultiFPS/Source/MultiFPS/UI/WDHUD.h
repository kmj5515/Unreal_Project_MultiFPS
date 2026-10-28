// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDLayoutHUD.h"
#include "WDHUD.generated.h"

class AWDCharacter;
class UCommonActivatableWidget;
class UWDPlayerHUDWidget;
class UWDVehicleHUDWidget;

/**
 * Puts the local player's UMG on screen: the HUD (UWDPlayerHUDWidget, which follows the player's state through
 * events) besides the game layout (AWDLayoutHUD) that screens such as the vehicle shop open on. The map opens by itself as the deploy
 * screen when the local player dies; it and a loadout screen opened from it close again when they respawn.
 *
 * Also owns the vehicle panel: while the local player is aboard a vehicle it shows the UMG widget the vehicle
 * names, created when they get in and removed when they get out. Driven by possession and seat events, not polled.
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDHUD : public AWDLayoutHUD
{
	GENERATED_BODY()

public:
	AWDHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Opens the vehicle shop, or closes it when open. */
	void ToggleVehicleShop() { ToggleMenu(VehicleShopClass); }
	/** Opens the squad menu, or closes it when open. */
	void ToggleSquadMenu() { ToggleMenu(SquadMenuClass); }
	/** Opens the loadout screen, or closes it when open. */
	void ToggleLoadout() { ToggleMenu(LoadoutClass); }
	/** Opens the map, or closes it when open. */
	void ToggleMap() { ToggleMenu(MapClass); }
	/** Opens the game menu, or closes it when open. */
	void ToggleGameMenu() { ToggleMenu(GameMenuClass); }
	/** Opens the chat box; it closes itself. */
	void OpenChat();
protected:
	/** The HUD: vitals, weapon, crosshair, killfeed, match status and the rest. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UWDPlayerHUDWidget> PlayerHUDClass;

	/** Opened on the menu layer by the shop key. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> VehicleShopClass;

	/** Opened on the menu layer by the squad key. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> SquadMenuClass;

	/** Opened on the menu layer by the loadout key, and from the deploy screen. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> LoadoutClass;

	/** Opened on the menu layer by the map key, and as the deploy screen on death. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> MapClass;

	/** Opened on the menu layer by the menu key: settings, leaving the match. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> GameMenuClass;

	/** Opened on the menu layer by the chat key. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> ChatClass;

private:
	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	void HandleSeatAssignmentChanged(AWDCharacter* Character);
	/** Opens the deploy screen for the next life. */
	void HandleCharacterDied(AWDCharacter* Character);
	UFUNCTION()
	void HandleHUDVehicleDestroyed(AActor* DestroyedActor);

	/** Follows the seat changes of the local player's character, which stays seated while the controller drives. */
	void WatchCharacter(AWDCharacter* Character);
	/** Works out which vehicle the local player is aboard and shows its panel. */
	void RefreshVehicleHUD();
	void SetHUDVehicle(AActor* NewVehicle);

	TWeakObjectPtr<AWDCharacter> WatchedCharacter;
	FDelegateHandle SeatAssignmentChangedHandle;
	FDelegateHandle DiedHandle;
	/** The menus open now came with a death, so the next spawn closes them. */
	bool bDeployScreenOpen = false;

	TWeakObjectPtr<AActor> HUDVehicle;
	UPROPERTY(Transient)
	TObjectPtr<UWDVehicleHUDWidget> VehicleWidget;

	UPROPERTY(Transient)
	TObjectPtr<UWDPlayerHUDWidget> PlayerHUD;
};
