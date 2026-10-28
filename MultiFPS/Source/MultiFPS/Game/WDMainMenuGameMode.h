// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "WDMainMenuGameMode.generated.h"

/** The main menu (UWDMapSettings::MainMenuMap): no pawn, only the menu (AWDMainMenuHUD). */
UCLASS()
class MULTIFPS_API AWDMainMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWDMainMenuGameMode();

	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override { return false; }
};
