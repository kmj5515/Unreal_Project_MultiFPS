// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDHUD.h"
#include "Character/WDCharacter.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Player/WDPlayerController.h"
#include "UI/WDGameLayout.h"
#include "UI/WDChatWidget.h"
#include "UI/WDGameMenuWidget.h"
#include "UI/WDLoadoutWidget.h"
#include "UI/WDMapWidget.h"
#include "UI/WDPlayerHUDWidget.h"
#include "UI/WDSquadMenuWidget.h"

namespace WDHUDStyle
{
	// Under widgets that go in at the default order
	constexpr int32 PlayerHUDZOrder = -1;
}

AWDHUD::AWDHUD()
{
	PlayerHUDClass = UWDPlayerHUDWidget::StaticClass();
	SquadMenuClass = UWDSquadMenuWidget::StaticClass();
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

	if (PlayerOwner)
	{
		PlayerOwner->OnPossessedPawnChanged.AddDynamic(this, &AWDHUD::HandlePossessedPawnChanged);
		HandlePossessedPawnChanged(nullptr, PlayerOwner->GetPawn());
	}
	if (AWDPlayerController* WDController = Cast<AWDPlayerController>(PlayerOwner))
	{
		WDController->OnSquadMenuRequested.AddUObject(this, &AWDHUD::ToggleSquadMenu);
		WDController->OnLoadoutRequested.AddUObject(this, &AWDHUD::ToggleLoadout);
		WDController->OnMapRequested.AddUObject(this, &AWDHUD::ToggleMap);
		WDController->OnGameMenuRequested.AddUObject(this, &AWDHUD::ToggleGameMenu);
		WDController->OnChatRequested.AddUObject(this, &AWDHUD::OpenChat);
	}
}

void AWDHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (PlayerOwner)
	{
		PlayerOwner->OnPossessedPawnChanged.RemoveDynamic(this, &AWDHUD::HandlePossessedPawnChanged);
	}
	if (AWDPlayerController* WDController = Cast<AWDPlayerController>(PlayerOwner))
	{
		WDController->OnSquadMenuRequested.RemoveAll(this);
		WDController->OnLoadoutRequested.RemoveAll(this);
		WDController->OnMapRequested.RemoveAll(this);
		WDController->OnGameMenuRequested.RemoveAll(this);
		WDController->OnChatRequested.RemoveAll(this);
	}
	WatchCharacter(nullptr);
	if (PlayerHUD)
	{
		PlayerHUD->RemoveFromParent();
		PlayerHUD = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void AWDHUD::HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn)
{
	if (AWDCharacter* Character = Cast<AWDCharacter>(NewPawn))
	{
		WatchCharacter(Character);

		// Back in the fight: the deploy screen and a loadout opened from it go away
		UWDGameLayout* Layout = GetGameLayout();
		if (bDeployScreenOpen && Layout && !Character->IsDead())
		{
			for (const TSubclassOf<UCommonActivatableWidget>& MenuClass : { LoadoutClass, MapClass })
			{
				if (UCommonActivatableWidget* Menu = MenuClass ? Layout->FindWidget(MenuClass) : nullptr)
				{
					Menu->DeactivateWidget();
				}
			}
		}
		bDeployScreenOpen = false;
	}
	else if (!NewPawn)
	{
		WatchCharacter(nullptr);
	}
}

void AWDHUD::HandleCharacterDied(AWDCharacter* Character)
{
	UWDGameLayout* Layout = GetGameLayout();
	if (Layout && MapClass && !Layout->FindWidget(MapClass))
	{
		Layout->PushWidget(EWDUILayer::Menu, MapClass);
	}
	bDeployScreenOpen = true;
}

void AWDHUD::WatchCharacter(AWDCharacter* Character)
{
	if (WatchedCharacter.Get() == Character)
	{
		return;
	}
	if (AWDCharacter* OldCharacter = WatchedCharacter.Get())
	{
		OldCharacter->OnDied.Remove(DiedHandle);
	}
	DiedHandle.Reset();

	WatchedCharacter = Character;
	if (Character)
	{
		DiedHandle = Character->OnDied.AddUObject(this, &AWDHUD::HandleCharacterDied);
	}
}

