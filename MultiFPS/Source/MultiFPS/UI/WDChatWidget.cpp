// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDChatWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Comms/WDChatComponent.h"
#include "Components/Border.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Player/WDPlayerController.h"
#include "Player/WDPlayerState.h"
#include "UI/WDUIStyle.h"

#define LOCTEXT_NAMESPACE "WDChat"

void UWDChatWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();

	if (WidgetTree && !WidgetTree->RootWidget)
	{
		BuildDefaultLayout();
	}
	if (InputBox)
	{
		InputBox->OnTextChanged.AddUniqueDynamic(this, &ThisClass::HandleTextChanged);
		InputBox->OnTextCommitted.AddUniqueDynamic(this, &ThisClass::HandleTextCommitted);
	}
}

void UWDChatWidget::BuildDefaultLayout()
{
	using namespace WDUIStyle;

	UCanvasPanel* Root = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("Root"));
	WidgetTree->RootWidget = Root;

	UBorder* Background = MakePanel(*WidgetTree, HUDPanel, 8.f);
	if (UCanvasPanelSlot* PanelSlot = Root->AddChildToCanvas(Background))
	{
		PanelSlot->SetAnchors(FAnchors(0.f, ChatBottom));
		PanelSlot->SetAlignment(FVector2D(0.f, 1.f));
		PanelSlot->SetPosition(FVector2D(HUDMargin, 0.f));
		PanelSlot->SetAutoSize(true);
	}
	USizeBox* Width = WidgetTree->ConstructWidget<USizeBox>();
	Width->SetWidthOverride(ChatWidth);
	Background->SetContent(Width);
	UVerticalBox* Rows = WidgetTree->ConstructWidget<UVerticalBox>();
	Width->SetContent(Rows);

	HistoryBox = WidgetTree->ConstructWidget<UVerticalBox>();
	Rows->AddChildToVerticalBox(HistoryBox);

	UHorizontalBox* Line = WidgetTree->ConstructWidget<UHorizontalBox>();
	if (UVerticalBoxSlot* LineSlot = Rows->AddChildToVerticalBox(Line))
	{
		LineSlot->SetPadding(FMargin(0.f, RowSpacing, 0.f, 0.f));
	}
	ChannelText = MakeText(*WidgetTree, 13, Friendly);
	if (UHorizontalBoxSlot* ChannelSlot = Line->AddChildToHorizontalBox(ChannelText))
	{
		ChannelSlot->SetVerticalAlignment(VAlign_Center);
		ChannelSlot->SetPadding(FMargin(0.f, 0.f, 6.f, 0.f));
	}
	InputBox = MakeTextBox(*WidgetTree, 13);
	InputBox->SetHintText(LOCTEXT("InputHint", "Type a message"));
	if (UHorizontalBoxSlot* InputSlot = Line->AddChildToHorizontalBox(InputBox))
	{
		InputSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}

	HintText = MakeText(*WidgetTree, 10, DimText);
	HintText->SetText(LOCTEXT("KeyHint", "Enter: send    Tab: channel    Esc: close"));
	if (UVerticalBoxSlot* HintSlot = Rows->AddChildToVerticalBox(HintText))
	{
		HintSlot->SetPadding(FMargin(0.f, 4.f, 0.f, 0.f));
	}
}

void UWDChatWidget::NativeOnActivated()
{
	UWDChatComponent* Chat = GetChat();
	if (Chat)
	{
		Channel = Chat->GetLastChannel();
		Chat->OnChatReceived.AddUObject(this, &ThisClass::HandleChatReceived);
	}
	RefreshChannel();

	if (HistoryBox)
	{
		HistoryBox->ClearChildren();
		if (Chat)
		{
			const TArray<UWDChatComponent::FReceivedMessage>& History = Chat->GetHistory();
			for (int32 Index = FMath::Max(History.Num() - ShownMessages, 0); Index < History.Num(); ++Index)
			{
				AddLine(History[Index].Message);
			}
		}
	}
	if (InputBox)
	{
		InputBox->SetText(FText::GetEmpty());
	}
	if (Chat)
	{
		Chat->SetInputOpen(true);
	}

	Super::NativeOnActivated();
}

void UWDChatWidget::NativeOnDeactivated()
{
	if (UWDChatComponent* Chat = GetChat())
	{
		Chat->OnChatReceived.RemoveAll(this);
		Chat->SetInputOpen(false);
	}
	Super::NativeOnDeactivated();
}

UWidget* UWDChatWidget::NativeGetDesiredFocusTarget() const
{
	return InputBox ? InputBox.Get() : Super::NativeGetDesiredFocusTarget();
}

FReply UWDChatWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	// Ahead of the line, which would take Tab for focus and Escape for itself
	if (InKeyEvent.GetKey() == EKeys::Tab)
	{
		Channel = static_cast<EWDChatChannel>((static_cast<uint8>(Channel) + 1) % (static_cast<uint8>(EWDChatChannel::Squad) + 1));
		RefreshChannel();
		return FReply::Handled();
	}
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		DeactivateWidget();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

void UWDChatWidget::HandleTextChanged(const FText& NewText)
{
	if (NewText.ToString().Len() > UWDChatComponent::MaxLength)
	{
		InputBox->SetText(FText::FromString(NewText.ToString().Left(UWDChatComponent::MaxLength)));
	}
}

void UWDChatWidget::HandleTextCommitted(const FText& NewText, ETextCommit::Type CommitMethod)
{
	if (CommitMethod == ETextCommit::OnEnter)
	{
		if (UWDChatComponent* Chat = GetChat())
		{
			Chat->Send(Channel, NewText.ToString());
		}
		DeactivateWidget();
	}
	else if (CommitMethod == ETextCommit::OnCleared)
	{
		DeactivateWidget();
	}
}

void UWDChatWidget::HandleChatReceived(const FWDChatMessage& Message)
{
	AddLine(Message);
}

void UWDChatWidget::AddLine(const FWDChatMessage& Message)
{
	if (!HistoryBox)
	{
		return;
	}
	const AWDPlayerState* LocalState = GetOwningPlayerState<AWDPlayerState>();
	UWidget* Line = WDUIStyle::MakeChatLine(*WidgetTree, Message, LocalState ? LocalState->GetTeamIndex() : INDEX_NONE);
	if (UVerticalBoxSlot* LineSlot = HistoryBox->AddChildToVerticalBox(Line))
	{
		LineSlot->SetPadding(FMargin(0.f, 0.f, 0.f, 2.f));
	}
	while (HistoryBox->GetChildrenCount() > ShownMessages)
	{
		HistoryBox->RemoveChildAt(0);
	}
}

void UWDChatWidget::RefreshChannel()
{
	if (ChannelText)
	{
		ChannelText->SetText(FText::Format(LOCTEXT("Channel", "[{0}]"), WDUIStyle::GetChatChannelName(Channel)));
		ChannelText->SetColorAndOpacity(FSlateColor(Channel == EWDChatChannel::Squad ? WDUIStyle::SquadMark
			: Channel == EWDChatChannel::Team ? WDUIStyle::Friendly : WDUIStyle::Text));
	}
}

UWDChatComponent* UWDChatWidget::GetChat() const
{
	const AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>();
	return Controller ? Controller->GetChatComponent() : nullptr;
}

#undef LOCTEXT_NAMESPACE
