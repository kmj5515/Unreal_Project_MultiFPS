// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "WDMainMenuGameMode.generated.h"

/** 메인 메뉴 (UWDMapSettings::MainMenuMap). 폰 없이 메뉴(AWDMainMenuHUD)만 있다. */
UCLASS()
class MULTIFPS_API AWDMainMenuGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWDMainMenuGameMode();

	virtual bool PlayerCanRestart_Implementation(APlayerController* Player) override { return false; }
};
