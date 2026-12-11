// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDLayoutHUD.h"
#include "WDHUD.generated.h"

class AGameStateBase;
class AWDCharacter;
class AWDGameState;
class UCommonActivatableWidget;
class UWDPlayerHUDWidget;
class UWDRoundAnnouncer;

/**
 * 로컬 플레이어의 UMG를 화면에 올린다: HUD(UWDPlayerHUDWidget, 이벤트로 플레이어 상태를 따라감)와,
 * 로드아웃·지도 같은 메뉴가 열리는 게임 레이아웃(AWDLayoutHUD).
 */
UCLASS(Config = Game)
class MULTIFPS_API AWDHUD : public AWDLayoutHUD
{
	GENERATED_BODY()

public:
	AWDHUD();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	void ToggleBuyMenu() { ToggleMenu(BuyMenuClass); }
	void ToggleMap() { ToggleMenu(MapClass); }
	/** 지도를 열어(열려 있으면 그대로) 지도 지정 능력 Slot의 지점 고르기로 바꾼다. */
	void OpenMapTarget(uint8 Slot);
	void ToggleGameMenu() { ToggleMenu(GameMenuClass); }
	/** 채팅 입력창을 연다. 스스로 닫힌다. */
	void OpenChat();
protected:
	/** HUD: 생명력, 무기, 조준선, 킬피드, 매치 상태 등. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UWDPlayerHUDWidget> PlayerHUDClass;

	/** 상점 키로 메뉴 레이어에 열린다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> BuyMenuClass;

	/** 지도 키로 메뉴 레이어에 열린다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> MapClass;

	/** 메뉴 키로 메뉴 레이어에 열린다: 설정, 매치 나가기. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> GameMenuClass;

	/** 채팅 키로 메뉴 레이어에 열린다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> ChatClass;

	/** 에이전트 선택 단계에 메뉴 레이어에 열리며 스스로 닫힌다. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "HUD")
	TSubclassOf<UCommonActivatableWidget> AgentSelectClass;

private:
	/** 게임 상태의 단계를 따라간다. 게임 상태가 도착한 시점부터. */
	void HandleGameStateSet(AGameStateBase* GameState);
	void HandlePhaseChanged(AWDGameState* GameState);
	/** 메뉴 레이어 맨 위 화면이 바뀌었다. 채팅 말고 무엇이 열려 있으면 HUD 가운데 요소를 접는다. */
	void HandleMenuLayerChanged(UCommonActivatableWidget* Displayed);

	UPROPERTY(Transient)
	TObjectPtr<UWDPlayerHUDWidget> PlayerHUD;

	/** 라운드 흐름 알림 소리. */
	UPROPERTY(VisibleAnywhere, Category = "HUD")
	TObjectPtr<UWDRoundAnnouncer> Announcer;

	TWeakObjectPtr<AWDGameState> BoundGameState;
};
