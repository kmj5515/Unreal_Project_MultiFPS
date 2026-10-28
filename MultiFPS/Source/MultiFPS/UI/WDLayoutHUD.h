// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "WDLayoutHUD.generated.h"

class UCommonActivatableWidget;
class UWDGameLayout;

/**
 * Puts the local player's game layout on screen, the root of their UMG screens, and opens screens on its menu layer.
 * Base of the match HUD (AWDHUD) and of the menu maps' HUD (AWDMenuHUD), so a screen such as the settings opens
 * the same way wherever it is.
 */
UCLASS(Abstract, Config = Game)
class MULTIFPS_API AWDLayoutHUD : public AHUD
{
	GENERATED_BODY()

public:
	AWDLayoutHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Opens MenuClass on the menu layer, or closes it when open. */
	void ToggleMenu(TSubclassOf<UCommonActivatableWidget> MenuClass);

	/** Opens MenuClass on the menu layer, over what is open; null without a layout. */
	UCommonActivatableWidget* PushMenu(TSubclassOf<UCommonActivatableWidget> MenuClass);

	UWDGameLayout* GetGameLayout() const { return GameLayout; }

protected:
	/** Root of the local player's UMG screens. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UWDGameLayout> GameLayoutClass;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWDGameLayout> GameLayout;
};
