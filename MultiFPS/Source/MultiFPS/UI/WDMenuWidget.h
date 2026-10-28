// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "WDMenuWidget.generated.h"

class UInputAction;
class UTextBlock;
class UWDPlayerInputConfig;

/**
 * Base of the screens opened on AWDHUD's menu layer, such as the vehicle shop. Takes the cursor and stops game input
 * while open. Game input being off, the key that opened the menu reaches the menu and not the controller, so the
 * menu closes itself on that key's mappings and on CloseKeys, and names them in CloseHintText.
 *
 * Clicks beside the panel are swallowed so they cannot move focus to the game viewport, where the close keys
 * would stop reaching the menu.
 */
UCLASS(Abstract, meta = (DisableNativeTick))
class MULTIFPS_API UWDMenuWidget : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UWDMenuWidget(const FObjectInitializer& ObjectInitializer);

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

protected:
	/** Subclasses set up their content first, then call this, which moves focus to NativeGetDesiredFocusTarget. */
	virtual void NativeOnActivated() override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;

	/** The action whose key opens this menu; its keys close it too. */
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const { return nullptr; }

	/** Close the menu, besides the keys mapped to the toggle action. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TArray<FKey> CloseKeys;

	/** Names the keys that close the menu. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> CloseHintText;

private:
	/** The toggle action's keys and CloseKeys, named in CloseHintText. */
	void GatherCloseKeys();

	TArray<FKey> ActiveCloseKeys;
};
