// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDMenuWidget.h"
#include "WDGameMenuWidget.generated.h"

class UButton;
class UCommonActivatableWidget;

/**
 * The game menu, opened in a match with the menu key (Escape) on AWDHUD's menu layer: back to the game, the
 * settings screen (opened over it), leaving the match for the main menu, and quitting. The match goes on meanwhile.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDGameMenuWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDGameMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual const UInputAction* GetToggleAction(const UWDPlayerInputConfig& Config) const override;

	/** Opened over this menu by the settings button. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> ResumeButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	/** Votes for the team to give the match up. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SurrenderButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> LeaveButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> QuitButton;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleResumeClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleSurrenderClicked();
	UFUNCTION()
	void HandleLeaveClicked();
	UFUNCTION()
	void HandleQuitClicked();
};
