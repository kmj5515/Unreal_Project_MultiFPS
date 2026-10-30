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

	// 안에서 포커스를 받을 곳이 없으면 스스로 받아 닫기 키가 계속 동작하게 한다
	SetIsFocusable(true);
}

TOptional<FUIInputConfig> UWDMenuWidget::GetDesiredInputConfig() const
{
	// 커서를 풀고 메뉴가 닫힐 때까지 게임 입력을 멈춘다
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

	// 토글 키가 먼저, 플레이어가 어디에 매핑했든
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
			// 키보드 키만. 힌트는 키보드를 쥔 사람용
			if (!Key.IsGamepadKey())
			{
				KeyNames.Add(Key.GetDisplayName());
			}
		}
		CloseHintText->SetText(FText::Format(NSLOCTEXT("WDMenu", "CloseHint", "Close: {0}"),
			FText::Join(NSLOCTEXT("WDMenu", "KeySeparator", " / "), KeyNames)));
	}
}
