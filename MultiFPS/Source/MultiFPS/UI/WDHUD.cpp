// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUD.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/WDPlayerController.h"
#include "Game/WDGameState.h"
#include "UI/WDAgentSelectWidget.h"
#include "UI/WDGameLayout.h"
#include "UI/WDChatWidget.h"
#include "UI/WDBuyMenuWidget.h"
#include "UI/WDGameMenuWidget.h"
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
	BuyMenuClass = UWDBuyMenuWidget::StaticClass();
	MapClass = UWDMapWidget::StaticClass();
	GameMenuClass = UWDGameMenuWidget::StaticClass();
	ChatClass = UWDChatWidget::StaticClass();
	AgentSelectClass = UWDAgentSelectWidget::StaticClass();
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
		WDController->OnShopRequested.AddUObject(this, &AWDHUD::ToggleBuyMenu);
		WDController->OnMapRequested.AddUObject(this, &AWDHUD::ToggleMap);
		WDController->OnGameMenuRequested.AddUObject(this, &AWDHUD::ToggleGameMenu);
		WDController->OnChatRequested.AddUObject(this, &AWDHUD::OpenChat);
	}

	if (UWorld* World = GetWorld())
	{
		World->GameStateSetEvent.AddUObject(this, &AWDHUD::HandleGameStateSet);
		HandleGameStateSet(World->GetGameState());
	}
}

void AWDHUD::HandleGameStateSet(AGameStateBase* GameState)
{
	AWDGameState* WDGameState = Cast<AWDGameState>(GameState);
	if (!WDGameState || WDGameState == BoundGameState.Get())
	{
		return;
	}
	if (AWDGameState* OldGameState = BoundGameState.Get())
	{
		OldGameState->OnPhaseChanged.RemoveAll(this);
	}
	BoundGameState = WDGameState;
	WDGameState->OnPhaseChanged.AddUObject(this, &AWDHUD::HandlePhaseChanged);
	HandlePhaseChanged(WDGameState);
}

void AWDHUD::HandlePhaseChanged(AWDGameState* GameState)
{
	const UWDGameLayout* Layout = GetGameLayout();
	if (GameState && GameState->IsAgentSelectPhase() && Layout && AgentSelectClass && !Layout->FindWidget(AgentSelectClass))
	{
		PushMenu(AgentSelectClass);
	}
}

void AWDHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AWDPlayerController* WDController = Cast<AWDPlayerController>(PlayerOwner))
	{
		WDController->OnShopRequested.RemoveAll(this);
		WDController->OnMapRequested.RemoveAll(this);
		WDController->OnGameMenuRequested.RemoveAll(this);
		WDController->OnChatRequested.RemoveAll(this);
	}
	if (UWorld* World = GetWorld())
	{
		World->GameStateSetEvent.RemoveAll(this);
	}
	if (AWDGameState* OldGameState = BoundGameState.Get())
	{
		OldGameState->OnPhaseChanged.RemoveAll(this);
	}
	if (PlayerHUD)
	{
		PlayerHUD->RemoveFromParent();
		PlayerHUD = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}
