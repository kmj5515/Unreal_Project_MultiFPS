// Copyright Epic Games, Inc. All Rights Reserved.

#include "UI/WDMenuHUD.h"
#include "Game/WDMenuStage.h"
#include "UI/WDLobbyWidget.h"
#include "UI/WDMainMenuWidget.h"

void AWDMenuHUD::BeginPlay()
{
	Super::BeginPlay();

	// 폰이 없어 그대로면 맵 원점을 본다
	AWDMenuStage::ViewFromStage(PlayerOwner);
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
