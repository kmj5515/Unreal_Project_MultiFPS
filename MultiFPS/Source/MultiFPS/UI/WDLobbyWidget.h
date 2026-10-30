// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UI/WDMenuWidget.h"
#include "WDLobbyWidget.generated.h"

class AGameStateBase;
class AWDLobbyGameState;
class UButton;
class UCommonActivatableWidget;
class UPanelWidget;
class UTextBlock;
class UWDSettingChoiceWidget;

/**
 * 로비 화면: 플레이어 팀과 상대할 봇, 맵(리더가 고름), 로비가 기다리는 것이나 꽉 찬 팀의 매치 시작까지 남은 시간, 매치
 * 시작(리더)·설정 열기·메인 메뉴로 나가기 버튼. 매치에서는 봇이 플레이어의 빈자리를 채운다.
 * AWDLobbyGameState::OnLobbyChanged를 따라가며, 카운트다운만 실행되는 동안 초당 몇 번 갱신한다.
 * 계속 열려 있으며 Escape로 닫히지 않는다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다. 플레이어별 텍스트는 PlayerList에 들어간다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDLobbyWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDLobbyWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	UPROPERTY(EditDefaultsOnly, Category = "Lobby")
	TSubclassOf<UWDSettingChoiceWidget> ChoiceClass;

	/** 설정 버튼이 로비 위에 연다. */
	UPROPERTY(EditDefaultsOnly, Category = "Lobby")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> MapRow;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> PlayerList;

	/** 로비가 기다리는 것, 카운트다운, 또는 매치 시작 중임을 표시한다. */
	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> StartButton;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(BlueprintReadOnly, Category = "Lobby", meta = (BindWidgetOptional))
	TObjectPtr<UButton> LeaveButton;

private:
	void BuildDefaultLayout();
	/** 로비 상태를 따라간다. 클라이언트는 화면이 열린 뒤에 받을 수도 있다. */
	void WatchGameState(AGameStateBase* NewGameState);
	void Refresh();
	void RefreshStatus();

	void HandleMapChanged(int32 Index);
	UFUNCTION()
	void HandleStartClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleLeaveClicked();

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> MapChoice;

	TWeakObjectPtr<AWDLobbyGameState> LobbyState;
	FDelegateHandle GameStateSetHandle;
	/** 카운트다운 중 상태를 갱신한다. */
	FTimerHandle CountdownTimer;
};
