// Copyright Epic Games, Inc. All Rights Reserved.

#include "Game/WDMainMenuGameMode.h"
#include "UI/WDMenuHUD.h"

AWDMainMenuGameMode::AWDMainMenuGameMode()
{
	HUDClass = AWDMainMenuHUD::StaticClass();
	DefaultPawnClass = nullptr;
}
