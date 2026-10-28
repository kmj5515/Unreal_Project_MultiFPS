// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Comms/WDChatTypes.h"
#include "Types/SlateEnums.h"
#include "UI/WDMenuWidget.h"
#include "WDChatWidget.generated.h"

class UEditableTextBox;
class UTextBlock;
class UVerticalBox;
class UWDChatComponent;

/**
 * The chat box, opened by the chat key (Enter) on AWDHUD's menu layer: the recent messages above a line to type in,
 * on the channel the player sent on last. Enter sends and closes, Tab cycles the channel (all, team, squad), Escape
 * closes without sending. The HUD's chat log steps aside while it is open (UWDChatComponent::SetInputOpen).
 *
 * Without a designer layout the widget builds a default one in code. A Blueprint subclass can supply its own
 * layout instead and bind any of the BindWidgetOptional widgets by name.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDChatWidget : public UWDMenuWidget
{
	GENERATED_BODY()

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;

	/** How many of the latest messages show above the line. */
	UPROPERTY(EditDefaultsOnly, Category = "Chat", meta = (ClampMin = "1"))
	int32 ShownMessages = 12;

	/** Gets one line per message, oldest first. */
	UPROPERTY(BlueprintReadOnly, Category = "Chat", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> HistoryBox;

	/** The channel the line goes to. */
	UPROPERTY(BlueprintReadOnly, Category = "Chat", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> ChannelText;

	UPROPERTY(BlueprintReadOnly, Category = "Chat", meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> InputBox;

	UPROPERTY(BlueprintReadOnly, Category = "Chat", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> HintText;

private:
	void BuildDefaultLayout();

	UFUNCTION()
	void HandleTextChanged(const FText& NewText);
	UFUNCTION()
	void HandleTextCommitted(const FText& NewText, ETextCommit::Type CommitMethod);
	void HandleChatReceived(const FWDChatMessage& Message);

	void AddLine(const FWDChatMessage& Message);
	void RefreshChannel();
	UWDChatComponent* GetChat() const;

	EWDChatChannel Channel = EWDChatChannel::Team;
};
