// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "WDLayoutHUD.generated.h"

class UCommonActivatableWidget;
class UWDGameLayout;

/**
 * 로컬 플레이어의 게임 레이아웃(UMG 화면들의 루트)을 화면에 올리고 메뉴 레이어에 화면을 연다. 매치 HUD(AWDHUD)와
 * 메뉴 맵 HUD(AWDMenuHUD)의 베이스라서 설정 같은 화면이 어디서나 같은 방식으로 열린다.
 */
UCLASS(Abstract, Config = Game)
class MULTIFPS_API AWDLayoutHUD : public AHUD
{
	GENERATED_BODY()

public:
	AWDLayoutHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** MenuClass를 메뉴 레이어에 열고, 열려 있으면 닫는다. */
	void ToggleMenu(TSubclassOf<UCommonActivatableWidget> MenuClass);

	/** 열려 있는 것 위에 MenuClass를 메뉴 레이어에 연다. 레이아웃이 없으면 null. */
	UCommonActivatableWidget* PushMenu(TSubclassOf<UCommonActivatableWidget> MenuClass);

	UWDGameLayout* GetGameLayout() const { return GameLayout; }

protected:
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UWDGameLayout> GameLayoutClass;

private:
	UPROPERTY(Transient)
	TObjectPtr<UWDGameLayout> GameLayout;
};
