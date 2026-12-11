// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "WDPlayerHUDWidget.generated.h"

class AGameStateBase;
class AWDGameState;
class UCanvasPanel;
class UOverlay;
class UWDHUDElementWidget;

/**
 * AWDHUD가 화면에 올리는 로컬 플레이어의 HUD. ElementClasses를 화면 전체에 쌓고 로컬 플레이어의 컨텍스트에
 * 맞춰 갱신한다: 게임 상태(HUD보다 늦게 복제될 수 있음), PlayerState(로컬 팀과 함께 도착함), 걸어서 조종하는
 * 캐릭터, 점수판이 떠 있는지(누르는 동안, 매치 후에는 항상).
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDPlayerHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UWDPlayerHUDWidget(const FObjectInitializer& ObjectInitializer);

	/** 화면 가운데를 덮는 메뉴가 열렸다 · 닫혔다(AWDHUD가 메뉴 레이어를 보고 알림). */
	void SetMenuCovering(bool bCovering);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;

	/** 순서대로 만든다. 나중 것이 앞 것 위에 그려진다. */
	UPROPERTY(EditDefaultsOnly, Category = "HUD")
	TArray<TSubclassOf<UWDHUDElementWidget>> ElementClasses;

private:
	/** 요소에 현재 게임 상태, PlayerState, 캐릭터를 넘긴다. */
	void RefreshContext();
	void RefreshScoreboard();

	void BindGameState(AGameStateBase* NewGameState);
	void UnbindGameState();

	UFUNCTION()
	void HandlePossessedPawnChanged(APawn* OldPawn, APawn* NewPawn);
	void HandleScoreboardRequested(bool bVisible);
	void HandleLocalTeamChanged(AWDGameState* GameState);
	void HandlePhaseChanged(AWDGameState* GameState);

	UPROPERTY(Transient)
	TArray<TObjectPtr<UWDHUDElementWidget>> Elements;

	/** Elements와 같은 순서로 요소를 하나씩 감싼 상자. 요소는 자기 보임을 스스로 정하므로 HUD는 이걸 접어 가린다. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UOverlay>> ElementHolders;

	TWeakObjectPtr<AWDGameState> BoundGameState;
	FDelegateHandle GameStateSetHandle;
	bool bScoreboardRequested = false;
	bool bMenuCovering = false;
};
