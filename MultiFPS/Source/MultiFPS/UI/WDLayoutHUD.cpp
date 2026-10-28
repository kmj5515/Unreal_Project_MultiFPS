// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDLayoutHUD.h"
#include "GameFramework/PlayerController.h"
#include "UI/WDGameLayout.h"

namespace WDLayoutHUDStyle
{
	// Over the HUD and the vehicle panel
	constexpr int32 GameLayoutZOrder = 10;
}

AWDLayoutHUD::AWDLayoutHUD()
{
	GameLayoutClass = UWDGameLayout::StaticClass();
}

void AWDLayoutHUD::BeginPlay()
{
	Super::BeginPlay();

	if (PlayerOwner && PlayerOwner->IsLocalController() && GameLayoutClass)
	{
		GameLayout = CreateWidget<UWDGameLayout>(PlayerOwner, GameLayoutClass);
		if (GameLayout)
		{
			GameLayout->AddToViewport(WDLayoutHUDStyle::GameLayoutZOrder);
			GameLayout->ActivateWidget();
		}
	}
}

void AWDLayoutHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (GameLayout)
	{
		GameLayout->DeactivateWidget();
		GameLayout->RemoveFromParent();
		GameLayout = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void AWDLayoutHUD::ToggleMenu(TSubclassOf<UCommonActivatableWidget> MenuClass)
{
	if (!GameLayout || !MenuClass)
	{
		return;
	}
	if (UCommonActivatableWidget* OpenMenu = GameLayout->FindWidget(MenuClass))
	{
		OpenMenu->DeactivateWidget();
	}
	else
	{
		GameLayout->PushWidget(EWDUILayer::Menu, MenuClass);
	}
}

UCommonActivatableWidget* AWDLayoutHUD::PushMenu(TSubclassOf<UCommonActivatableWidget> MenuClass)
{
	return GameLayout && MenuClass ? GameLayout->PushWidget(EWDUILayer::Menu, MenuClass) : nullptr;
}
