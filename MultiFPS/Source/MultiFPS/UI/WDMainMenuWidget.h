// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Types/SlateEnums.h"
#include "Game/WDMatchMode.h"
#include "UI/WDMenuWidget.h"
#include "WDMainMenuWidget.generated.h"

class UButton;
class UCommonActivatableWidget;
class UEditableTextBox;
class UPanelWidget;
class UTextBlock;
class UWDProfileWidget;
class UWDSettingChoiceWidget;

/**
 * 메인 메뉴(홈): 게임 모드(일반전 · 봇전)를 고르고 시작하면 매칭한다. 일반전은 로컬 네트워크에서 자리가 남은
 * 일반전 로비(UWDSessionSubsystem)를 찾아 들어가고, 없으면 직접 로비를 열어 다른 사람을 기다린다. 봇전은 바로
 * 봇전 로비를 연다. 어느 쪽이든 매칭 화면을 최소 MinQueueTime 동안 보여준다.
 * 그 밖에 주소나 로컬 네트워크 검색으로 직접 참가, 설정, 종료, 로컬 프로필. 마지막 접속 실패 이유도
 * 보여준다(UWDGameInstance). 계속 열려 있으며 Escape로 닫히지 않는다.
 *
 * 디자이너 레이아웃이 없으면 위젯이 코드로 기본 레이아웃을 만든다. 블루프린트 서브클래스는 자체 레이아웃을 쓰고
 * BindWidgetOptional 위젯을 이름으로 바인딩할 수 있다.
 */
UCLASS(meta = (DisableNativeTick))
class MULTIFPS_API UWDMainMenuWidget : public UWDMenuWidget
{
	GENERATED_BODY()

public:
	UWDMainMenuWidget(const FObjectInitializer& ObjectInitializer);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeOnActivated() override;
	virtual void NativeOnDeactivated() override;
	virtual void NativeDestruct() override;
	virtual UWidget* NativeGetDesiredFocusTarget() const override;

	/** 설정 버튼이 메뉴 위에 연다. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UCommonActivatableWidget> SettingsClass;

	/** 매칭 화면을 보여주는 최소 시간. 바로 넘어가면 매칭하는 느낌이 없다. */
	UPROPERTY(EditDefaultsOnly, Category = "Menu", meta = (ClampMin = "0", Units = "s"))
	float MinQueueTime = 3.f;

	/** 게임 모드 카드. 고른 쪽이 밝다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> NormalModeButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> BotsModeButton;

	/** 매칭 시작, 매칭 중에는 취소. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PlayButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> PlayLabel;

	/** 매칭 중인 모드와 지난 시간. 매칭 중에만 보인다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> QueueText;

	/** 접속할 주소. 예: 192.168.0.10 또는 192.168.0.10:7777. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UEditableTextBox> AddressBox;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> JoinButton;

	/** 로컬 네트워크에서 게임을 찾는다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> FindButton;

	/** 찾은 게임 중 고르는 목록. 다른 자식보다 앞에 두며 게임이 있을 때만 보인다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UPanelWidget> GameRow;

	/** GameRow에서 고른 게임에 접속한다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> JoinGameButton;

	UPROPERTY(EditDefaultsOnly, Category = "Menu")
	TSubclassOf<UWDSettingChoiceWidget> ChoiceClass;

	/** 혼자 연습장(UWDMapSettings::PracticeMap)으로 간다. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> PracticeButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UButton> QuitButton;

	/** 플레이어 이름, 레벨, 전적. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UWDProfileWidget> ProfilePanel;

	/** 마지막 접속이 실패한 이유, 또는 지금 진행 상황. */
	UPROPERTY(BlueprintReadOnly, Category = "Menu", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> MessageText;

private:
	enum class EQueueState : uint8
	{
		Idle,
		/** 매칭 화면을 보여주는 중. 일반전은 로비를 찾는 중이기도 하다. */
		Searching,
		/** 찾은 로비에 접속하거나 내 로비를 여는 중. */
		Leaving,
	};

	void BuildDefaultLayout();
	UButton* MakeModeCard(EWDMatchMode Mode);
	void ShowMessage(const FText& Message, const FLinearColor& Color);
	void SelectMode(EWDMatchMode Mode);
	void RefreshQueue();
	void StartQueue();
	void CancelQueue();
	/** 최소 시간이 지났고 (일반전이면) 검색이 끝났으면 찾은 로비에 들어가거나 로비를 연다. */
	void TryFinishQueue();
	void HostLobby(EWDMatchMode Mode);
	void HandleGamesFound(bool bSucceeded);
	void HandleJoinGameFailed();

	UPROPERTY(Transient)
	TObjectPtr<UWDSettingChoiceWidget> GameChoice;
	/** 플레이어가 게임 검색을 했고 아직 결과를 받지 못했다. */
	bool bSearchStarted = false;

	EWDMatchMode SelectedMode = EWDMatchMode::Normal;
	EQueueState QueueState = EQueueState::Idle;
	/** 매칭을 시작한 실제 시간 (FPlatformTime::Seconds). */
	double QueueStartTime = 0.0;
	/** 매칭이 시작한 검색이 끝났다. */
	bool bQueueSearchDone = false;
	bool bMinQueueTimePassed = false;
	FTimerHandle QueueClockTimer;
	FTimerHandle MinQueueTimer;

	UFUNCTION()
	void HandleNormalModeClicked();
	UFUNCTION()
	void HandleBotsModeClicked();
	UFUNCTION()
	void HandlePlayClicked();
	UFUNCTION()
	void HandleJoinClicked();
	UFUNCTION()
	void HandleAddressCommitted(const FText& InText, ETextCommit::Type CommitMethod);
	UFUNCTION()
	void HandleFindClicked();
	UFUNCTION()
	void HandleJoinGameClicked();
	UFUNCTION()
	void HandlePracticeClicked();
	UFUNCTION()
	void HandleSettingsClicked();
	UFUNCTION()
	void HandleQuitClicked();
};
