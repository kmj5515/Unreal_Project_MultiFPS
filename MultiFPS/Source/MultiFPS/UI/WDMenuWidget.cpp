// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMenuWidget.h"
#include "Components/TextBlock.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "Input/UIActionBindingHandle.h"
#include "Input/WDInputConfig.h"
#include "Player/WDPlayerController.h"

UWDMenuWidget::UWDMenuWidget(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	CloseKeys = { EKeys::Escape, EKeys::Gamepad_FaceButton_Right };

	// Takes focus itself when nothing inside can, so the close keys keep working
	SetIsFocusable(true);
}

TOptional<FUIInputConfig> UWDMenuWidget::GetDesiredInputConfig() const
{
	// Free cursor; game input stops until the menu closes
	return FUIInputConfig(ECommonInputMode::Menu, EMouseCaptureMode::NoCapture, EMouseLockMode::DoNotLock, false);
}

void UWDMenuWidget::NativeOnActivated()
{
	GatherCloseKeys();

	Super::NativeOnActivated();
}

FReply UWDMenuWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (!InKeyEvent.IsRepeat() && ActiveCloseKeys.Contains(InKeyEvent.GetKey()))
	{
		DeactivateWidget();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

FReply UWDMenuWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	return FReply::Handled();
}

void UWDMenuWidget::GatherCloseKeys()
{
	ActiveCloseKeys.Reset();

	// The toggle key first, wherever the player has mapped it
	const AWDPlayerController* Controller = GetOwningPlayer<AWDPlayerController>();
	const UWDPlayerInputConfig* Config = Controller ? Controller->GetInputConfig() : nullptr;
	const UInputAction* ToggleAction = Config ? GetToggleAction(*Config) : nullptr;
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	const UEnhancedInputLocalPlayerSubsystem* InputSubsystem = LocalPlayer ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	if (ToggleAction && InputSubsystem)
	{
		for (const FKey& Key : InputSubsystem->QueryKeysMappedToAction(ToggleAction))
		{
			ActiveCloseKeys.AddUnique(Key);
		}
	}
	for (const FKey& Key : CloseKeys)
	{
		ActiveCloseKeys.AddUnique(Key);
	}

	if (CloseHintText)
	{
		TArray<FText> KeyNames;
		for (const FKey& Key : ActiveCloseKeys)
		{
			// Only the keyboard ones; the hint is for whoever has the keyboard
			if (!Key.IsGamepadKey())
			{
				KeyNames.Add(Key.GetDisplayName());
			}
		}
		CloseHintText->SetText(FText::Format(NSLOCTEXT("WDMenu", "CloseHint", "Close: {0}"),
			FText::Join(NSLOCTEXT("WDMenu", "KeySeparator", " / "), KeyNames)));
	}
}
