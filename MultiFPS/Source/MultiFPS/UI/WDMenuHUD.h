// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDLayoutHUD.h"
#include "WDMenuHUD.generated.h"

/** The HUD of a map that is only a menu: opens RootMenuClass on the menu layer, which stays until the map changes. */
UCLASS(Abstract)
class MULTIFPS_API AWDMenuHUD : public AWDLayoutHUD
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;

protected:
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> RootMenuClass;
};

/** The main menu map's HUD: UWDMainMenuWidget. */
UCLASS()
class MULTIFPS_API AWDMainMenuHUD : public AWDMenuHUD
{
	GENERATED_BODY()

public:
	AWDMainMenuHUD();
};

/** The lobby map's HUD: UWDLobbyWidget. */
UCLASS()
class MULTIFPS_API AWDLobbyHUD : public AWDMenuHUD
{
	GENERATED_BODY()

public:
	AWDLobbyHUD();
};
