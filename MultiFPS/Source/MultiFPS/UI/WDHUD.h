// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDLayoutHUD.h"
#include "WDHUD.generated.h"

class AGameStateBase;
class AWDCharacter;
class AWDGameState;
class UCommonActivatableWidget;
class UWDPlayerHUDWidget;

/**
 * Puts the local player's UMG on screen: the HUD (UWDPlayerHUDWidget, which follows the player's state through
 * events) besides the game layout (AWDLayoutHUD) that menus such as the loadout and the map open on.
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDHUD : public AWDLayoutHUD
{
	GENERATED_BODY()

public:
	AWDHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Opens the buy menu, or closes it when open. */
	void ToggleBuyMenu() { ToggleMenu(BuyMenuClass); }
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
	TSubclassOf<UCommonActivatableWidget> BuyMenuClass;

	/** Opened on the menu layer by the map key. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> MapClass;

	/** Opened on the menu layer by the menu key: settings, leaving the match. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> GameMenuClass;

	/** Opened on the menu layer by the chat key. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> ChatClass;

	/** Opened on the menu layer for the agent select phase; it closes itself. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> AgentSelectClass;

private:
	/** Follows the game state's phase, from when it arrives. */
	void HandleGameStateSet(AGameStateBase* GameState);
	void HandlePhaseChanged(AWDGameState* GameState);

	UPROPERTY(Transient)
	TObjectPtr<UWDPlayerHUDWidget> PlayerHUD;

	TWeakObjectPtr<AWDGameState> BoundGameState;
};
