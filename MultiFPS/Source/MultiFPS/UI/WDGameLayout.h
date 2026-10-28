// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "CommonActivatableWidget.h"
#include "WDGameLayout.generated.h"

class UCommonActivatableWidgetStack;

/** Where a screen goes in the game layout. Later layers draw over earlier ones. */
UENUM(BlueprintType)
enum class EWDUILayer : uint8
{
	/** Screens that sit over the HUD and keep game controls, such as a map overlay. */
	Game,
	/** Menus that take the cursor and stop game input while open, such as the shop. */
	Menu,
};

/**
 * Root of the local player's UMG, one per player and owned by AWDHUD. Stacks a CommonUI activatable stack per
 * EWDUILayer; screens are pushed onto a layer and leave it by deactivating themselves.
 *
 * The layout itself is active while it is on screen and asks for game input: mouse captured, cursor hidden. A
 * pushed screen that asks for something else (menus ask for the cursor) wins while it is open, and CommonUI goes
 * back to the layout's input as soon as the last one closes.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead; it must bind a stack per layer by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDGameLayout : public UCommonActivatableWidget
{
	GENERATED_BODY()

public:
	UWDGameLayout(const FObjectInitializer& ObjectInitializer);

	UCommonActivatableWidgetStack* GetLayer(EWDUILayer Layer) const;

	/** Creates a screen of WidgetClass on Layer and activates it. */
	template <typename WidgetT = UCommonActivatableWidget>
	WidgetT* PushWidget(EWDUILayer Layer, TSubclassOf<UCommonActivatableWidget> WidgetClass)
	{
		return Cast<WidgetT>(PushWidgetInternal(Layer, WidgetClass));
	}

	/** The active screen of WidgetClass on any layer, or null. */
	UCommonActivatableWidget* FindWidget(TSubclassOf<UCommonActivatableWidget> WidgetClass) const;

	virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;

protected:
	virtual void NativeOnInitialized() override;

	UPROPERTY(BlueprintReadOnly, Category = "Layout", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> GameLayer;

	UPROPERTY(BlueprintReadOnly, Category = "Layout", meta = (BindWidget))
	TObjectPtr<UCommonActivatableWidgetStack> MenuLayer;

private:
	void BuildDefaultLayout();
	UCommonActivatableWidget* PushWidgetInternal(EWDUILayer Layer, TSubclassOf<UCommonActivatableWidget> WidgetClass);
};
