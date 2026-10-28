// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/SlateEnums.h"
#include "UI/WDMenuWidget.h"
#include "WDMainMenuWidget.generated.h"

class UButton;
class UCommonActivatableWidget;
class UEditableTextBox;
class UPanelWidget;
class UTextBlock;
class UWDProfileWidget;
class UWDSettingChoiceWidget;

/**
 * The main menu: host a game (opens the lobby as a listen server), join one by address or from the games found on
 * the local network (UWDSessionSubsystem), the settings screen and quitting, beside the local profile. Shows why the last connection failed (UWDGameInstance). Stays open; Escape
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
	virtual void NativeDestruct() override;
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

	/** Searches the local network for games. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> FindButton;

	/** Takes a choice of the games found, before its other children; shown once there are any. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> GameRow;

	/** Joins the game picked in GameRow. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> JoinGameButton;

	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UWDSettingChoiceWidget> ChoiceClass;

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
	void HandleGamesFound(bool bSucceeded);
	void HandleJoinGameFailed();

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> GameChoice;
	/** The player looked for games and has not heard how it went. */
	bool bSearchStarted = false;

	UFUNCTION()
	void HandleHostClicked();
	UFUNCTION()
	void HandleJoinClicked();
	UFUNCTION()
	void HandleAddressCommitted(const FText& InText, ETextCommit::Type CommitMethod);
	UFUNCTION()
	void HandleFindClicked();
	UFUNCTION()
	void HandleJoinGameClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleQuitClicked();
};
