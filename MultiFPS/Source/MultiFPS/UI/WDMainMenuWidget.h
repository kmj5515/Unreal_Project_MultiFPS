// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/SlateEnums.h"
#include "UI/WDMenuWidget.h"
#include "WDMainMenuWidget.generated.h"

class UButton;
class UCommonActivatableWidget;
class UEditableTextBox;
class UTextBlock;
class UWDProfileWidget;

/**
 * The main menu: host a game (opens the lobby as a listen server), join one by address, the settings screen and
 * quitting, beside the local profile. Shows why the last connection failed (UWDGameInstance). Stays open; Escape
 * does not close it.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMainMenuWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDMainMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	/** Opened over the menu by the settings button. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> HostButton;

	/** The address to join, e.g. 192.168.0.10 or 192.168.0.10:7777. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> AddressBox;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> JoinButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> QuitButton;

	/** The player's name, level and record. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UWDProfileWidget> ProfilePanel;

	/** Why the last connection failed, or what is happening now. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

private:
	void BuildDefaultLayout();
	void ShowMessage(const FText& Message, const FLinearColor& Color);

	UFUNCTION()
	void HandleHostClicked();
	UFUNCTION()
	void HandleJoinClicked();
	UFUNCTION()
	void HandleAddressCommitted(const FText& InText, ETextCommit::Type CommitMethod);
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleQuitClicked();
};
