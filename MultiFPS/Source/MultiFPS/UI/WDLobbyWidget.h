// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDMenuWidget.h"
#include "WDLobbyWidget.generated.h"

class AGameStateBase;
class AWDLobbyGameState;
class UButton;
class UCommonActivatableWidget;
class UPanelWidget;
class UTextBlock;
class UWDSettingChoiceWidget;

/**
 * The lobby screen: the players' team and the bots they face, the map (the leader picks it), what the lobby waits for
 * or how long until a full team's match starts, and the buttons to start the match (leader), open the settings and
 * leave for the main menu. Bots take the players' empty places in the match.
 * Follows AWDLobbyGameState::OnLobbyChanged; only the countdown ticks, a few times a second while it runs.
 * Stays open; Escape does not close it.
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name; a text per player goes into PlayerList.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDLobbyWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDLobbyWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY(EditDefaultsOnly, Category = "Lobby")
	TSubclassOf<UWDSettingChoiceWidget> ChoiceClass;

	/** Opened over the lobby by the settings button. */
	UPROPERTY(EditDefaultsOnly, Category = "Lobby")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> MapRow;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> PlayerList;

	/** What the lobby waits for, the countdown, or that the match is starting. */
	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> StartButton;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> LeaveButton;

private:
	void BuildDefaultLayout();
	/** Follows the lobby state, which a client may only get after the screen opens. */
	void WatchGameState(AGameStateBase* NewGameState);
	void Refresh();
	void RefreshStatus();

	void HandleMapChanged(int32 Index);
	UFUNCTION()
	void HandleStartClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleLeaveClicked();

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> MapChoice;

	TWeakObjectPtr<AWDLobbyGameState> LobbyState;
	FDelegateHandle GameStateSetHandle;
	/** Updates the status while the countdown runs. */
	FTimerHandle CountdownTimer;
};
