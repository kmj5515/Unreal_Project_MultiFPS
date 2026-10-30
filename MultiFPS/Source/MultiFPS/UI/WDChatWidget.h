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
 * 채팅 입력창. AWDHUD의 메뉴 레이어에서 채팅 키(Enter)로 열며, 최근 메시지를 입력줄 위에 보여주고 마지막에 보낸
 * 채널로 보낸다. Enter는 전송 후 닫기, Tab은 채널(전체, 팀) 전환, Escape는 전송 없이 닫기. 열려 있는 동안
 * HUD의 채팅 로그는 비켜난다(UWDChatComponent::SetInputOpen).
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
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

	/** 입력줄 위에 보이는 최근 메시지 수. */
	UPROPERTY(EditDefaultsOnly, Category = "Chat", meta = (ClampMin = "1"))
	int32 ShownMessages = 12;

	/** 메시지마다 한 줄을 만든다, 오래된 것부터. */
	UPROPERTY(BlueprintReadOnly, Category = "Chat", meta = (BindWidgetOptional))
	TObjectPtr<UVerticalBox> HistoryBox;

	/** 입력줄이 보내는 채널. */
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
