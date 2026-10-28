// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMenuHUD.h"
#include "UI/WDLobbyWidget.h"
#include "UI/WDMainMenuWidget.h"

void AWDMenuHUD::BeginPlay()
{
	Super::BeginPlay();

	PushMenu(RootMenuClass);
}

AWDMainMenuHUD::AWDMainMenuHUD()
{
	RootMenuClass = UWDMainMenuWidget::StaticClass();
}

AWDLobbyHUD::AWDLobbyHUD()
{
	RootMenuClass = UWDLobbyWidget::StaticClass();
}
