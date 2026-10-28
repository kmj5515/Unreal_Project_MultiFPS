// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUD.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/WDPlayerController.h"
#include "UI/WDGameLayout.h"
#include "UI/WDChatWidget.h"
#include "UI/WDGameMenuWidget.h"
#include "UI/WDLoadoutWidget.h"
#include "UI/WDMapWidget.h"
#include "UI/WDPlayerHUDWidget.h"

namespace WDHUDStyle
{
	// Under widgets that go in at the default order
	constexpr int32 PlayerHUDZOrder = -1;
}

AWDHUD::AWDHUD()
{
	PlayerHUDClass = UWDPlayerHUDWidget::StaticClass();
	LoadoutClass = UWDLoadoutWidget::StaticClass();
	MapClass = UWDMapWidget::StaticClass();
	GameMenuClass = UWDGameMenuWidget::StaticClass();
	ChatClass = UWDChatWidget::StaticClass();
}

void AWDHUD::OpenChat()
{
	const UWDGameLayout* Layout = GetGameLayout();
	if (Layout && ChatClass && !Layout->FindWidget(ChatClass))
	{
		PushMenu(ChatClass);
	}
}

void AWDHUD::BeginPlay()
{
	Super::BeginPlay();

	if (PlayerOwner && PlayerOwner->IsLocalController() && PlayerHUDClass)
	{
		PlayerHUD = CreateWidget<UWDPlayerHUDWidget>(PlayerOwner, PlayerHUDClass);
		if (PlayerHUD)
		{
			PlayerHUD->AddToViewport(WDHUDStyle::PlayerHUDZOrder);
		}
	}

	if (AWDPlayerController* WDController = Cast<AWDPlayerController>(PlayerOwner))
	{
		WDController->OnLoadoutRequested.AddUObject(this, &AWDHUD::ToggleLoadout);
		WDController->OnMapRequested.AddUObject(this, &AWDHUD::ToggleMap);
		WDController->OnGameMenuRequested.AddUObject(this, &AWDHUD::ToggleGameMenu);
		WDController->OnChatRequested.AddUObject(this, &AWDHUD::OpenChat);
	}
}

void AWDHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AWDPlayerController* WDController = Cast<AWDPlayerController>(PlayerOwner))
	{
		WDController->OnLoadoutRequested.RemoveAll(this);
		WDController->OnMapRequested.RemoveAll(this);
		WDController->OnGameMenuRequested.RemoveAll(this);
		WDController->OnChatRequested.RemoveAll(this);
	}
	if (PlayerHUD)
	{
		PlayerHUD->RemoveFromParent();
		PlayerHUD = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}
