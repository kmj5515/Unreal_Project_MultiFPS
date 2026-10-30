// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDLayoutHUD.h"
#include "WDMenuHUD.generated.h"

/** 메뉴뿐인 맵의 HUD: 맵이 바뀔 때까지 유지되는 RootMenuClass를 메뉴 레이어에 연다. */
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

UCLASS()
class MULTIFPS_API AWDMainMenuHUD : public AWDMenuHUD
{
	GENERATED_BODY()

public:
	AWDMainMenuHUD();
};

UCLASS()
class MULTIFPS_API AWDLobbyHUD : public AWDMenuHUD
{
	GENERATED_BODY()

public:
	AWDLobbyHUD();
};
