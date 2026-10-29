// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Comms/WDChatTypes.h"
#include "Game/WDKillfeedEntry.h"
#include "UI/WDHUDElementWidget.h"
#include "WDHUDFeedElements.generated.h"

class AWDPlayerController;
class UVerticalBox;

/** Recent kills, newest last, fading out after a while. Top right. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDKillfeedWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float EntryLifetime = 6.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	int32 MaxEntries = 5;

	/** Gets one row per entry. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> EntryBox;

private:
	struct FEntry
	{
		TWeakObjectPtr<UWidget> Row;
		double Time = 0.0;
	};

	void HandleKillfeedEntry(const FWDKillfeedEntry& Entry);
	/** Fades the last second of each row and removes expired ones. */
	void UpdateEntries();
	UWidget* MakeRow(const FWDKillfeedEntry& Entry);

	TArray<FEntry> Entries;
	FTimerHandle FadeTimer;
};

/**
 * The latest chat messages at the left edge, newest last, each fading out after a while. Hidden while the chat box
 * (UWDChatWidget) is open, as it shows the messages itself in the same place.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDChatLogWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0", Units = "s"))
	float LineLifetime = 10.f;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "1"))
	int32 MaxLines = 6;

	/** Gets one line per message. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> LineBox;

private:
	struct FLine
	{
		TWeakObjectPtr<UWidget> Row;
		double Time = 0.0;
	};

	void HandleChatReceived(const FWDChatMessage& Message);
	void HandleInputOpenChanged(bool bOpen);
	/** Fades the last second of each line and removes expired ones. */
	void UpdateLines();

	TArray<FLine> Lines;
	FTimerHandle FadeTimer;
};

/**
 * Frame rate, frame time, game, render and GPU times and the ping, beside the minimap, while the player has it on
 * (the debug stats key, F3; remembered in UWDGameUserSettings). Read on a timer only while shown.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDDebugStatsWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	/** Also the span the frame rate is averaged over. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.05", Units = "s"))
	float UpdateInterval = 0.25f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> StatsPanel;

	/** Frame rate and frame time. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> FrameText;

	/** Game, render and GPU times. */
	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ThreadText;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NetText;

private:
	/** Shows or hides the overlay as the settings say, and runs the timer only while shown. */
	void HandleDebugStatsToggled();
	void Refresh();

	uint64 LastFrameCounter = 0;
	double LastRefreshTime = 0.0;
	FTimerHandle UpdateTimer;
};

/** Short messages for the player (AWDPlayerController::ShowNotice), the latest one for NoticeDuration. Upper centre. */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDNoticeWidget : public UWDHUDElementWidget
{
	GENERATED_BODY()

protected:
	virtual void BuildDefaultLayout(UCanvasPanel& Root) override;
	virtual void BindController(AWDPlayerController& Controller) override;
	virtual void UnbindController(AWDPlayerController& Controller) override;
	virtual void NativeDestruct() override;

	UPROPERTY(EditDefaultsOnly, Category = "HUD", meta = (ClampMin = "0.5", Units = "s"))
	float NoticeDuration = 5.f;

	UPROPERTY(BlueprintReadOnly, Category = "HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> NoticeText;

private:
	void HandleNotice(const FText& Message);
	void HideNotice();

	FTimerHandle HideTimer;
};
